#include "MainProcessor.h"

#if ! defined (FLIPDNA_HEADLESS_BUILD)
#include "MainEditor.h"
#endif

#include <algorithm>
#include <cmath>

namespace flipdna
{

MainProcessor::MainProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    scratchBlockEvents.reserve (256);
    // Load the built-in musical C-minor 90 BPM Soul Break sample synchronously so the plugin
    // is immediately inspiring and playable out of the box!
    loadBuiltInDemoSample();
}

MainProcessor::~MainProcessor()
{
    cancelPendingUpdate();
    if (activeJobCancel != nullptr)
        activeJobCancel->store (true, std::memory_order_relaxed);
    workerPool.removeAllJobs (true, 4000);
}

void MainProcessor::handleAsyncUpdate()
{
    triggerStretchPreRenderAsync();
}

void MainProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    voiceManager.prepare (currentSampleRate);
    chordAuditionSynth.prepare (currentSampleRate);
    effectsProcessor.prepare (currentSampleRate, std::max (64, samplesPerBlock));
    setLatencySamples (effectsProcessor.getLatencySamples());
    generatedOutMidi.ensureSize (4096);
    internalBeatPos = 0.0;
    originalAuditionSamplePos = 0.0;
    wasHostPlaying = false;
    wasAuditionPlaying = false;
    lastAudioSampleRev = 0;
    lastAudioSliceRev = 0;
}

void MainProcessor::releaseResources()
{
    voiceManager.allNotesOff (true);
    chordAuditionSynth.reset();
    effectsProcessor.reset();
}

bool MainProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& outSet = layouts.getMainOutputChannelSet();
    return outSet == juce::AudioChannelSet::stereo() || outSet == juce::AudioChannelSet::mono();
}

void MainProcessor::drainUiMidiInto (juce::MidiBuffer& target)
{
    int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
    const int avail = uiMidiFifo.getNumReady();
    if (avail <= 0)
        return;

    uiMidiFifo.prepareToRead (avail, start1, size1, start2, size2);
    auto pushRange = [&] (int start, int count)
    {
        for (int i = 0; i < count; ++i)
        {
            const auto& ev = uiMidiQueue[static_cast<size_t> (start + i)];
            if (ev.isNoteOn)
                target.addEvent (juce::MidiMessage::noteOn (1, ev.note, ev.velocity), 0);
            else
                target.addEvent (juce::MidiMessage::noteOff (1, ev.note, 0.0f), 0);
        }
    };
    pushRange (start1, size1);
    pushRange (start2, size2);
    uiMidiFifo.finishedRead (size1 + size2);
}

void MainProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ignoreUnused (midiMessages);
    buffer.clear();
}

void MainProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    buffer.clear();
    if (numSamples <= 0)
        return;

    // Fetch lock-free immutable snapshots for this audio callback
    const SampleData* sample = bufferManager.getSampleAudioThread();
    const SliceBank* slices = bufferManager.getSlicesAudioThread();
    const FlipPattern* pattern = bufferManager.getPatternAudioThread();

    // Guarantee voices never read from a superseded sample or stretched slice buffer
    const uint64_t sRev = sample != nullptr ? sample->revisionId : 0;
    const uint64_t slRev = slices != nullptr ? slices->revisionId : 0;
    if (sRev != lastAudioSampleRev || slRev != lastAudioSliceRev)
    {
        voiceManager.allNotesOff (true);
        lastAudioSampleRev = sRev;
        lastAudioSliceRev = slRev;
    }

    // Sync real-time voice manager parameters (atomic loads only)
    voiceManager.setMaxVoices (static_cast<int> (apvts.getRawParameterValue (ParamIDs::maxVoices)->load()));
    voiceManager.setPolyphonic (apvts.getRawParameterValue (ParamIDs::polyMode)->load() > 0.5f);
    voiceManager.setAutoFadeEnabled (apvts.getRawParameterValue (ParamIDs::autoFade)->load() > 0.5f);
    voiceManager.setGlobalEnvelopeScales (
        apvts.getRawParameterValue (ParamIDs::envAttackScale)->load(),
        apvts.getRawParameterValue (ParamIDs::envReleaseScale)->load());

    if (sample != nullptr)
        voiceManager.setGlobalPitchSemitones (computeEffectiveGlobalPitch (*sample));

    // Apply UI pitch bend / mod wheel baselines
    voiceManager.setPitchBend (uiPitchBend.load (std::memory_order_relaxed));
    voiceManager.setModWheel (uiModWheel.load (std::memory_order_relaxed));

    // Drain virtual keyboard UI notes
    drainUiMidiInto (midiMessages);

    // Query DAW playhead (BPM & transport)
    double activeBpm = getEffectiveBpm();
    bool hostPlaying = false;
    double hostPpq = 0.0;
    bool hasHostPpq = false;

    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (pos->getBpm().hasValue() && *pos->getBpm() > 20.0)
            {
                const double hostBpmVal = std::clamp (*pos->getBpm(), 40.0, 240.0);
                lastHostBpm.store (hostBpmVal, std::memory_order_relaxed);
                hostBpmReceived.store (true, std::memory_order_relaxed);

                const auto syncMode = static_cast<TempoSyncMode> (static_cast<int> (apvts.getRawParameterValue (ParamIDs::tempoSyncMode)->load()));
                if (syncMode == TempoSyncMode::HostSync)
                {
                    activeBpm = hostBpmVal;
                    // Auto-warp sample in background whenever DAW tempo differs from last warped tempo!
                    const double prevWarped = lastWarpedTargetBpm.load (std::memory_order_relaxed);
                    if (sample != nullptr && std::abs (hostBpmVal - prevWarped) > 0.30)
                    {
                        lastWarpedTargetBpm.store (hostBpmVal, std::memory_order_relaxed);
                        if (juce::MessageManager::getInstanceWithoutCreating() != nullptr)
                            triggerAsyncUpdate();
                    }
                }
            }
            hostPlaying = pos->getIsPlaying();
            if (pos->getPpqPosition().hasValue())
            {
                hostPpq = std::max (0.0, *pos->getPpqPosition());
                hasHostPpq = true;
            }
        }
    }

    const bool uiPlaying = auditionPlaying.load (std::memory_order_relaxed);
    const bool transportRunning = hostPlaying || uiPlaying;
    const bool originalMode = apvts.getRawParameterValue (ParamIDs::originalAudition)->load() > 0.5f;

    // Detect transport stop to cleanly silence sustained voices
    if ((wasHostPlaying || wasAuditionPlaying) && ! transportRunning)
    {
        voiceManager.allNotesOff (false);
        internalBeatPos = 0.0;
        originalAuditionSamplePos = 0.0;
    }
    wasHostPlaying = hostPlaying;
    wasAuditionPlaying = uiPlaying;

    // Handle ORIGINAL SAMPLE direct comparison audition mode
    if (originalMode && transportRunning && sample != nullptr && ! sample->isEmpty())
    {
        const int srcLen = sample->getNumSamples();
        const double srRatio = sample->sampleRate / std::max (1.0, currentSampleRate);
        const auto* srcL = sample->buffer.getReadPointer (0);
        const auto* srcR = sample->buffer.getReadPointer (sample->getNumChannels() > 1 ? 1 : 0);
        auto* outL = buffer.getWritePointer (0);
        auto* outR = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : outL;

        for (int i = 0; i < numSamples; ++i)
        {
            const int idx0 = static_cast<int> (originalAuditionSamplePos) % srcLen;
            const int idx1 = (idx0 + 1) % srcLen;
            const float frac = static_cast<float> (originalAuditionSamplePos - std::floor (originalAuditionSamplePos));
            outL[i] = srcL[idx0] * (1.0f - frac) + srcL[idx1] * frac;
            if (buffer.getNumChannels() > 1)
                outR[i] = srcR[idx0] * (1.0f - frac) + srcR[idx1] * frac;
            originalAuditionSamplePos += srRatio;
            if (originalAuditionSamplePos >= static_cast<double> (srcLen))
                originalAuditionSamplePos -= static_cast<double> (srcLen);
        }
        return;
    }

    // Collect scheduled pattern sequencer events if transport is running
    scratchBlockEvents.clear();
    if (transportRunning && pattern != nullptr && ! pattern->events.empty())
    {
        const double blockBeats = (static_cast<double> (numSamples) / std::max (1.0, currentSampleRate)) * (activeBpm / 60.0);
        const double startBeat = (hostPlaying && hasHostPpq) ? hostPpq : internalBeatPos;
        const double endBeat = startBeat + blockBeats;

        MidiPatternGenerator::collectBlockEvents (*pattern, startBeat, endBeat, numSamples, scratchBlockEvents);

        const double totalBeats = std::max (1.0, pattern->getTotalBeats());
        const double wrappedBeat = std::fmod (endBeat, totalBeats);
        currentPlayheadBeat.store (wrappedBeat, std::memory_order_relaxed);

        if (! hostPlaying)
            internalBeatPos = wrappedBeat;
    }

    // Process incoming MIDI + pattern sequencer events sample-accurately
    // First merge incoming MIDI messages into local sorted loop
    int currentSampleOffset = 0;
    size_t seqIdx = 0;
    auto midiIt = midiMessages.cbegin();
    const auto midiEnd = midiMessages.cend();

    generatedOutMidi.clear();

    auto handleIncomingMidi = [&] (const juce::MidiMessage& msg)
    {
        if (msg.isNoteOn())
        {
            voiceManager.noteOn (sample, slices, msg.getNoteNumber(), msg.getFloatVelocity());
        }
        else if (msg.isNoteOff())
        {
            voiceManager.noteOff (msg.getNoteNumber());
        }
        else if (msg.isPitchWheel())
        {
            const float norm = (static_cast<float> (msg.getPitchWheelValue()) - 8192.0f) / 8192.0f;
            voiceManager.setPitchBend (norm);
        }
        else if (msg.isController())
        {
            const int cc = msg.getControllerNumber();
            const float val01 = static_cast<float> (msg.getControllerValue()) / 127.0f;
            if (cc == 1)
                voiceManager.setModWheel (val01);
            else if (cc == 123 || cc == 120)
                voiceManager.allNotesOff (cc == 120);

            // MIDI Learn binding / control dispatch (try_lock so audio thread never blocks)
            if (cc >= 0 && cc < 128 && midiLearnMutex.try_lock())
            {
                if (midiLearnPendingParam.isNotEmpty())
                {
                    ccToParamMap[static_cast<size_t> (cc)] = midiLearnPendingParam;
                    midiLearnPendingParam.clear();
                }
                const auto& mappedId = ccToParamMap[static_cast<size_t> (cc)];
                if (mappedId.isNotEmpty())
                {
                    if (auto* p = apvts.getParameter (mappedId))
                        p->setValueNotifyingHost (val01);
                }
                midiLearnMutex.unlock();
            }
        }
    };

    while (seqIdx < scratchBlockEvents.size() || midiIt != midiEnd)
    {
        const int nextSeqPos = (seqIdx < scratchBlockEvents.size()) ? scratchBlockEvents[seqIdx].sampleOffset : numSamples + 1;
        const int nextMidiPos = (midiIt != midiEnd) ? std::clamp ((*midiIt).samplePosition, 0, numSamples - 1) : numSamples + 1;
        const int nextPos = std::min (nextSeqPos, nextMidiPos);

        if (nextPos > currentSampleOffset)
        {
            voiceManager.renderBlock (buffer, currentSampleOffset, nextPos - currentSampleOffset);
            currentSampleOffset = nextPos;
        }

        if (nextMidiPos <= nextSeqPos && midiIt != midiEnd)
        {
            handleIncomingMidi ((*midiIt).getMessage());
            ++midiIt;
        }
        else if (seqIdx < scratchBlockEvents.size())
        {
            const auto& sev = scratchBlockEvents[seqIdx];
            if (sev.isNoteOn)
            {
                voiceManager.noteOn (sample, slices,
                                     sev.event.triggerMidiNote,
                                     sev.event.velocity,
                                     sev.event.pitchOffsetSemitones,
                                     sev.event.filterCutoffMod,
                                     sev.event.panOffset,
                                     sev.event.reverse);
                generatedOutMidi.addEvent (
                    juce::MidiMessage::noteOn (std::clamp (sev.event.midiChannel, 1, 16),
                                               std::clamp (sev.event.triggerMidiNote, 0, 127),
                                               std::clamp (sev.event.velocity, 0.05f, 1.0f)),
                    sev.sampleOffset);
            }
            else
            {
                voiceManager.noteOff (sev.event.triggerMidiNote);
                generatedOutMidi.addEvent (
                    juce::MidiMessage::noteOff (std::clamp (sev.event.midiChannel, 1, 16),
                                                std::clamp (sev.event.triggerMidiNote, 0, 127),
                                                0.0f),
                    sev.sampleOffset);
            }
            ++seqIdx;
        }
    }

    if (currentSampleOffset < numSamples)
        voiceManager.renderBlock (buffer, currentSampleOffset, numSamples - currentSampleOffset);

    // Mix warm EP audition audio when previewing detected chords, suggested progressions, or Sample MIDI
    chordAuditionSynth.renderBlock (buffer);

    // Process Master FX Chain
    const auto fxParams = buildCurrentEffectsParams (activeBpm);
    effectsProcessor.process (buffer, fxParams);

    // Emit generated MIDI events out for DAWs that record instrument MIDI output
    if (! generatedOutMidi.isEmpty())
        midiMessages.addEvents (generatedOutMidi, 0, numSamples, 0);
}

juce::AudioProcessorEditor* MainProcessor::createEditor()
{
#if defined (FLIPDNA_HEADLESS_BUILD)
    return nullptr;
#else
    return new MainEditor (*this);
#endif
}

bool MainProcessor::hasEditor() const
{
#if defined (FLIPDNA_HEADLESS_BUILD)
    return false;
#else
    return true;
#endif
}

int MainProcessor::getNumPrograms()
{
    return static_cast<int> (presetManager.getFactoryPresets().size());
}

int MainProcessor::getCurrentProgram()
{
    return currentProgramIndex;
}

void MainProcessor::setCurrentProgram (int index)
{
    if (index < 0 || index >= getNumPrograms())
        return;
    currentProgramIndex = index;
    presetManager.applyPreset (index, apvts);
    triggerFlip (false);
    bumpUiVersion();
}

const juce::String MainProcessor::getProgramName (int index)
{
    const auto& list = presetManager.getFactoryPresets();
    if (index >= 0 && index < static_cast<int> (list.size()))
        return list[static_cast<size_t> (index)].name;
    return "Default";
}

void MainProcessor::changeProgramName (int, const juce::String&) {}

void MainProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    const auto sample = bufferManager.getSampleSnapshot();
    const auto slices = bufferManager.getSlicesSnapshot();
    const auto pattern = bufferManager.getPatternSnapshot();

    FlipPattern slotACopy, slotBCopy;
    bool hasA = false, hasB = false;
    int activeSlot = 0;
    {
        std::lock_guard<std::mutex> lock (engineMutex);
        if (const auto* a = flipEngine.getSlot (0)) { slotACopy = *a; hasA = true; }
        if (const auto* b = flipEngine.getSlot (1)) { slotBCopy = *b; hasB = true; }
        activeSlot = flipEngine.getActiveSlot();
    }

    auto tree = StateManager::serialize (
        apvts,
        sample.get(),
        slices.get(),
        pattern.get(),
        hasA ? &slotACopy : nullptr,
        hasB ? &slotBCopy : nullptr,
        activeSlot,
        currentSeed.load (std::memory_order_relaxed),
        bpmOverrideActive.load (std::memory_order_relaxed),
        bpmOverrideValue.load (std::memory_order_relaxed),
        keyOverrideActive.load (std::memory_order_relaxed),
        keyOverrideRoot.load (std::memory_order_relaxed),
        static_cast<MusicalMode> (keyOverrideMode.load (std::memory_order_relaxed)));

    if (auto xml = tree.createXml())
        copyXmlToBinary (*xml, destData);
}

void MainProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr)
        return;

    const auto tree = juce::ValueTree::fromXml (*xml);
    RestoredSessionState restored;
    if (! StateManager::deserialize (tree, apvts, restored))
        return;

    currentSeed.store (restored.seed, std::memory_order_relaxed);
    bpmOverrideActive.store (restored.bpmOverrideActive, std::memory_order_relaxed);
    bpmOverrideValue.store (restored.bpmOverride, std::memory_order_relaxed);
    keyOverrideActive.store (restored.keyOverrideActive, std::memory_order_relaxed);
    keyOverrideRoot.store (restored.keyOverrideRoot, std::memory_order_relaxed);
    keyOverrideMode.store (static_cast<int> (restored.keyOverrideMode), std::memory_order_relaxed);

    // Reload referenced sample if present on disk; otherwise retain built-in demo sample
    if (restored.sampleFilePath.isNotEmpty())
    {
        juce::File f (restored.sampleFilePath);
        if (f.existsAsFile())
            loadSampleFileSync (f);
    }

    const auto curSample = bufferManager.getSampleSnapshot();
    if (restored.hasSlices && curSample != nullptr && ! curSample->isEmpty())
    {
        auto restoredBank = std::make_shared<SliceBank> (restored.slices);
        restoredBank->sampleRevisionId = curSample->revisionId;
        restoredBank->revisionId = bufferManager.nextSliceRevision();
        for (auto& sl : restoredBank->slices)
            sliceManager.analyzeSliceFeatures (*curSample, sl);
        bufferManager.publishSlices (restoredBank);
        triggerStretchPreRenderAsync();
    }

    if (restored.hasPattern)
    {
        auto patPtr = std::make_shared<FlipPattern> (restored.pattern);
        patPtr->revisionId = bufferManager.nextPatternRevision();
        bufferManager.publishPattern (patPtr);

        std::lock_guard<std::mutex> lock (engineMutex);
        flipEngine.pushHistory (*patPtr, patPtr->name);
        if (restored.hasSlotA) flipEngine.storeSlot (0, restored.slotA);
        if (restored.hasSlotB) flipEngine.storeSlot (1, restored.slotB);
        flipEngine.setActiveSlot (restored.activeSlot);
    }

    bumpUiVersion();
}

void MainProcessor::loadBuiltInDemoSample()
{
    auto demo = SampleLoader::createBuiltInSoulDemoSample (44100.0, bufferManager.nextSampleRevision());
    loadSampleSnapshotSync (demo);
}

void MainProcessor::loadSampleFileAsync (const juce::File& file)
{
    if (! SampleLoader::isSupportedAudioFile (file))
    {
        std::lock_guard<std::mutex> lock (engineMutex);
        lastErrorMessage = "Unsupported file format. Supported: WAV, AIFF, FLAC, MP3.";
        bumpUiVersion();
        return;
    }

    if (activeJobCancel != nullptr)
        activeJobCancel->store (true, std::memory_order_relaxed);
    auto cancel = std::make_shared<std::atomic<bool>> (false);
    activeJobCancel = cancel;
    analyzingFlag.store (true, std::memory_order_relaxed);
    bumpUiVersion();

    const uint64_t rev = bufferManager.nextSampleRevision();
    const float sens = apvts.getRawParameterValue (ParamIDs::transientSens)->load();

    workerPool.addJob ([this, file, rev, sens, cancel]()
    {
        auto loaded = sampleLoader.loadFromFile (file, rev, cancel.get());
        if (cancel->load (std::memory_order_relaxed))
            return;

        if (! loaded.success || loaded.sample == nullptr)
        {
            {
                std::lock_guard<std::mutex> lock (engineMutex);
                lastErrorMessage = loaded.errorMessage;
            }
            analyzingFlag.store (false, std::memory_order_relaxed);
            bumpUiVersion();
            return;
        }

        auto mutableSample = std::make_shared<SampleData> (*loaded.sample);
        mutableSample->analysis = sampleAnalyzer.analyze (*mutableSample, sens, cancel.get());
        if (cancel->load (std::memory_order_relaxed))
            return;

        applyAnalyzedSample (mutableSample, true);
        analyzingFlag.store (false, std::memory_order_relaxed);
        bumpUiVersion();
    });
}

bool MainProcessor::loadSampleFileSync (const juce::File& file)
{
    const uint64_t rev = bufferManager.nextSampleRevision();
    auto loaded = sampleLoader.loadFromFile (file, rev);
    if (! loaded.success || loaded.sample == nullptr)
    {
        std::lock_guard<std::mutex> lock (engineMutex);
        lastErrorMessage = loaded.errorMessage;
        return false;
    }
    loadSampleSnapshotSync (loaded.sample);
    return true;
}

void MainProcessor::loadSampleSnapshotSync (SampleSnapshotPtr sample)
{
    if (sample == nullptr)
        return;

    auto mutableSample = std::make_shared<SampleData> (*sample);
    const float sens = apvts.getRawParameterValue (ParamIDs::transientSens)->load();
    mutableSample->analysis = sampleAnalyzer.analyze (*mutableSample, sens);
    applyAnalyzedSample (mutableSample, true);
    bumpUiVersion();
}

void MainProcessor::applyAnalyzedSample (SampleSnapshotPtr analyzedSample, bool generateInitialFlip)
{
    if (analyzedSample == nullptr)
        return;

    {
        std::lock_guard<std::mutex> lock (engineMutex);
        lastErrorMessage.clear();
    }

    // Clear manual overrides when a fresh sample is loaded
    bpmOverrideActive.store (false, std::memory_order_relaxed);
    keyOverrideActive.store (false, std::memory_order_relaxed);

    // Sync target key & mode to detected key initially (safely on message thread when called from worker)
    if (analyzedSample->analysis.isValid && ! analyzedSample->analysis.isMostlySilent)
    {
        const int detRoot = analyzedSample->analysis.detectedKeyRoot;
        const int detMode = static_cast<int> (analyzedSample->analysis.detectedMode);
        auto syncParams = [this, detRoot, detMode]()
        {
            if (auto* kp = apvts.getParameter (ParamIDs::targetKey))
                kp->setValueNotifyingHost (kp->convertTo0to1 (static_cast<float> (detRoot)));
            if (auto* mp = apvts.getParameter (ParamIDs::targetMode))
                mp->setValueNotifyingHost (mp->convertTo0to1 (static_cast<float> (detMode)));
        };
        if (auto* mm = juce::MessageManager::getInstanceWithoutCreating(); mm != nullptr && ! mm->isThisTheMessageThread())
            juce::MessageManager::callAsync (std::move (syncParams));
        else
            syncParams();
    }

    bufferManager.publishSample (analyzedSample);
    selectedSliceIndex.store (0, std::memory_order_relaxed);

    // Compute Sample Audio-to-MIDI transcription + Detected Chords + Suggested Progressions
    const double effBpm = analyzedSample->analysis.detectedBpm > 20.0 ? analyzedSample->analysis.detectedBpm : 90.0;
    const int keyRoot = analyzedSample->analysis.detectedKeyRoot;
    const MusicalMode keyMode = analyzedSample->analysis.detectedMode;
    const auto activeStyle = static_cast<FlipStyle> (static_cast<int> (apvts.getRawParameterValue (ParamIDs::style)->load()));
    auto hOut = std::make_shared<HarmonicAnalysisOutput> (
        harmonicMidiEngine.analyze (*analyzedSample, effBpm, keyRoot, keyMode, activeStyle));
    {
        std::lock_guard<std::mutex> lock (engineMutex);
        harmonicAnalysisRaw = hOut;
        harmonicAnalysis = std::move (hOut);
    }

    reSliceCurrentSample();
    if (generateInitialFlip)
        triggerFlip (false);
    triggerStretchPreRenderAsync();
}

juce::String MainProcessor::getLastError() const
{
    std::lock_guard<std::mutex> lock (engineMutex);
    return lastErrorMessage;
}

void MainProcessor::setBpmOverride (double bpm)
{
    bpmOverrideValue.store (std::clamp (bpm, 40.0, 240.0), std::memory_order_relaxed);
    bpmOverrideActive.store (true, std::memory_order_relaxed);
    bumpUiVersion();
}

void MainProcessor::clearBpmOverride()
{
    bpmOverrideActive.store (false, std::memory_order_relaxed);
    bumpUiVersion();
}

double MainProcessor::getSampleBpm() const noexcept
{
    if (bpmOverrideActive.load (std::memory_order_relaxed))
        return bpmOverrideValue.load (std::memory_order_relaxed);
    if (const auto* s = bufferManager.getSampleAudioThread())
    {
        if (s->analysis.isValid && s->analysis.detectedBpm > 20.0)
            return s->analysis.detectedBpm;
    }
    return 90.0;
}

double MainProcessor::getEffectiveBpm() const noexcept
{
    if (bpmOverrideActive.load (std::memory_order_relaxed))
        return bpmOverrideValue.load (std::memory_order_relaxed);

    const auto syncMode = static_cast<TempoSyncMode> (static_cast<int> (apvts.getRawParameterValue (ParamIDs::tempoSyncMode)->load()));
    if (syncMode == TempoSyncMode::HostSync && hostBpmReceived.load (std::memory_order_relaxed))
    {
        const double h = lastHostBpm.load (std::memory_order_relaxed);
        if (h > 20.0)
            return h;
    }

    return getSampleBpm();
}

void MainProcessor::setKeyOverride (int rootPitchClass, MusicalMode mode)
{
    keyOverrideRoot.store (((rootPitchClass % 12) + 12) % 12, std::memory_order_relaxed);
    keyOverrideMode.store (static_cast<int> (mode), std::memory_order_relaxed);
    keyOverrideActive.store (true, std::memory_order_relaxed);
    bumpUiVersion();
}

void MainProcessor::clearKeyOverride()
{
    keyOverrideActive.store (false, std::memory_order_relaxed);
    bumpUiVersion();
}

int MainProcessor::getDetectedKeyRoot() const noexcept
{
    if (keyOverrideActive.load (std::memory_order_relaxed))
        return keyOverrideRoot.load (std::memory_order_relaxed);
    if (const auto* s = bufferManager.getSampleAudioThread())
        return s->analysis.detectedKeyRoot;
    return 0;
}

MusicalMode MainProcessor::getDetectedKeyMode() const noexcept
{
    if (keyOverrideActive.load (std::memory_order_relaxed))
        return static_cast<MusicalMode> (keyOverrideMode.load (std::memory_order_relaxed));
    if (const auto* s = bufferManager.getSampleAudioThread())
        return s->analysis.detectedMode;
    return MusicalMode::Minor;
}

float MainProcessor::getDetectedKeyConfidence() const noexcept
{
    if (keyOverrideActive.load (std::memory_order_relaxed))
        return 1.0f;
    if (const auto* s = bufferManager.getSampleAudioThread())
        return s->analysis.keyConfidence;
    return 0.0f;
}

void MainProcessor::reSliceCurrentSample()
{
    const auto sample = bufferManager.getSampleSnapshot();
    if (sample == nullptr || sample->isEmpty())
        return;

    const auto prevSlices = bufferManager.getSlicesSnapshot();

    ChopConfig cfg;
    cfg.mode = static_cast<ChopMode> (static_cast<int> (apvts.getRawParameterValue (ParamIDs::chopMode)->load()));
    cfg.gridDivision = static_cast<GridDivision> (static_cast<int> (apvts.getRawParameterValue (ParamIDs::gridDivision)->load()));
    // Always slice on the source sample's real beats!
    cfg.bpm = getSampleBpm();
    cfg.transientSensitivity = apvts.getRawParameterValue (ParamIDs::transientSens)->load();
    cfg.maxSlices = static_cast<int> (apvts.getRawParameterValue (ParamIDs::maxSlices)->load());
    cfg.snapToZeroCrossing = true;

    auto generated = sliceManager.generateSlices (*sample, cfg, bufferManager.nextSliceRevision(), prevSlices.get());
    auto mutableBank = std::make_shared<SliceBank> (*generated);
    // Retain valid continuous warpedMasterAudio if same sample revision
    if (prevSlices != nullptr && prevSlices->sampleRevisionId == sample->revisionId)
        mutableBank->warpedMasterAudio = prevSlices->warpedMasterAudio;

    bufferManager.publishSlices (mutableBank);
    if (selectedSliceIndex.load() >= mutableBank->size())
        selectedSliceIndex.store (std::max (0, mutableBank->size() - 1), std::memory_order_relaxed);
    bumpUiVersion();
}

void MainProcessor::addManualSliceMarker (int samplePosition)
{
    const auto sample = bufferManager.getSampleSnapshot();
    const auto current = bufferManager.getSlicesSnapshot();
    if (sample == nullptr || current == nullptr)
        return;
    auto generated = sliceManager.addMarker (*sample, *current, samplePosition, bufferManager.nextSliceRevision());
    auto updated = std::make_shared<SliceBank> (*generated);
    updated->warpedMasterAudio = current->warpedMasterAudio;
    bufferManager.publishSlices (updated);
    bumpUiVersion();
}

void MainProcessor::moveSliceMarker (int sliceIndex, int newStartSample)
{
    const auto sample = bufferManager.getSampleSnapshot();
    const auto current = bufferManager.getSlicesSnapshot();
    if (sample == nullptr || current == nullptr)
        return;
    auto generated = sliceManager.moveMarker (*sample, *current, sliceIndex, newStartSample, bufferManager.nextSliceRevision());
    auto updated = std::make_shared<SliceBank> (*generated);
    updated->warpedMasterAudio = current->warpedMasterAudio;
    bufferManager.publishSlices (updated);
    bumpUiVersion();
}

void MainProcessor::deleteSliceMarker (int sliceIndex)
{
    const auto sample = bufferManager.getSampleSnapshot();
    const auto current = bufferManager.getSlicesSnapshot();
    if (sample == nullptr || current == nullptr)
        return;
    auto generated = sliceManager.deleteMarker (*sample, *current, sliceIndex, bufferManager.nextSliceRevision());
    auto updated = std::make_shared<SliceBank> (*generated);
    updated->warpedMasterAudio = current->warpedMasterAudio;
    bufferManager.publishSlices (updated);
    if (selectedSliceIndex.load() >= updated->size())
        selectedSliceIndex.store (std::max (0, updated->size() - 1), std::memory_order_relaxed);
    bumpUiVersion();
}

void MainProcessor::updateSlice (int sliceIndex, const Slice& updatedSlice, bool triggerStretchRender)
{
    const auto sample = bufferManager.getSampleSnapshot();
    const auto current = bufferManager.getSlicesSnapshot();
    if (sample == nullptr || current == nullptr || sliceIndex < 0 || sliceIndex >= current->size())
        return;

    auto nextBank = std::make_shared<SliceBank> (*current);
    nextBank->revisionId = bufferManager.nextSliceRevision();
    auto& dst = nextBank->slices[static_cast<size_t> (sliceIndex)];
    const bool needsReStretch = (std::abs (dst.pitchSemitones - updatedSlice.pitchSemitones) > 0.01f)
                             || (std::abs (dst.timeStretchRatio - updatedSlice.timeStretchRatio) > 0.005f);
    dst = updatedSlice;
    dst.id = sliceIndex;
    dst.midiNote = kBaseMidiNote + sliceIndex;
    if (needsReStretch)
        dst.processedAudio.reset();

    bufferManager.publishSlices (nextBank);
    bumpUiVersion();

    if (triggerStretchRender && needsReStretch)
        triggerStretchPreRenderAsync();
}

double MainProcessor::computeGlobalTimeStretchRatio (const SampleData& sample, double targetBpm) const
{
    const auto syncMode = static_cast<TempoSyncMode> (static_cast<int> (apvts.getRawParameterValue (ParamIDs::tempoSyncMode)->load()));
    const double rawOrig = bpmOverrideActive.load (std::memory_order_relaxed)
                         ? bpmOverrideValue.load (std::memory_order_relaxed)
                         : (sample.analysis.detectedBpm > 20.0 ? sample.analysis.detectedBpm : 90.0);
    const double origBpm = std::clamp (rawOrig, 40.0, 240.0);

    switch (syncMode)
    {
        case TempoSyncMode::OriginalTempo: return 1.0;
        case TempoSyncMode::HalfTime:      return 2.0;
        case TempoSyncMode::DoubleTime:    return 0.5;
        case TempoSyncMode::HostSync:
        default:
        {
            // Protect free-time rubato/vocal samples with very low tempo confidence from bogus stretching
            if (! bpmOverrideActive.load (std::memory_order_relaxed) && sample.analysis.bpmConfidence < 0.22f)
                return 1.0;

            // Smart half/double octave tempo folding (just like Serato Sample / Ableton Live):
            // e.g., a 72 BPM soul sample in a 140 BPM Trap DAW folds to 144 -> 140 BPM (1.028x, NOT 0.51x!)
            double ratio = origBpm / std::clamp (targetBpm, 40.0, 240.0);
            while (ratio < 0.707) ratio *= 2.0;
            while (ratio > 1.414) ratio *= 0.5;
            // 1.5% deadzone preserves 100% raw bit-accurate MPC punch when sample already matches DAW tempo!
            if (std::abs (ratio - 1.0) < 0.015)
                return 1.0;
            return std::clamp (ratio, 0.5, 2.0);
        }
    }
}

float MainProcessor::computeEffectiveGlobalPitch (const SampleData& sample) const
{
    const float userGlobalPitch = apvts.getRawParameterValue (ParamIDs::globalPitch)->load();
    const int targetRoot = static_cast<int> (apvts.getRawParameterValue (ParamIDs::targetKey)->load());
    const int detectedRoot = keyOverrideActive.load (std::memory_order_relaxed)
                           ? keyOverrideRoot.load (std::memory_order_relaxed)
                           : sample.analysis.detectedKeyRoot;
    const int keyDelta = PitchShiftProcessor::computeKeyShiftSemitones (detectedRoot, targetRoot);
    return std::clamp (userGlobalPitch + static_cast<float> (keyDelta), -24.0f, 24.0f);
}

void MainProcessor::triggerStretchPreRenderAsync()
{
    const auto sample = bufferManager.getSampleSnapshot();
    const auto slices = bufferManager.getSlicesSnapshot();
    if (sample == nullptr || slices == nullptr || slices->empty())
        return;

    const double targetBpm = getEffectiveBpm();
    const double globalPitch = computeEffectiveGlobalPitch (*sample);
    const double globalStretch = computeGlobalTimeStretchRatio (*sample, targetBpm);
    const auto qual = static_cast<StretchQuality> (static_cast<int> (apvts.getRawParameterValue (ParamIDs::stretchQuality)->load()));
    const bool formants = apvts.getRawParameterValue (ParamIDs::formantPreserve)->load() > 0.5f;
    const uint64_t expectedSliceRev = slices->revisionId;

    const bool needsGlobalWarp = (std::abs (globalPitch) > 0.01) || (std::abs (globalStretch - 1.0) > 0.005);
    bool anySliceOverride = false;
    for (const auto& sl : slices->slices)
    {
        if (std::abs (sl.pitchSemitones) > 0.01f || std::abs (sl.timeStretchRatio - 1.0f) > 0.005f || sl.processedAudio != nullptr)
        {
            anySliceOverride = true;
            break;
        }
    }

    // Early out if nothing needs warping and no stale warped buffer needs clearing
    if (! needsGlobalWarp && ! anySliceOverride && slices->warpedMasterAudio == nullptr)
        return;

    lastWarpedTargetBpm.store (targetBpm, std::memory_order_relaxed);

    workerPool.addJob ([this, sample, slices, globalPitch, globalStretch, qual, formants, expectedSliceRev, needsGlobalWarp]()
    {
        auto renderedBank = std::make_shared<SliceBank> (*slices);
        bool changed = false;

        // Render ONE continuous phase-coherent warpedMasterAudio for the whole sample (up to 45s safety cap)
        // so MPC play-through flows seamlessly across every chop at exact DAW BPM & key!
        const bool canWarpWholeSample = needsGlobalWarp && sample->getDurationSeconds() <= 45.0;
        if (canWarpWholeSample)
        {
            auto warped = std::make_shared<ProcessedSliceAudio>();
            warped->buffer = masterStretchProcessor.process (sample->buffer, sample->sampleRate,
                                                             globalStretch, globalPitch,
                                                             qual, formants, true);
            warped->sampleRate = sample->sampleRate;
            warped->pitchSemitones = static_cast<float> (globalPitch);
            warped->timeStretchRatio = static_cast<float> (globalStretch);
            warped->formantPreserved = formants;
            renderedBank->warpedMasterAudio = std::move (warped);
            changed = true;
        }
        else if (renderedBank->warpedMasterAudio != nullptr)
        {
            renderedBank->warpedMasterAudio.reset();
            changed = true;
        }

        // Only render per-slice processedAudio for slices with custom per-slice pitch/stretch overrides
        // (or if sample exceeded the 45s whole-sample cap)
        for (auto& sl : renderedBank->slices)
        {
            const bool hasPerSlice = (std::abs (sl.pitchSemitones) > 0.01f) || (std::abs (sl.timeStretchRatio - 1.0f) > 0.005f);
            if (hasPerSlice || (needsGlobalWarp && ! canWarpWholeSample))
            {
                sl.processedAudio = pitchShiftProcessor.renderSlice (*sample, sl, globalPitch, globalStretch, qual, formants);
                changed = true;
            }
            else if (sl.processedAudio != nullptr)
            {
                sl.processedAudio.reset();
                changed = true;
            }
        }

        // Only publish if slice bank wasn't superseded while rendering
        const auto latest = bufferManager.getSlicesSnapshot();
        if (changed && latest != nullptr && latest->revisionId == expectedSliceRev)
        {
            renderedBank->revisionId = bufferManager.nextSliceRevision();
            bufferManager.publishSlices (renderedBank);
            bumpUiVersion();
        }
    });
}

FlipRequest MainProcessor::buildFlipRequest() const
{
    FlipRequest req;
    req.style = static_cast<FlipStyle> (static_cast<int> (apvts.getRawParameterValue (ParamIDs::style)->load()));
    req.seed = currentSeed.load (std::memory_order_relaxed);
    req.bpm = getEffectiveBpm();
    req.lengthBars = 4;
    req.variation = apvts.getRawParameterValue (ParamIDs::variation)->load();
    req.complexity = apvts.getRawParameterValue (ParamIDs::complexity)->load();
    req.swing = apvts.getRawParameterValue (ParamIDs::swing)->load();
    req.intensity = apvts.getRawParameterValue (ParamIDs::intensity)->load();
    req.humanize = apvts.getRawParameterValue (ParamIDs::humanize)->load();
    req.targetKeyRoot = static_cast<int> (apvts.getRawParameterValue (ParamIDs::targetKey)->load());
    req.targetMode = static_cast<MusicalMode> (static_cast<int> (apvts.getRawParameterValue (ParamIDs::targetMode)->load()));
    req.pitchScaleMode = static_cast<PitchScaleMode> (static_cast<int> (apvts.getRawParameterValue (ParamIDs::pitchScaleMode)->load()));
    req.halfTime = apvts.getRawParameterValue (ParamIDs::halfTime)->load() > 0.5f;
    req.doubleTime = apvts.getRawParameterValue (ParamIDs::doubleTime)->load() > 0.5f;
    req.lockRhythm = apvts.getRawParameterValue (ParamIDs::lockRhythm)->load() > 0.5f;
    req.lockMelody = apvts.getRawParameterValue (ParamIDs::lockMelody)->load() > 0.5f;
    return req;
}

void MainProcessor::randomizeSeed()
{
    uint64_t s = currentSeed.load (std::memory_order_relaxed);
    // SplitMix64 step guarantees clean, non-zero, non-repeating 6-digit displayable seeds
    s += 0x9E3779B97F4A7C15ULL;
    uint64_t z = s;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    z = z ^ (z >> 31);
    currentSeed.store (100000ULL + (z % 899999ULL), std::memory_order_relaxed);
}

void MainProcessor::setSeed (uint64_t newSeed)
{
    currentSeed.store (newSeed == 0 ? 1ULL : newSeed, std::memory_order_relaxed);
    bumpUiVersion();
}

void MainProcessor::triggerFlip (bool generateNewSeed)
{
    const auto slices = bufferManager.getSlicesSnapshot();
    if (slices == nullptr || slices->empty())
        return;

    if (generateNewSeed)
        randomizeSeed();

    const auto prevPat = bufferManager.getPatternSnapshot();
    const auto req = buildFlipRequest();

    FlipPattern generated;
    {
        std::lock_guard<std::mutex> lock (engineMutex);
        generated = flipEngine.generateFlip (*slices, req, bufferManager.nextPatternRevision(), prevPat.get());
        flipEngine.pushHistory (generated);
    }

    bufferManager.publishPattern (std::make_shared<FlipPattern> (std::move (generated)));
    bumpUiVersion();
}

void MainProcessor::triggerMutate()
{
    const auto slices = bufferManager.getSlicesSnapshot();
    const auto curPat = bufferManager.getPatternSnapshot();
    if (slices == nullptr || slices->empty())
        return;
    if (curPat == nullptr)
    {
        triggerFlip (true);
        return;
    }

    randomizeSeed();
    const auto req = buildFlipRequest();

    FlipPattern mutated;
    {
        std::lock_guard<std::mutex> lock (engineMutex);
        mutated = flipEngine.mutateFlip (*slices, *curPat, req, bufferManager.nextPatternRevision());
        flipEngine.pushHistory (mutated);
    }

    bufferManager.publishPattern (std::make_shared<FlipPattern> (std::move (mutated)));
    bumpUiVersion();
}

void MainProcessor::triggerSurpriseMe()
{
    const auto slices = bufferManager.getSlicesSnapshot();
    if (slices == nullptr || slices->empty())
        return;

    randomizeSeed();
    const auto req = buildFlipRequest();

    FlipPattern bold;
    {
        std::lock_guard<std::mutex> lock (engineMutex);
        bold = flipEngine.surpriseMe (*slices, req, bufferManager.nextPatternRevision());
        flipEngine.pushHistory (bold);
    }

    bufferManager.publishPattern (std::make_shared<FlipPattern> (std::move (bold)));
    bumpUiVersion();
}

bool MainProcessor::canUndoFlip() const
{
    std::lock_guard<std::mutex> lock (engineMutex);
    return flipEngine.canUndo();
}

bool MainProcessor::canRedoFlip() const
{
    std::lock_guard<std::mutex> lock (engineMutex);
    return flipEngine.canRedo();
}

void MainProcessor::undoFlip()
{
    std::lock_guard<std::mutex> lock (engineMutex);
    if (const auto* pat = flipEngine.undo())
    {
        auto copy = std::make_shared<FlipPattern> (*pat);
        copy->revisionId = bufferManager.nextPatternRevision();
        currentSeed.store (copy->seed, std::memory_order_relaxed);
        bufferManager.publishPattern (copy);
        bumpUiVersion();
    }
}

void MainProcessor::redoFlip()
{
    std::lock_guard<std::mutex> lock (engineMutex);
    if (const auto* pat = flipEngine.redo())
    {
        auto copy = std::make_shared<FlipPattern> (*pat);
        copy->revisionId = bufferManager.nextPatternRevision();
        currentSeed.store (copy->seed, std::memory_order_relaxed);
        bufferManager.publishPattern (copy);
        bumpUiVersion();
    }
}

void MainProcessor::jumpToHistoryIndex (int index)
{
    std::lock_guard<std::mutex> lock (engineMutex);
    if (const auto* pat = flipEngine.jumpToHistory (index))
    {
        auto copy = std::make_shared<FlipPattern> (*pat);
        copy->revisionId = bufferManager.nextPatternRevision();
        currentSeed.store (copy->seed, std::memory_order_relaxed);
        bufferManager.publishPattern (copy);
        bumpUiVersion();
    }
}

std::vector<FlipSnapshot> MainProcessor::getFlipHistory() const
{
    std::lock_guard<std::mutex> lock (engineMutex);
    return flipEngine.getHistory();
}

int MainProcessor::getFlipHistoryIndex() const
{
    std::lock_guard<std::mutex> lock (engineMutex);
    return flipEngine.getHistoryIndex();
}

void MainProcessor::toggleFavoriteFlip()
{
    std::lock_guard<std::mutex> lock (engineMutex);
    flipEngine.toggleFavoriteCurrent();
    bumpUiVersion();
}

bool MainProcessor::isCurrentFlipFavorite() const
{
    std::lock_guard<std::mutex> lock (engineMutex);
    return flipEngine.isCurrentFavorite();
}

void MainProcessor::switchABSlot (int slotIndex)
{
    const auto curPat = bufferManager.getPatternSnapshot();
    std::lock_guard<std::mutex> lock (engineMutex);
    const int curSlot = flipEngine.getActiveSlot();
    if (curPat != nullptr)
        flipEngine.storeSlot (curSlot, *curPat);

    flipEngine.setActiveSlot (slotIndex);
    if (const auto* target = flipEngine.getSlot (slotIndex))
    {
        auto copy = std::make_shared<FlipPattern> (*target);
        copy->revisionId = bufferManager.nextPatternRevision();
        currentSeed.store (copy->seed, std::memory_order_relaxed);
        bufferManager.publishPattern (copy);
    }
    else if (curPat != nullptr)
    {
        // Initialize empty B slot with a fresh variation on first click!
        const auto slices = bufferManager.getSlicesSnapshot();
        if (slices != nullptr && ! slices->empty())
        {
            randomizeSeed();
            auto req = buildFlipRequest();
            auto fresh = flipEngine.generateFlip (*slices, req, bufferManager.nextPatternRevision());
            flipEngine.storeSlot (slotIndex, fresh);
            bufferManager.publishPattern (std::make_shared<FlipPattern> (std::move (fresh)));
        }
    }
    bumpUiVersion();
}

int MainProcessor::getActiveABSlot() const
{
    std::lock_guard<std::mutex> lock (engineMutex);
    return flipEngine.getActiveSlot();
}

void MainProcessor::togglePatternStep (int sliceIndex, double startBeat, double durationBeats)
{
    const auto slices = bufferManager.getSlicesSnapshot();
    const auto curPat = bufferManager.getPatternSnapshot();
    if (slices == nullptr || curPat == nullptr || sliceIndex < 0 || sliceIndex >= slices->size())
        return;

    auto nextPat = std::make_shared<FlipPattern> (*curPat);
    nextPat->revisionId = bufferManager.nextPatternRevision();

    auto it = std::find_if (nextPat->events.begin(), nextPat->events.end(), [&] (const PatternEvent& ev) {
        return ev.sliceIndex == sliceIndex && std::abs (ev.startBeat - startBeat) < 0.12;
    });

    if (it != nextPat->events.end())
    {
        nextPat->events.erase (it);
    }
    else
    {
        PatternEvent ev;
        ev.sliceIndex = sliceIndex;
        ev.triggerMidiNote = slices->slices[static_cast<size_t> (sliceIndex)].midiNote;
        ev.midiChannel = 1;
        ev.startBeat = startBeat;
        ev.durationBeats = durationBeats;
        ev.velocity = 0.88f;
        nextPat->events.push_back (ev);
        std::sort (nextPat->events.begin(), nextPat->events.end(), [] (const PatternEvent& a, const PatternEvent& b) {
            return a.startBeat < b.startBeat;
        });
    }

    {
        std::lock_guard<std::mutex> lock (engineMutex);
        flipEngine.pushHistory (*nextPat, "Edited Pattern");
    }
    bufferManager.publishPattern (nextPat);
    bumpUiVersion();
}

void MainProcessor::setAuditionPlaying (bool shouldPlay)
{
    auditionPlaying.store (shouldPlay, std::memory_order_relaxed);
    if (! shouldPlay)
    {
        currentPlayheadBeat.store (0.0, std::memory_order_relaxed);
    }
    bumpUiVersion();
}

void MainProcessor::triggerUiNoteOn (int midiNote, float velocity)
{
    int s1 = 0, n1 = 0, s2 = 0, n2 = 0;
    uiMidiFifo.prepareToWrite (1, s1, n1, s2, n2);
    if (n1 > 0)
        uiMidiQueue[static_cast<size_t> (s1)] = { midiNote, std::clamp (velocity, 0.05f, 1.0f), true };
    uiMidiFifo.finishedWrite (n1);
}

void MainProcessor::triggerUiNoteOff (int midiNote)
{
    int s1 = 0, n1 = 0, s2 = 0, n2 = 0;
    uiMidiFifo.prepareToWrite (1, s1, n1, s2, n2);
    if (n1 > 0)
        uiMidiQueue[static_cast<size_t> (s1)] = { midiNote, 0.0f, false };
    uiMidiFifo.finishedWrite (n1);
}

void MainProcessor::startMidiLearn (const juce::String& paramId)
{
    std::lock_guard<std::mutex> lock (midiLearnMutex);
    midiLearnPendingParam = paramId;
}

void MainProcessor::cancelMidiLearn()
{
    std::lock_guard<std::mutex> lock (midiLearnMutex);
    midiLearnPendingParam.clear();
}

juce::String MainProcessor::getMidiLearnTarget() const
{
    std::lock_guard<std::mutex> lock (midiLearnMutex);
    return midiLearnPendingParam;
}

EffectsParams MainProcessor::buildCurrentEffectsParams (double bpm) const
{
    EffectsParams fx;
    fx.filterEnabled   = apvts.getRawParameterValue (ParamIDs::fxFilterEnable)->load() > 0.5f;
    fx.filterMode      = static_cast<FilterMode> (static_cast<int> (apvts.getRawParameterValue (ParamIDs::fxFilterMode)->load()));
    fx.filterCutoffHz  = apvts.getRawParameterValue (ParamIDs::fxFilterCutoff)->load();
    fx.filterResonance = apvts.getRawParameterValue (ParamIDs::fxFilterReso)->load();
    fx.filterDrive     = apvts.getRawParameterValue (ParamIDs::fxFilterDrive)->load();

    fx.tapeEnabled     = apvts.getRawParameterValue (ParamIDs::fxTapeEnable)->load() > 0.5f;
    fx.tapeSaturation  = apvts.getRawParameterValue (ParamIDs::fxTapeSat)->load();
    fx.tapeWow         = apvts.getRawParameterValue (ParamIDs::fxTapeWow)->load();
    fx.tapeFlutter     = apvts.getRawParameterValue (ParamIDs::fxTapeFlutter)->load();
    fx.tapeNoise       = apvts.getRawParameterValue (ParamIDs::fxTapeNoise)->load();

    fx.compEnabled     = apvts.getRawParameterValue (ParamIDs::fxCompEnable)->load() > 0.5f;
    fx.compThresholdDb = apvts.getRawParameterValue (ParamIDs::fxCompThresh)->load();
    fx.compRatio       = apvts.getRawParameterValue (ParamIDs::fxCompRatio)->load();
    fx.compAttackMs    = apvts.getRawParameterValue (ParamIDs::fxCompAttack)->load();
    fx.compReleaseMs   = apvts.getRawParameterValue (ParamIDs::fxCompRelease)->load();
    fx.transientAttack = apvts.getRawParameterValue (ParamIDs::fxTransAttack)->load();
    fx.transientSustain= apvts.getRawParameterValue (ParamIDs::fxTransSustain)->load();
    fx.limiterEnabled  = apvts.getRawParameterValue (ParamIDs::fxLimiterEnable)->load() > 0.5f;

    fx.reverbEnabled   = apvts.getRawParameterValue (ParamIDs::fxReverbEnable)->load() > 0.5f;
    fx.reverbMix       = apvts.getRawParameterValue (ParamIDs::fxReverbMix)->load();
    fx.reverbSize      = apvts.getRawParameterValue (ParamIDs::fxReverbSize)->load();
    fx.reverbDamping   = apvts.getRawParameterValue (ParamIDs::fxReverbDamp)->load();

    fx.delayEnabled    = apvts.getRawParameterValue (ParamIDs::fxDelayEnable)->load() > 0.5f;
    fx.delayMix        = apvts.getRawParameterValue (ParamIDs::fxDelayMix)->load();
    fx.delayFeedback   = apvts.getRawParameterValue (ParamIDs::fxDelayFeedback)->load();
    const int divIdx   = static_cast<int> (apvts.getRawParameterValue (ParamIDs::fxDelayDivision)->load());
    static constexpr float kDivBeats[4] = { 1.0f, 0.75f, 0.5f, 0.25f };
    fx.delayDivisionBeats = kDivBeats[std::clamp (divIdx, 0, 3)];
    fx.hostBpm         = bpm;

    fx.stereoWidth     = apvts.getRawParameterValue (ParamIDs::stereoWidth)->load();
    fx.outputGainDb    = apvts.getRawParameterValue (ParamIDs::outputGainDb)->load();
    return fx;
}

AudioExportOptions MainProcessor::buildDefaultExportOptions() const
{
    AudioExportOptions opts;
    opts.sampleRate = currentSampleRate > 0.0 ? currentSampleRate : 44100.0;
    opts.bitDepth = ExportBitDepth::Bits24;
    opts.renderBpm = getEffectiveBpm();
    opts.tailSeconds = 1.5;
    opts.includeTail = true;
    opts.normalize = false;
    opts.highQualityStretch = true;
    opts.preserveFormants = apvts.getRawParameterValue (ParamIDs::formantPreserve)->load() > 0.5f;
    opts.autoFadeEnabled = apvts.getRawParameterValue (ParamIDs::autoFade)->load() > 0.5f;
    opts.maxVoices = static_cast<int> (apvts.getRawParameterValue (ParamIDs::maxVoices)->load());
    opts.polyphonic = apvts.getRawParameterValue (ParamIDs::polyMode)->load() > 0.5f;

    if (const auto s = bufferManager.getSampleSnapshot())
    {
        opts.globalPitchSemitones = computeEffectiveGlobalPitch (*s);
        opts.globalTimeStretchRatio = computeGlobalTimeStretchRatio (*s, opts.renderBpm);
    }
    return opts;
}

juce::File MainProcessor::prepareAudioDragOut (const AudioExportOptions* customOpts) const
{
    const auto sample = bufferManager.getSampleSnapshot();
    const auto slices = bufferManager.getSlicesSnapshot();
    const auto pattern = bufferManager.getPatternSnapshot();
    if (sample == nullptr || slices == nullptr || pattern == nullptr)
        return {};

    const auto opts = customOpts != nullptr ? *customOpts : buildDefaultExportOptions();
    const auto fx = buildCurrentEffectsParams (opts.renderBpm);
    return exportManager.prepareAudioDragOutFile (*sample, *slices, *pattern, fx, opts);
}

juce::File MainProcessor::prepareMidiDragOut() const
{
    const auto pattern = bufferManager.getPatternSnapshot();
    if (pattern == nullptr)
        return {};
    return exportManager.prepareMidiDragOutFile (*pattern, getEffectiveBpm());
}

bool MainProcessor::exportAudioToFile (const juce::File& file, const AudioExportOptions& opts) const
{
    const auto sample = bufferManager.getSampleSnapshot();
    const auto slices = bufferManager.getSlicesSnapshot();
    const auto pattern = bufferManager.getPatternSnapshot();
    if (sample == nullptr || slices == nullptr || pattern == nullptr)
        return false;
    return exportManager.exportFlipAudio (*sample, *slices, *pattern, buildCurrentEffectsParams (opts.renderBpm), opts, file);
}

int MainProcessor::exportSlicesToDirectory (const juce::File& dir, const AudioExportOptions& opts) const
{
    const auto sample = bufferManager.getSampleSnapshot();
    const auto slices = bufferManager.getSlicesSnapshot();
    if (sample == nullptr || slices == nullptr)
        return 0;
    return exportManager.exportIndividualSlices (*sample, *slices, buildCurrentEffectsParams (opts.renderBpm), opts, dir, true);
}

bool MainProcessor::exportMidiToFile (const juce::File& file) const
{
    const auto pattern = bufferManager.getPatternSnapshot();
    if (pattern == nullptr)
        return false;
    return exportManager.exportFlipMidi (*pattern, file, getEffectiveBpm());
}

std::shared_ptr<const HarmonicAnalysisOutput> MainProcessor::getHarmonicAnalysis() const
{
    std::lock_guard<std::mutex> lock (engineMutex);
    return harmonicAnalysis;
}

void MainProcessor::refreshChordSuggestions()
{
    const int tgtRoot = static_cast<int> (apvts.getRawParameterValue (ParamIDs::targetKey)->load());
    const auto tgtMode = static_cast<MusicalMode> (static_cast<int> (apvts.getRawParameterValue (ParamIDs::targetMode)->load()));
    const auto style = static_cast<FlipStyle> (static_cast<int> (apvts.getRawParameterValue (ParamIDs::style)->load()));
    const double bpm = getEffectiveBpm();
    const int detRoot = getDetectedKeyRoot();
    const int globalShift = static_cast<int> (std::round (apvts.getRawParameterValue (ParamIDs::globalPitch)->load()));
    const int totalShift = PitchShiftProcessor::computeKeyShiftSemitones (detRoot, tgtRoot) + globalShift;
    const int effectiveKeyRoot = ((tgtRoot + globalShift) % 12 + 12) % 12;
    const bool useFlats = shouldUseFlatsForKey (effectiveKeyRoot, tgtMode);

    std::lock_guard<std::mutex> lock (engineMutex);
    if (harmonicAnalysisRaw == nullptr)
        return;

    auto updated = std::make_shared<HarmonicAnalysisOutput> (*harmonicAnalysisRaw);
    updated->bpmUsed = bpm;
    updated->keyRootUsed = effectiveKeyRoot;
    updated->modeUsed = tgtMode;
    updated->transcribedNotes = HarmonicMidiEngine::transposeNotes (harmonicAnalysisRaw->transcribedNotes, totalShift);
    updated->detectedChords = HarmonicMidiEngine::transposeChords (harmonicAnalysisRaw->detectedChords, totalShift, useFlats);
    updated->suggestions = harmonicMidiEngine.generateSuggestions (effectiveKeyRoot, tgtMode, style, updated->detectedChords, 16.0);
    harmonicAnalysis = std::move (updated);
    bumpUiVersion();
}

void MainProcessor::auditionChord (const std::vector<int>& midiNotes)
{
    if (! midiNotes.empty())
        chordAuditionSynth.playChord (midiNotes, 1.35f);
}

void MainProcessor::auditionChordProgression (int progressionIndex)
{
    const auto h = getHarmonicAnalysis();
    if (h == nullptr || progressionIndex < 0 || progressionIndex >= static_cast<int> (h->suggestions.size()))
        return;
    chordAuditionSynth.playProgression (h->suggestions[static_cast<size_t> (progressionIndex)], getEffectiveBpm());
}

void MainProcessor::auditionSampleMidi()
{
    const auto h = getHarmonicAnalysis();
    if (h == nullptr || h->transcribedNotes.empty())
        return;
    chordAuditionSynth.playTranscribedNotes (h->transcribedNotes, getEffectiveBpm());
}

void MainProcessor::stopChordAudition()
{
    chordAuditionSynth.stop();
}

bool MainProcessor::exportSampleMidiToFile (const juce::File& file) const
{
    const auto h = getHarmonicAnalysis();
    if (h == nullptr || h->transcribedNotes.empty())
        return false;
    const auto sample = bufferManager.getSampleSnapshot();
    const juce::String name = sample != nullptr ? sample->displayName : "Sample";
    return HarmonicMidiEngine::exportTranscribedMidi (h->transcribedNotes, getEffectiveBpm(), file, name + " MIDI");
}

bool MainProcessor::exportChordProgressionToFile (int progressionIndex, const juce::File& file) const
{
    const auto h = getHarmonicAnalysis();
    if (h == nullptr || progressionIndex < 0 || progressionIndex >= static_cast<int> (h->suggestions.size()))
        return false;
    return HarmonicMidiEngine::exportChordProgressionMidi (h->suggestions[static_cast<size_t> (progressionIndex)], getEffectiveBpm(), file);
}

juce::File MainProcessor::prepareSampleMidiDragOut() const
{
    const auto sample = bufferManager.getSampleSnapshot();
    const juce::String base = (sample != nullptr ? sample->displayName.upToLastOccurrenceOf (".", false, false) : "Sample")
                                  .retainCharacters ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-");
    const auto f = ExportManager::getExportTempDirectory().getChildFile ("FlipDNA_" + base + "_SampleMIDI.mid");
    if (exportSampleMidiToFile (f))
        return f;
    return {};
}

juce::File MainProcessor::prepareChordProgressionDragOut (int progressionIndex) const
{
    const auto h = getHarmonicAnalysis();
    if (h == nullptr || progressionIndex < 0 || progressionIndex >= static_cast<int> (h->suggestions.size()))
        return {};
    const auto& prog = h->suggestions[static_cast<size_t> (progressionIndex)];
    const juce::String clean = prog.name.retainCharacters ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-");
    const auto f = ExportManager::getExportTempDirectory().getChildFile (
        "FlipDNA_Chords_" + getKeyDisplayName (prog.keyRoot, prog.mode) + "_" + clean + ".mid");
    if (exportChordProgressionToFile (progressionIndex, f))
        return f;
    return {};
}

} // namespace flipdna

#if ! defined (FLIPDNA_HEADLESS_BUILD)
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new flipdna::MainProcessor();
}
#endif
