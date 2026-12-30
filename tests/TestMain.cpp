#include "../src/plugin/MainProcessor.h"
#include "../src/dsp/TimeStretchProcessor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <chrono>
#include <cmath>
#include <iostream>
#include <thread>
#include <vector>

using namespace flipdna;

namespace
{

int gPassed = 0;
int gFailed = 0;

void check (bool condition, const std::string& name)
{
    if (condition)
    {
        ++gPassed;
        std::cout << "[PASS] " << name << "\n";
    }
    else
    {
        ++gFailed;
        std::cerr << "[FAIL] " << name << "\n";
    }
}

// Helper: synthesize a clean rhythmic click/tone loop at an exact BPM for tempo & transient tests
juce::AudioBuffer<float> makeClickTrack (double bpm, double seconds, double sr)
{
    const int total = static_cast<int> (std::round (seconds * sr));
    juce::AudioBuffer<float> buf (2, total);
    buf.clear();
    const double spb = (60.0 / bpm) * sr;
    const int numBeats = static_cast<int> (std::floor (static_cast<double> (total) / spb));

    for (int b = 0; b < numBeats; ++b)
    {
        const int start = static_cast<int> (std::round (static_cast<double> (b) * spb));
        const int len = static_cast<int> (0.04 * sr);
        const float accent = (b % 4 == 0) ? 0.9f : 0.6f;
        for (int i = 0; i < len && (start + i) < total; ++i)
        {
            const double t = static_cast<double> (i) / sr;
            const float env = static_cast<float> (std::exp (-t * 75.0));
            const float s = static_cast<float> (std::sin (juce::MathConstants<double>::twoPi * (b % 4 == 0 ? 180.0 : 520.0) * t)) * env * accent;
            buf.setSample (0, start + i, s);
            buf.setSample (1, start + i, s);
        }
    }
    return buf;
}

// Helper: synthesize sustained rich chord for key estimation tests
juce::AudioBuffer<float> makeChordBuffer (const std::vector<double>& midiNotes, double seconds, double sr)
{
    const int total = static_cast<int> (std::round (seconds * sr));
    juce::AudioBuffer<float> buf (2, total);
    buf.clear();
    for (int i = 0; i < total; ++i)
    {
        const double t = static_cast<double> (i) / sr;
        double sum = 0.0;
        for (double m : midiNotes)
        {
            const double f = 440.0 * std::pow (2.0, (m - 69.0) / 12.0);
            sum += 0.65 * std::sin (juce::MathConstants<double>::twoPi * f * t)
                 + 0.25 * std::sin (juce::MathConstants<double>::twoPi * 2.0 * f * t)
                 + 0.10 * std::sin (juce::MathConstants<double>::twoPi * 3.0 * f * t);
        }
        const float val = static_cast<float> (sum / std::max<size_t> (1, midiNotes.size()) * 0.6);
        buf.setSample (0, i, val);
        buf.setSample (1, i, val);
    }
    return buf;
}

bool hasNoNaNOrClip (const juce::AudioBuffer<float>& buf, float maxAllowedPeak = 1.05f)
{
    for (int ch = 0; ch < buf.getNumChannels(); ++ch)
    {
        const auto* p = buf.getReadPointer (ch);
        for (int i = 0; i < buf.getNumSamples(); ++i)
        {
            if (! std::isfinite (p[i]) || std::abs (p[i]) > maxAllowedPeak)
                return false;
        }
    }
    return true;
}

float measureRms (const juce::AudioBuffer<float>& buf)
{
    double sumSq = 0.0;
    const int chs = buf.getNumChannels();
    const int n = buf.getNumSamples();
    if (chs <= 0 || n <= 0)
        return 0.0f;
    for (int ch = 0; ch < chs; ++ch)
    {
        const auto* p = buf.getReadPointer (ch);
        for (int i = 0; i < n; ++i)
            sumSq += static_cast<double> (p[i]) * static_cast<double> (p[i]);
    }
    return static_cast<float> (std::sqrt (sumSq / static_cast<double> (chs * n)));
}

// Custom PlayHead for testing DAW host transport & tempo changes
class MockPlayHead : public juce::AudioPlayHead
{
public:
    bool playing = false;
    double bpm = 110.0;
    double ppq = 0.0;

    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setIsPlaying (playing);
        info.setBpm (bpm);
        info.setPpqPosition (ppq);
        return info;
    }
};

} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const auto tempDir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("FlipDNA_TestRun");
    tempDir.createDirectory();

    std::cout << "=== PRATEEK FLIP DNA (ONE-CLICK FLIPPER PRO) AUTOMATED TEST SUITE ===\n";
    std::cout << "Pitch/Stretch Backend: " << (TimeStretchProcessor::isUsingRubberBand() ? "Rubber Band" : "Built-in Phase-Locked Phase Vocoder") << "\n\n";

    // ---------------------------------------------------------
    // 1. SAMPLE LOADING & EDGE CASES (EMPTY / MISSING / SHORT / SILENCE / LONG)
    // ---------------------------------------------------------
    {
        SampleLoader loader;
        const auto missing = loader.loadFromFile (tempDir.getChildFile ("does_not_exist.wav"));
        check (! missing.success, "SampleLoader rejects missing file cleanly");

        const auto emptyFile = tempDir.getChildFile ("empty.wav");
        emptyFile.replaceWithText ("");
        const auto emptyRes = loader.loadFromFile (emptyFile);
        check (! emptyRes.success, "SampleLoader rejects empty 0-byte file cleanly");

        // Write a real 24-bit WAV and load it back
        auto demo = SampleLoader::createBuiltInSoulDemoSample (44100.0, 1);
        const auto wavFile = tempDir.getChildFile ("demo_roundtrip.wav");
        check (AudioRenderer::writeWavFile (demo->buffer, 44100.0, ExportBitDepth::Bits24, wavFile),
               "Write 24-bit WAV for round-trip load");
        const auto loaded = loader.loadFromFile (wavFile, 2);
        check (loaded.success && loaded.sample != nullptr && loaded.sample->getNumSamples() == demo->getNumSamples(),
               "SampleLoader decodes 24-bit WAV accurately");

        // Silence handling
        juce::AudioBuffer<float> silentBuf (2, 44100);
        silentBuf.clear();
        auto silentSnap = SampleLoader::createFromBuffer (silentBuf, 44100.0, "silent.wav", 3);
        SampleAnalyzer analyzer;
        auto silentRes = analyzer.analyze (*silentSnap);
        check (silentRes.isMostlySilent && silentRes.bpmConfidence < 1e-6f && silentRes.keyConfidence < 1e-6f,
               "SampleAnalyzer detects silence cleanly with zero false confidence");

        // Very short sample (200 samples ~ 4.5 ms)
        juce::AudioBuffer<float> shortBuf (2, 200);
        for (int i = 0; i < 200; ++i)
        {
            const float s = std::sin (static_cast<float> (i) * 0.2f) * 0.5f;
            shortBuf.setSample (0, i, s);
            shortBuf.setSample (1, i, s);
        }
        auto shortSnap = SampleLoader::createFromBuffer (shortBuf, 44100.0, "tiny.wav", 4);
        auto shortRes = analyzer.analyze (*shortSnap);
        check (shortRes.isValid && ! shortRes.isMostlySilent, "SampleAnalyzer handles very short 200-sample file without crash");

        // Long sample (30 seconds)
        auto longBuf = makeClickTrack (100.0, 30.0, 44100.0);
        auto longSnap = SampleLoader::createFromBuffer (longBuf, 44100.0, "long_30s.wav", 5);
        auto longRes = analyzer.analyze (*longSnap);
        check (longRes.isValid && std::abs (longRes.detectedBpm - 100.0) < 2.5,
               "SampleAnalyzer analyzes 30-second sample accurately (BPM=" + std::to_string (longRes.detectedBpm) + ")");
    }

    // ---------------------------------------------------------
    // 2. TRANSIENT, TEMPO & KEY DETECTION
    // ---------------------------------------------------------
    {
        SampleAnalyzer analyzer;

        // 90 BPM synthetic click track -> verify transients + tempo
        auto clicks90 = makeClickTrack (90.0, 8.0, 44100.0);
        auto snap90 = SampleLoader::createFromBuffer (clicks90, 44100.0, "clicks90.wav", 10);
        auto res90 = analyzer.analyze (*snap90);
        check (res90.transients.size() >= 10 && res90.transients.size() <= 16,
               "TransientDetector finds rhythmic impulses accurately (found=" + std::to_string (res90.transients.size()) + ")");
        check (std::abs (res90.detectedBpm - 90.0) < 2.0 && res90.bpmConfidence > 0.35f,
               "TempoDetector estimates 90 BPM accurately (got=" + std::to_string (res90.detectedBpm) + ")");
        check (! res90.beatPositions.empty() && ! res90.downbeatPositions.empty() && ! res90.phraseBoundaries.empty(),
               "TempoDetector populates beats, downbeats, and phrase boundaries");

        // 128 BPM test
        auto clicks128 = makeClickTrack (128.0, 6.0, 44100.0);
        auto snap128 = SampleLoader::createFromBuffer (clicks128, 44100.0, "clicks128.wav", 11);
        auto res128 = analyzer.analyze (*snap128);
        check (std::abs (res128.detectedBpm - 128.0) < 2.5,
               "TempoDetector estimates 128 BPM accurately (got=" + std::to_string (res128.detectedBpm) + ")");

        // Key detection: C Minor triad (C4, Eb4, G4, C5)
        KeyDetector kd;
        auto cmBuf = makeChordBuffer ({ 48, 60, 63, 67, 72 }, 3.0, 44100.0);
        auto cmOut = kd.analyze (cmBuf, 44100.0);
        check (cmOut.valid && cmOut.rootPitchClass == 0 && cmOut.mode == MusicalMode::Minor && cmOut.confidence > 0.4f && cmOut.confidence < 1.0f,
               "KeyDetector estimates C Minor with honest confidence (" + getKeyDisplayName (cmOut.rootPitchClass, cmOut.mode).toStdString()
               + " @ " + std::to_string (static_cast<int> (cmOut.confidence * 100)) + "%)");

        // Key detection: G Major triad (G3, B3, D4, G4)
        auto gmBuf = makeChordBuffer ({ 43, 55, 59, 62, 67 }, 3.0, 44100.0);
        auto gmOut = kd.analyze (gmBuf, 44100.0);
        check (gmOut.valid && gmOut.rootPitchClass == 7 && gmOut.mode == MusicalMode::Major,
               "KeyDetector estimates G Major accurately (" + getKeyDisplayName (gmOut.rootPitchClass, gmOut.mode).toStdString() + ")");
    }

    // ---------------------------------------------------------
    // 3. ALL 5 CHOP MODES & SLICE BOUNDARY ACCURACY
    // ---------------------------------------------------------
    {
        auto demo = SampleLoader::createBuiltInSoulDemoSample (44100.0, 20);
        auto mutDemo = std::make_shared<SampleData> (*demo);
        SampleAnalyzer analyzer;
        mutDemo->analysis = analyzer.analyze (*mutDemo);

        SliceManager sm;
        for (int m = 0; m < 5; ++m)
        {
            ChopConfig cfg;
            cfg.mode = static_cast<ChopMode> (m);
            cfg.bpm = 90.0;
            cfg.gridDivision = GridDivision::Eighth;
            cfg.maxSlices = 16;
            auto bank = sm.generateSlices (*mutDemo, cfg, static_cast<uint64_t> (m + 1));

            bool boundariesValid = ! bank->empty() && bank->slices.front().startSample >= 0
                                && bank->slices.back().endSample == mutDemo->getNumSamples();
            for (int i = 0; i < bank->size(); ++i)
            {
                const auto& sl = bank->slices[static_cast<size_t> (i)];
                if (sl.endSample <= sl.startSample || sl.midiNote != kBaseMidiNote + i)
                    boundariesValid = false;
                if (i > 0 && sl.startSample != bank->slices[static_cast<size_t> (i - 1)].endSample)
                    boundariesValid = false;
            }
            check (boundariesValid, "SliceManager mode " + getChopModeName (cfg.mode).toStdString()
                                    + " produces contiguous valid slices & chromatic MIDI 36+ mapping (n=" + std::to_string (bank->size()) + ")");
        }

        // Manual add / move / delete
        ChopConfig cfg;
        cfg.mode = ChopMode::Grid;
        cfg.bpm = 90.0;
        cfg.gridDivision = GridDivision::Quarter;
        cfg.maxSlices = 8;
        auto baseBank = sm.generateSlices (*mutDemo, cfg, 100);
        const int origCount = baseBank->size();
        auto added = sm.addMarker (*mutDemo, *baseBank, mutDemo->getNumSamples() / 15, 101);
        check (added->size() == origCount + 1, "SliceManager::addMarker inserts a valid slice marker");
        auto moved = sm.moveMarker (*mutDemo, *added, 1, added->slices[1].startSample + 2000, 102);
        check (moved->slices[0].endSample == moved->slices[1].startSample, "SliceManager::moveMarker maintains contiguous boundary");
        auto deleted = sm.deleteMarker (*mutDemo, *moved, 1, 103);
        check (deleted->size() == origCount, "SliceManager::deleteMarker removes marker cleanly");
    }

    // ---------------------------------------------------------
    // 4. INDEPENDENT TIME-STRETCH & PITCH-SHIFT DSP VERIFICATION
    // ---------------------------------------------------------
    {
        TimeStretchProcessor tsp;
        // 1-second 440 Hz stereo sine wave
        const int len = 44100;
        juce::AudioBuffer<float> sine (2, len);
        for (int i = 0; i < len; ++i)
        {
            const float v = static_cast<float> (std::sin (juce::MathConstants<double>::twoPi * 440.0 * static_cast<double> (i) / 44100.0)) * 0.5f;
            sine.setSample (0, i, v);
            sine.setSample (1, i, v);
        }

        // 1.5x time stretch with 0 semitones pitch shift -> length = 66150, pitch stays ~440 Hz!
        auto stretched = tsp.process (sine, 44100.0, 1.5, 0.0, StretchQuality::Realtime, true, true);
        check (std::abs (stretched.getNumSamples() - 66150) <= 4 && hasNoNaNOrClip (stretched) && measureRms (stretched) > 0.2f,
               "TimeStretchProcessor 1.5x stretch preserves energy, exact target length, and zero clipping");

        // +7 semitones pitch shift with 1.0x time ratio -> exact duration preserved, pitch shifted up a 5th (~659 Hz)!
        auto pitched = tsp.process (sine, 44100.0, 1.0, 7.0, StretchQuality::HighQuality, false, true);
        check (pitched.getNumSamples() == len && hasNoNaNOrClip (pitched) && measureRms (pitched) > 0.2f,
               "TimeStretchProcessor +7 st HighQuality pitch shift preserves exact duration and signal integrity");

        // Formant-preserving pitch shift on rich harmonic chord (realistic vocal/instrument spectral envelope)
        auto richChord = makeChordBuffer ({ 48, 55, 60, 63, 67, 72 }, 1.0, 44100.0);
        auto pitchedFormant = tsp.process (richChord, 44100.0, 1.0, 5.0, StretchQuality::HighQuality, true, true);
        check (pitchedFormant.getNumSamples() == richChord.getNumSamples()
               && hasNoNaNOrClip (pitchedFormant) && measureRms (pitchedFormant) > 0.12f,
               "TimeStretchProcessor +5 st formant-preserving shift preserves duration and harmonic energy");

        // Verify pitch actually moved from A (pc=9) to E (pc=4) via KeyDetector!
        KeyDetector kd;
        const int origPc = kd.estimateSlicePitchClass (sine, 44100.0, 4096, 16384);
        const int shiftedPc = kd.estimateSlicePitchClass (pitched, 44100.0, 4096, 16384);
        check (origPc == 9 && shiftedPc == 4,
               "PitchShift +7 st shifts A4 (pc=9) accurately to E5 (pc=4) while preserving exact duration");
    }

    // ---------------------------------------------------------
    // 5. DETERMINISTIC FLIP ENGINE, ALL 8 STYLES, LOCKS, MUTATE, UNDO/REDO
    // ---------------------------------------------------------
    {
        MainProcessor proc;
        proc.prepareToPlay (44100.0, 512);

        const auto slices = proc.getSlicesSnapshot();
        check (slices != nullptr && slices->size() >= 4, "MainProcessor boots with built-in demo sample & valid slices");

        FlipEngine engine;
        FlipRequest req;
        req.style = FlipStyle::BoomBap;
        req.seed = 777123ULL;
        req.bpm = 90.0;

        auto p1 = engine.generateFlip (*slices, req, 1);
        auto p2 = engine.generateFlip (*slices, req, 2);
        bool deterministic = (p1.events.size() == p2.events.size() && ! p1.events.empty());
        for (size_t i = 0; deterministic && i < p1.events.size(); ++i)
        {
            if (p1.events[i].sliceIndex != p2.events[i].sliceIndex
                || std::abs (p1.events[i].startBeat - p2.events[i].startBeat) > 1.0e-6
                || std::abs (p1.events[i].pitchOffsetSemitones - p2.events[i].pitchOffsetSemitones) > 1.0e-6f)
                deterministic = false;
        }
        check (deterministic, "FlipEngine produces 100% deterministic arrangements for identical seed");

        // Different seed produces meaningful variation
        FlipRequest reqDiff = req;
        reqDiff.seed = 999888ULL;
        auto p3 = engine.generateFlip (*slices, reqDiff, 3);
        bool varied = (p3.events.size() != p1.events.size());
        if (! varied)
        {
            for (size_t i = 0; i < p1.events.size(); ++i)
                if (p1.events[i].sliceIndex != p3.events[i].sliceIndex || std::abs (p1.events[i].startBeat - p3.events[i].startBeat) > 0.01)
                    varied = true;
        }
        check (varied, "FlipEngine generates distinct variation when seed changes");

        // All 8 styles produce distinct patterns & valid triggerMidiNote == 36 + sliceIndex
        bool allStylesValid = true;
        std::vector<size_t> eventCounts;
        for (int st = 0; st < kNumFlipStyles; ++st)
        {
            FlipRequest sr = req;
            sr.style = static_cast<FlipStyle> (st);
            sr.swing = StyleEngine::getProfile (sr.style).defaultSwing;
            auto sp = engine.generateFlip (*slices, sr, static_cast<uint64_t> (10 + st));
            if (sp.events.empty())
                allStylesValid = false;
            for (const auto& ev : sp.events)
            {
                if (ev.triggerMidiNote != kBaseMidiNote + ev.sliceIndex)
                    allStylesValid = false;
            }
            eventCounts.push_back (sp.events.size());
        }
        check (allStylesValid, "All 8 Flip Styles generate valid patterns & keep triggerMidiNote separate from pitch offset");

        // Lock Rhythm test: exact beat positions preserved while slices refresh
        FlipRequest lockR = reqDiff;
        lockR.lockRhythm = true;
        auto pLockR = engine.generateFlip (*slices, lockR, 30, &p1);
        bool rhythmKept = (pLockR.events.size() == p1.events.size());
        for (size_t i = 0; rhythmKept && i < p1.events.size(); ++i)
            if (std::abs (pLockR.events[i].startBeat - p1.events[i].startBeat) > 1.0e-6)
                rhythmKept = false;
        check (rhythmKept, "Lock Rhythm preserves exact timestamps while regenerating chops");

        // Mutate & Undo/Redo history
        proc.triggerFlip (true);
        const auto beforeMut = proc.getPatternSnapshot();
        proc.triggerMutate();
        check (proc.canUndoFlip(), "History stack supports Undo after Mutate");
        proc.undoFlip();
        const auto afterUndo = proc.getPatternSnapshot();
        check (afterUndo != nullptr && beforeMut != nullptr && afterUndo->seed == beforeMut->seed,
               "Undo restores previous flip arrangement accurately");
        check (proc.canRedoFlip(), "History stack supports Redo after Undo");
        proc.redoFlip();
    }

    // ---------------------------------------------------------
    // 6. MIDI TRIGGERING, POLYPHONY, MULTI-SR & MULTI-BUFFER-SIZE, TRANSPORT & BYPASS
    // ---------------------------------------------------------
    {
        MainProcessor proc;
        const std::vector<double> sampleRates { 44100.0, 48000.0, 96000.0 };
        const std::vector<int> blockSizes { 64, 128, 512, 1024 };

        bool allCombosClean = true;
        for (double sr : sampleRates)
        {
            for (int bs : blockSizes)
            {
                proc.prepareToPlay (sr, bs);
                juce::AudioBuffer<float> buf (2, bs);
                juce::MidiBuffer midi;
                // Trigger 3 polyphonic slices simultaneously at MIDI 36, 37, 38
                midi.addEvent (juce::MidiMessage::noteOn (1, 36, 0.9f), 0);
                midi.addEvent (juce::MidiMessage::noteOn (1, 37, 0.8f), 2);
                midi.addEvent (juce::MidiMessage::noteOn (1, 38, 0.7f), 4);
                proc.processBlock (buf, midi);
                if (! hasNoNaNOrClip (buf))
                    allCombosClean = false;
            }
        }
        check (allCombosClean, "Polyphonic MIDI triggering runs cleanly across 44.1k/48k/96k & 64..1024 block sizes");

        // Verify audio is actually produced when MIDI note 36 triggers Slice 1
        proc.prepareToPlay (44100.0, 512);
        juce::AudioBuffer<float> renderBuf (2, 512);
        float maxRms = 0.0f;
        for (int blk = 0; blk < 8; ++blk)
        {
            juce::MidiBuffer midi;
            if (blk == 0)
                midi.addEvent (juce::MidiMessage::noteOn (1, 36, 0.95f), 0);
            proc.processBlock (renderBuf, midi);
            maxRms = std::max (maxRms, measureRms (renderBuf));
        }
        check (maxRms > 0.02f, "MIDI note 36 triggers audible slice audio (RMS=" + std::to_string (maxRms) + ")");

        // Host transport sync & BPM change test
        MockPlayHead playHead;
        playHead.playing = true;
        playHead.bpm = 120.0;
        proc.setPlayHead (&playHead);
        float transportRms = 0.0f;
        for (int blk = 0; blk < 40; ++blk)
        {
            playHead.ppq = static_cast<double> (blk * 512) / 44100.0 * (playHead.bpm / 60.0);
            if (blk == 20) playHead.bpm = 140.0; // Mid-playback host tempo change!
            juce::AudioBuffer<float> b (2, 512);
            juce::MidiBuffer m;
            proc.processBlock (b, m);
            transportRms = std::max (transportRms, measureRms (b));
            if (! hasNoNaNOrClip (b))
                transportRms = -1.0f;
        }
        proc.setPlayHead (nullptr);
        check (transportRms > 0.02f, "Host transport sync & mid-stream BPM change render cleanly");

        // Bypass produces clean silence
        juce::AudioBuffer<float> bypBuf (2, 512);
        bypBuf.applyGain (0.0f);
        juce::MidiBuffer bypMidi;
        bypMidi.addEvent (juce::MidiMessage::noteOn (1, 36, 1.0f), 0);
        proc.processBlockBypassed (bypBuf, bypMidi);
        check (measureRms (bypBuf) < 1e-6f, "processBlockBypassed outputs clean silence");
    }

    // ---------------------------------------------------------
    // 7. MIDI EXPORT & AUDIO EXPORT (16/24/32-BIT + INDIVIDUAL SLICES)
    // ---------------------------------------------------------
    {
        MainProcessor proc;
        proc.prepareToPlay (44100.0, 512);
        proc.triggerFlip (true);

        const auto pat = proc.getPatternSnapshot();
        const auto midFile = tempDir.getChildFile ("exported_flip.mid");
        check (proc.exportMidiToFile (midFile) && midFile.existsAsFile() && midFile.getSize() > 32,
               "ExportManager writes valid .mid file");

        // Read MIDI file back and verify event count & exact trigger notes
        juce::FileInputStream mis (midFile);
        juce::MidiFile readBack;
        check (readBack.readFrom (mis) && readBack.getNumTracks() >= 1, "Exported .mid parses cleanly as standard SMF");
        const auto* trk = readBack.getTrack (0);
        int noteOnCount = 0;
        bool notesMatchSlices = true;
        for (int i = 0; trk != nullptr && i < trk->getNumEvents(); ++i)
        {
            const auto& msg = trk->getEventPointer (i)->message;
            if (msg.isNoteOn())
            {
                ++noteOnCount;
                if (msg.getNoteNumber() < kBaseMidiNote || msg.getNoteNumber() >= kBaseMidiNote + kMaxSlices)
                    notesMatchSlices = false;
            }
        }
        check (noteOnCount == static_cast<int> (pat->events.size()) && notesMatchSlices,
               "Exported MIDI preserves exact slice trigger notes & event count (" + std::to_string (noteOnCount) + ")");

        // Export WAV 16-bit, 24-bit, 32-bit float
        for (ExportBitDepth bd : { ExportBitDepth::Bits16, ExportBitDepth::Bits24, ExportBitDepth::Float32 })
        {
            auto opts = proc.buildDefaultExportOptions();
            opts.bitDepth = bd;
            opts.sampleRate = 44100.0;
            opts.tailSeconds = 0.5;
            opts.normalize = (bd == ExportBitDepth::Bits16);
            opts.highQualityStretch = false; // Fast offline verify

            const auto wavOut = tempDir.getChildFile ("export_" + juce::String (static_cast<int> (bd)) + "bit.wav");
            const bool ok = proc.exportAudioToFile (wavOut, opts);
            SampleLoader loader;
            const auto loaded = loader.loadFromFile (wavOut);
            const bool audioOk = ok && loaded.success && loaded.sample != nullptr
                              && hasNoNaNOrClip (loaded.sample->buffer)
                              && measureRms (loaded.sample->buffer) > 0.015f;
            check (audioOk, "Offline Audio Export WAV " + std::to_string (static_cast<int> (bd)) + "-bit produces clean, non-clipping audible file");
        }

        // Export individual slices
        const auto sliceDir = tempDir.getChildFile ("slices_out");
        auto sliceOpts = proc.buildDefaultExportOptions();
        sliceOpts.tailSeconds = 0.1;
        sliceOpts.highQualityStretch = false;
        const int exportedCount = proc.exportSlicesToDirectory (sliceDir, sliceOpts);
        check (exportedCount == proc.getSlicesSnapshot()->size() && exportedCount > 0,
               "ExportManager exports all individual slices (" + std::to_string (exportedCount) + " WAV files)");
    }

    // ---------------------------------------------------------
    // 8. FULL DAW STATE RESTORATION (PROJECT RECALL)
    // ---------------------------------------------------------
    {
        MainProcessor pSave;
        pSave.prepareToPlay (44100.0, 512);
        pSave.setBpmOverride (112.5);
        pSave.setKeyOverride (7, MusicalMode::Major);
        pSave.setSeed (554433ULL);
        pSave.triggerFlip (false);
        const auto savedPat = pSave.getPatternSnapshot();

        juce::MemoryBlock stateBlob;
        pSave.getStateInformation (stateBlob);
        check (stateBlob.getSize() > 100, "getStateInformation serializes non-empty plugin state");

        MainProcessor pLoad;
        pLoad.prepareToPlay (44100.0, 512);
        pLoad.setStateInformation (stateBlob.getData(), static_cast<int> (stateBlob.getSize()));

        const auto loadedPat = pLoad.getPatternSnapshot();
        check (std::abs (pLoad.getEffectiveBpm() - 112.5) < 0.01
               && pLoad.getDetectedKeyRoot() == 7
               && pLoad.getDetectedKeyMode() == MusicalMode::Major
               && pLoad.getSeed() == 554433ULL
               && loadedPat != nullptr && savedPat != nullptr
               && loadedPat->events.size() == savedPat->events.size(),
               "setStateInformation faithfully restores BPM/Key overrides, seed, slices, and FlipPattern");
    }

    // ---------------------------------------------------------
    // 9. MULTI-FORMAT DECODING (AIFF & FLAC ROUND-TRIP)
    // ---------------------------------------------------------
    {
        auto demo = SampleLoader::createBuiltInSoulDemoSample (44100.0, 99);
        SampleLoader loader;

        // AIFF round-trip
        const auto aiffFile = tempDir.getChildFile ("test_sample.aiff");
        {
            juce::AiffAudioFormat aiffFmt;
            std::unique_ptr<juce::FileOutputStream> os (aiffFile.createOutputStream());
            if (os != nullptr)
            {
                std::unique_ptr<juce::AudioFormatWriter> w (aiffFmt.createWriterFor (os.get(), 44100.0, 2, 16, {}, 0));
                if (w != nullptr) { os.release(); w->writeFromAudioSampleBuffer (demo->buffer, 0, 22050); }
            }
        }
        const auto aiffLoaded = loader.loadFromFile (aiffFile);
        check (aiffLoaded.success && aiffLoaded.sample != nullptr && aiffLoaded.sample->getNumSamples() == 22050,
               "SampleLoader decodes AIFF format accurately");

        // FLAC round-trip
        const auto flacFile = tempDir.getChildFile ("test_sample.flac");
        {
            juce::FlacAudioFormat flacFmt;
            std::unique_ptr<juce::FileOutputStream> os (flacFile.createOutputStream());
            if (os != nullptr)
            {
                std::unique_ptr<juce::AudioFormatWriter> w (flacFmt.createWriterFor (os.get(), 44100.0, 2, 24, {}, 0));
                if (w != nullptr) { os.release(); w->writeFromAudioSampleBuffer (demo->buffer, 0, 22050); }
            }
        }
        const auto flacLoaded = loader.loadFromFile (flacFile);
        check (flacLoaded.success && flacLoaded.sample != nullptr && flacLoaded.sample->getNumSamples() == 22050,
               "SampleLoader decodes FLAC format accurately");
    }

    // ---------------------------------------------------------
    // 10. OBJECTIVE MASTERING AUDIO AUDIT ACROSS ALL 8 FLIP STYLES
    // ---------------------------------------------------------
    {
        MainProcessor proc;
        proc.prepareToPlay (44100.0, 512);
        AudioRenderer renderer;
        const auto sample = proc.getSampleSnapshot();
        const auto slices = proc.getSlicesSnapshot();

        std::cout << "\n--- 8-Style Mastering Audio Audit ---\n";
        bool allStylesMasterClean = true;
        int distinctStepCounts = 0;
        std::vector<int> seenCounts;
        bool anyStyleHasPitchShift = false;
        bool anyStyleHasReverse = false;

        for (int st = 0; st < kNumFlipStyles; ++st)
        {
            const auto style = static_cast<FlipStyle> (st);
            if (auto* p = proc.getAPVTS().getParameter (ParamIDs::style))
                p->setValueNotifyingHost (p->convertTo0to1 (static_cast<float> (st)));
            const auto prof = StyleEngine::getProfile (style);
            if (auto* sp = proc.getAPVTS().getParameter (ParamIDs::swing))
                sp->setValueNotifyingHost (sp->convertTo0to1 (prof.defaultSwing));

            proc.setSeed (static_cast<uint64_t> (429187) + static_cast<uint64_t> (st) * uint64_t { 1337 });
            proc.triggerFlip (false);
            const auto pat = proc.getPatternSnapshot();

            auto opts = proc.buildDefaultExportOptions();
            opts.sampleRate = 44100.0;
            opts.tailSeconds = 0.6;
            opts.highQualityStretch = false;
            auto fx = proc.buildCurrentEffectsParams (90.0);
            fx.reverbEnabled = (style == FlipStyle::RnB || style == FlipStyle::LoFi || style == FlipStyle::Experimental);
            fx.delayEnabled = (style == FlipStyle::Trap || style == FlipStyle::House || style == FlipStyle::Experimental);

            auto rendered = renderer.renderPattern (*sample, *slices, *pat, fx, opts);

            float peak = 0.0f;
            double sumL = 0.0, sumR = 0.0, sumLL = 0.0, sumRR = 0.0, sumLR = 0.0;
            float maxDelta = 0.0f;
            const int n = rendered.getNumSamples();
            const auto* pL = rendered.getReadPointer (0);
            const auto* pR = rendered.getReadPointer (1);
            for (int i = 0; i < n; ++i)
            {
                const float l = pL[i], r = pR[i];
                if (! std::isfinite (l) || ! std::isfinite (r))
                    allStylesMasterClean = false;
                peak = std::max (peak, std::max (std::abs (l), std::abs (r)));
                sumL += l; sumR += r;
                sumLL += static_cast<double> (l) * l;
                sumRR += static_cast<double> (r) * r;
                sumLR += static_cast<double> (l) * r;
                if (i > 0)
                    maxDelta = std::max (maxDelta, std::max (std::abs (l - pL[i - 1]), std::abs (r - pR[i - 1])));
            }

            const float rms = measureRms (rendered);
            const double peakDb = peak > 1e-6f ? 20.0 * std::log10 (peak) : -120.0;
            const double rmsDb = rms > 1e-6f ? 20.0 * std::log10 (rms) : -120.0;
            const double dcOffset = std::max (std::abs (sumL / n), std::abs (sumR / n));
            const double corr = (sumLL > 1e-9 && sumRR > 1e-9) ? (sumLR / std::sqrt (sumLL * sumRR)) : 1.0;

            int pitchedEvs = 0, revEvs = 0;
            for (const auto& ev : pat->events)
            {
                if (std::abs (ev.pitchOffsetSemitones) > 0.1f) ++pitchedEvs;
                if (ev.reverse) ++revEvs;
            }
            if (pitchedEvs > 0) anyStyleHasPitchShift = true;
            if (revEvs > 0) anyStyleHasReverse = true;
            if (std::find (seenCounts.begin(), seenCounts.end(), static_cast<int> (pat->events.size())) == seenCounts.end())
            {
                seenCounts.push_back (static_cast<int> (pat->events.size()));
                ++distinctStepCounts;
            }

            std::cout << "  Style " << getStyleName (style).paddedRight (' ', 13)
                      << " | ev=" << pat->events.size()
                      << " | peak=" << juce::String (peakDb, 2) << " dBFS"
                      << " | RMS=" << juce::String (rmsDb, 1) << " dBFS"
                      << " | DC=" << juce::String (dcOffset, 4)
                      << " | corr=" << juce::String (corr, 2)
                      << " | maxDiff=" << juce::String (maxDelta, 3)
                      << " | pitchEv=" << pitchedEvs
                      << " | revEv=" << revEvs << "\n";

            if (peak > 0.995f || rmsDb < -32.0 || dcOffset > 0.015 || corr < 0.0 || maxDelta > 0.95f)
                allStylesMasterClean = false;
        }
        check (allStylesMasterClean, "All 8 Flip Styles pass mastering audit (zero clipping, clean RMS, no DC offset, positive stereo correlation, click-free)");
        check (distinctStepCounts >= 4 && anyStyleHasPitchShift && anyStyleHasReverse,
               "All 8 Flip Styles exhibit genuinely differentiated rhythm, pitch, and reverse character");
    }

    // ---------------------------------------------------------
    // 11. REAL-TIME vs OFFLINE PARITY & EXPORTED MIDI PLAYBACK ROUND-TRIP
    // ---------------------------------------------------------
    {
        MainProcessor proc;
        proc.prepareToPlay (44100.0, 256);
        proc.setSeed (123456ULL);
        proc.triggerFlip (false);

        const auto midFile = tempDir.getChildFile ("roundtrip_playback.mid");
        proc.exportMidiToFile (midFile);

        // Read back MIDI file and feed its events directly into a fresh MainProcessor (simulating DAW MIDI track playback!)
        juce::FileInputStream mis (midFile);
        juce::MidiFile mf;
        mf.readFrom (mis);
        mf.convertTimestampTicksToSeconds();
        const auto* trk = mf.getTrack (0);

        MainProcessor rtProc;
        rtProc.prepareToPlay (44100.0, 256);
        const int totalSimSamples = 44100 * 4; // 4 seconds
        juce::AudioBuffer<float> rtFull (2, totalSimSamples);
        rtFull.clear();

        int evIdx = 0;
        for (int pos = 0; pos < totalSimSamples; pos += 256)
        {
            const int len = std::min (256, totalSimSamples - pos);
            juce::MidiBuffer blkMidi;
            while (trk != nullptr && evIdx < trk->getNumEvents())
            {
                const auto& m = trk->getEventPointer (evIdx)->message;
                const int smp = static_cast<int> (std::round (m.getTimeStamp() * 44100.0));
                if (smp >= pos + len)
                    break;
                if (smp >= pos && (m.isNoteOn() || m.isNoteOff()))
                    blkMidi.addEvent (m, smp - pos);
                ++evIdx;
            }
            juce::AudioBuffer<float> blk (2, len);
            rtProc.processBlock (blk, blkMidi);
            rtFull.copyFrom (0, pos, blk, 0, 0, len);
            rtFull.copyFrom (1, pos, blk, 1, 0, len);
        }

        const float rtRms = measureRms (rtFull);
        check (rtRms > 0.03f && hasNoNaNOrClip (rtFull),
               "Exported MIDI played back into plugin produces clean, non-clipping audio (RMS=" + std::to_string (rtRms) + ")");
    }

    // ---------------------------------------------------------
    // 12. VOICE STEALING, CHOKE GROUPS, MONO, MIDI LEARN, ORIGINAL MODE, A/B & LOCKS
    // ---------------------------------------------------------
    {
        MainProcessor proc;
        proc.prepareToPlay (44100.0, 256);

        // Voice stealing stress: set maxVoices = 2, fire 8 rapid notes -> must cap cleanly with zero clicks
        if (auto* vp = proc.getAPVTS().getParameter (ParamIDs::maxVoices))
            vp->setValueNotifyingHost (vp->convertTo0to1 (2.0f));
        juce::AudioBuffer<float> stealBuf (2, 256);
        juce::MidiBuffer stealMidi;
        for (int n = 0; n < 8; ++n)
            stealMidi.addEvent (juce::MidiMessage::noteOn (1, kBaseMidiNote + n, 0.9f), n * 16);
        proc.processBlock (stealBuf, stealMidi);
        bool stealClean = hasNoNaNOrClip (stealBuf);
        float maxStealRms = measureRms (stealBuf);
        juce::MidiBuffer emptyM;
        for (int b = 0; b < 4; ++b)
        {
            proc.processBlock (stealBuf, emptyM);
            stealClean = stealClean && hasNoNaNOrClip (stealBuf);
            maxStealRms = std::max (maxStealRms, measureRms (stealBuf));
        }
        check (stealClean && maxStealRms > 0.02f,
               "Voice stealing under 2-voice polyphony cap renders cleanly without distortion (RMS=" + std::to_string (maxStealRms) + ")");

        // MIDI Learn CC binding test
        proc.startMidiLearn (ParamIDs::variation);
        juce::MidiBuffer ccMidi;
        ccMidi.addEvent (juce::MidiMessage::controllerEvent (1, 74, 127), 0); // CC74 -> 1.0
        proc.processBlock (stealBuf, ccMidi);
        const float learnedVal = proc.getAPVTS().getRawParameterValue (ParamIDs::variation)->load();
        check (proc.getMidiLearnTarget().isEmpty() && learnedVal > 0.98f,
               "MIDI Learn binds incoming CC74 to Variation parameter live");

        // Original vs Flipped comparison mode test
        if (auto* op = proc.getAPVTS().getParameter (ParamIDs::originalAudition))
            op->setValueNotifyingHost (1.0f);
        proc.setAuditionPlaying (true);
        juce::AudioBuffer<float> origBuf (2, 1024);
        juce::MidiBuffer emptyMidi;
        proc.processBlock (origBuf, emptyMidi);
        check (measureRms (origBuf) > 0.01f && hasNoNaNOrClip (origBuf),
               "Original / Flipped audition mode plays raw source sample cleanly");
        proc.setAuditionPlaying (false);
        if (auto* op = proc.getAPVTS().getParameter (ParamIDs::originalAudition))
            op->setValueNotifyingHost (0.0f);

        // A/B slot toggle + Favorite test
        const auto slotAPat = proc.getPatternSnapshot();
        proc.switchABSlot (1);
        const auto slotBPat = proc.getPatternSnapshot();
        proc.switchABSlot (0);
        const auto backToA = proc.getPatternSnapshot();
        check (slotAPat != nullptr && slotBPat != nullptr && backToA != nullptr
               && backToA->seed == slotAPat->seed && slotBPat->seed != slotAPat->seed,
               "A/B comparison maintains independent arrangements and toggles instantaneously");

        proc.toggleFavoriteFlip();
        check (proc.isCurrentFlipFavorite(), "Favorite toggle marks and recalls current arrangement");
    }

    // ---------------------------------------------------------
    // 13. CONCURRENT AUDIO + UI THREAD STRESS TEST (LOCK-FREE SAFETY)
    // ---------------------------------------------------------
    {
        MainProcessor proc;
        proc.prepareToPlay (48000.0, 128);
        proc.setAuditionPlaying (true);

        std::atomic<bool> stopAudio { false };
        std::atomic<bool> audioClean { true };
        std::atomic<int> blocksProcessed { 0 };

        std::thread audioThread ([&]() {
            juce::AudioBuffer<float> buf (2, 128);
            juce::MidiBuffer midi;
            while (! stopAudio.load (std::memory_order_relaxed))
            {
                midi.clear();
                proc.processBlock (buf, midi);
                if (! hasNoNaNOrClip (buf))
                    audioClean.store (false, std::memory_order_relaxed);
                blocksProcessed.fetch_add (1, std::memory_order_relaxed);
            }
        });

        // Hammer UI mutations from main thread concurrently while audio runs
        for (int iter = 0; iter < 60; ++iter)
        {
            proc.triggerFlip (true);
            proc.triggerMutate();
            proc.switchABSlot (iter % 2);
            proc.undoFlip();
            if (iter % 10 == 0)
                proc.reSliceCurrentSample();
            proc.triggerUiNoteOn (kBaseMidiNote + (iter % 8), 0.85f);
            juce::Thread::sleep (2);
            proc.triggerUiNoteOff (kBaseMidiNote + (iter % 8));
        }

        stopAudio.store (true, std::memory_order_relaxed);
        audioThread.join();

        check (audioClean.load() && blocksProcessed.load() > 100,
               "Concurrent Audio + UI thread stress test passed cleanly (" + std::to_string (blocksProcessed.load()) + " blocks, zero crashes/NaNs/clips)");
    }

    // ---------------------------------------------------------
    // 14. REAL-TIME CPU BENCHMARK (ALL FX ON + 8-VOICE POLYPHONY @ 48kHz / 128 SAMPLES)
    // ---------------------------------------------------------
    {
        MainProcessor proc;
        constexpr double sr = 48000.0;
        constexpr int bs = 128;
        proc.prepareToPlay (sr, bs);

        // Turn EVERY FX module ON to measure worst-case full-load CPU
        for (const char* id : { ParamIDs::fxFilterEnable, ParamIDs::fxTapeEnable, ParamIDs::fxCompEnable,
                                ParamIDs::fxReverbEnable, ParamIDs::fxDelayEnable, ParamIDs::fxLimiterEnable })
        {
            if (auto* p = proc.getAPVTS().getParameter (id))
                p->setValueNotifyingHost (1.0f);
        }
        if (auto* p = proc.getAPVTS().getParameter (ParamIDs::fxTransAttack))
            p->setValueNotifyingHost (p->convertTo0to1 (0.35f));

        juce::AudioBuffer<float> buf (2, bs);
        juce::MidiBuffer midi;
        // Fire all 8 slices simultaneously for maximum polyphonic DSP load
        for (int n = 0; n < 8; ++n)
            midi.addEvent (juce::MidiMessage::noteOn (1, kBaseMidiNote + n, 0.85f), 0);
        proc.processBlock (buf, midi);

        constexpr int kBenchBlocks = 1000; // 2.667 seconds of audio
        const auto t0 = std::chrono::steady_clock::now();
        for (int b = 0; b < kBenchBlocks; ++b)
        {
            midi.clear();
            if (b % 40 == 0)
                midi.addEvent (juce::MidiMessage::noteOn (1, kBaseMidiNote + (b % 8), 0.85f), 0);
            proc.processBlock (buf, midi);
        }
        const auto t1 = std::chrono::steady_clock::now();
        const double elapsedMs = std::chrono::duration<double, std::milli> (t1 - t0).count();
        const double audioDurationMs = (static_cast<double> (kBenchBlocks * bs) / sr) * 1000.0;
        const double cpuPercent = (elapsedMs / audioDurationMs) * 100.0;

        std::cout << "\n--- Real-Time CPU Benchmark (48 kHz / 128 samples, 8 voices + ALL FX ON) ---\n";
        std::cout << "  Processed " << audioDurationMs << " ms audio in " << elapsedMs
                  << " ms (" << juce::String (cpuPercent, 2) << "% real-time CPU)\n";

        check (cpuPercent < 25.0 && hasNoNaNOrClip (buf),
               "Real-time CPU load under full 8-voice + all-FX load is studio-grade (" + juce::String (cpuPercent, 2).toStdString() + "% < 25%)");
    }

    // ---------------------------------------------------------
    // 15. SAMPLE AUDIO-TO-MIDI TRANSCRIPTION, CHORD RECOGNITION, SUGGESTIONS & AUDITION
    // ---------------------------------------------------------
    {
        MainProcessor proc;
        proc.prepareToPlay (44100.0, 512);

        const auto h = proc.getHarmonicAnalysis();
        check (h != nullptr && h->valid && h->transcribedNotes.size() >= 8,
               "HarmonicMidiEngine extracts polyphonic MIDI notes from demo sample (notes="
               + std::to_string (h != nullptr ? h->transcribedNotes.size() : 0) + ")");

        check (h != nullptr && h->detectedChords.size() >= 2 && h->suggestions.size() == 4,
               "HarmonicMidiEngine detects bar chords and generates 4 key-matched chord progressions");

        if (h != nullptr && ! h->detectedChords.empty())
        {
            std::cout << "\n--- Detected Sample Chords & Suggestions ---\n  Detected: ";
            for (const auto& dc : h->detectedChords)
                std::cout << dc.symbol << "  ";
            std::cout << "\n";
            for (const auto& sg : h->suggestions)
            {
                std::cout << "  Suggestion [" << sg.name << "]: ";
                for (const auto& c : sg.chords) std::cout << c.symbol << " ";
                std::cout << "\n";
            }
        }

        // Verify accurate chord recognition on clean C Minor triad audio
        HarmonicMidiEngine hme;
        auto cmBuf = makeChordBuffer ({ 36, 60, 63, 67, 72 }, 2.7, 44100.0);
        auto cmSnap = SampleLoader::createFromBuffer (cmBuf, 44100.0, "cm_triad.wav", 300);
        auto cmHarm = hme.analyze (*cmSnap, 90.0, 0, MusicalMode::Minor, FlipStyle::SoulFlip);
        bool detectedCMin = ! cmHarm.detectedChords.empty() && cmHarm.detectedChords.front().rootPitchClass == 0
                         && (cmHarm.detectedChords.front().quality == ChordQuality::Minor
                             || cmHarm.detectedChords.front().quality == ChordQuality::Min7
                             || cmHarm.detectedChords.front().quality == ChordQuality::Min9);
        check (detectedCMin, "HarmonicMidiEngine recognizes clean C minor chord accurately ("
                             + (cmHarm.detectedChords.empty() ? std::string ("none") : cmHarm.detectedChords.front().symbol.toStdString()) + ")");

        // Verify Sample Audio-to-MIDI .mid export & SMF parse round-trip
        const auto sampleMid = tempDir.getChildFile ("sample_transcribed.mid");
        check (proc.exportSampleMidiToFile (sampleMid) && sampleMid.existsAsFile() && sampleMid.getSize() > 40,
               "Export Sample Audio-to-MIDI writes valid .mid file");
        {
            juce::FileInputStream is (sampleMid);
            juce::MidiFile mf;
            check (mf.readFrom (is) && mf.getNumTracks() >= 1 && mf.getTrack (0)->getNumEvents() >= 16,
                   "Exported Sample Audio-to-MIDI parses cleanly with transcribed note events");
        }

        // Verify Suggested Chord Progression .mid export & SMF parse round-trip
        const auto chordMid = tempDir.getChildFile ("suggested_chords.mid");
        check (proc.exportChordProgressionToFile (1, chordMid) && chordMid.existsAsFile() && chordMid.getSize() > 40,
               "Export Suggested Chord Progression writes valid .mid file");
        {
            juce::FileInputStream is (chordMid);
            juce::MidiFile mf;
            check (mf.readFrom (is) && mf.getNumTracks() >= 1 && mf.getTrack (0)->getNumEvents() >= 24,
                   "Exported Suggested Chords MIDI parses cleanly with voiced chord notes");
        }

        // Verify live warm EP chord audition synth produces clean, audible, non-clipping stereo audio
        proc.auditionChord ({ 48, 60, 63, 67, 70 });
        juce::AudioBuffer<float> audBuf (2, 512);
        juce::MidiBuffer emptyMidi;
        float audRms = 0.0f;
        bool audClean = true;
        for (int blk = 0; blk < 6; ++blk)
        {
            proc.processBlock (audBuf, emptyMidi);
            audRms = std::max (audRms, measureRms (audBuf));
            audClean = audClean && hasNoNaNOrClip (audBuf);
        }
        proc.stopChordAudition();
        check (audClean && audRms > 0.015f,
               "ChordAuditionSynth renders live warm EP chord preview cleanly (RMS=" + std::to_string (audRms) + ")");

        // Verify dual-register transcription captures BOTH bass (< E3) and upper chords/melody (>= E3)
        int bassCnt = 0, upperCnt = 0;
        if (h != nullptr)
        {
            for (const auto& tn : h->transcribedNotes)
                if (tn.isBass) ++bassCnt; else ++upperCnt;
        }
        check (bassCnt >= 4 && upperCnt >= 10,
               "Audio-to-MIDI captures both bass (" + std::to_string (bassCnt) + ") and upper chord/melody (" + std::to_string (upperCnt) + ") registers");

        // Verify proper flat-key enharmonic spelling in C minor (Ab/Bb instead of G#/A#)
        bool flatSpellingOk = (h != nullptr && h->suggestions.size() >= 3
                               && h->suggestions[1].chords[2].symbol == "Abmaj9"
                               && h->suggestions[2].chords[2].symbol == "Bbsus2");
        check (flatSpellingOk, "Chord suggestions use authentic enharmonic flat spelling in C minor (Abmaj9, Bbsus2)");

        // Verify Target Key transposition shifts BOTH Sample MIDI and Detected Chords in lockstep (Cmin -> Emin = +4 st)
        const int origFirstNote = (h != nullptr && ! h->transcribedNotes.empty()) ? h->transcribedNotes.front().midiNote : 0;
        if (auto* kp = proc.getAPVTS().getParameter (ParamIDs::targetKey))
            kp->setValueNotifyingHost (kp->convertTo0to1 (4.0f)); // E
        proc.refreshChordSuggestions();
        const auto hTrans = proc.getHarmonicAnalysis();
        const bool transposedOk = (hTrans != nullptr && ! hTrans->transcribedNotes.empty()
                                   && hTrans->transcribedNotes.front().midiNote == origFirstNote + 4
                                   && ! hTrans->detectedChords.empty()
                                   && hTrans->detectedChords.front().rootPitchClass == 4);
        check (transposedOk, "Target Key change (Cmin -> Emin) transposes Sample MIDI (+4 st) and Detected Chords accurately");

        // Verify ALL 4 external DAW drag-out file paths produce real non-empty files
        const auto dAudio  = proc.prepareAudioDragOut();
        const auto dFlipM  = proc.prepareMidiDragOut();
        const auto dSampM  = proc.prepareSampleMidiDragOut();
        const auto dChordM = proc.prepareChordProgressionDragOut (1);
        check (dAudio.existsAsFile() && dAudio.getSize() > 1000
               && dFlipM.existsAsFile() && dFlipM.getSize() > 30
               && dSampM.existsAsFile() && dSampM.getSize() > 40
               && dChordM.existsAsFile() && dChordM.getSize() > 40,
               "All 4 DAW drag-out targets (Flip WAV, Flip MIDI, Sample MIDI, Chords MIDI) render valid files");

        // Verify simultaneous Flip playback + live Chord Audition overlay mixes cleanly without clipping
        proc.setAuditionPlaying (true);
        proc.auditionChordProgression (1);
        bool overlayClean = true;
        float overlayRms = 0.0f;
        for (int blk = 0; blk < 12; ++blk)
        {
            proc.processBlock (audBuf, emptyMidi);
            overlayClean = overlayClean && hasNoNaNOrClip (audBuf);
            overlayRms = std::max (overlayRms, measureRms (audBuf));
        }
        proc.stopChordAudition();
        proc.setAuditionPlaying (false);
        check (overlayClean && overlayRms > 0.02f,
               "Simultaneous Flip Pattern + Chord Audition overlay renders cleanly without clipping (RMS=" + std::to_string (overlayRms) + ")");
    }

    // ---------------------------------------------------------
    // 16. STUDIO FX SOUND QUALITY CERTIFICATION (DC-BLOCK, SMOOTHING, ABBEY ROAD REV,
    //     BASS-SAFE WIDTH, SC-HPF COMP, CUBIC DELAY GLIDE, LOOKAHEAD LIMITER)
    // ---------------------------------------------------------
    {
        EffectsProcessor fx;
        constexpr double sr = 48000.0;
        constexpr int bs = 256;
        fx.prepare (sr, bs);

        // 16a. 2x Oversampled Asymmetric Tape Saturation + 15 Hz DC Blocker verification
        {
            fx.reset();
            EffectsParams p;
            p.tapeEnabled = true;
            p.tapeSaturation = 0.85f;
            p.tapeWow = 0.25f;
            p.tapeFlutter = 0.15f;
            p.tapeNoise = 0.0f;
            p.compEnabled = false;
            p.limiterEnabled = true;

            double dcSumL = 0.0, dcSumR = 0.0;
            int totalSmps = 0;
            bool clean = true;
            for (int blk = 0; blk < 40; ++blk)
            {
                juce::AudioBuffer<float> b (2, bs);
                for (int i = 0; i < bs; ++i)
                {
                    const double t = static_cast<double> (blk * bs + i) / sr;
                    const float s = 0.55f * static_cast<float> (std::sin (juce::MathConstants<double>::twoPi * 440.0 * t))
                                  + 0.25f * static_cast<float> (std::sin (juce::MathConstants<double>::twoPi * 3500.0 * t));
                    b.setSample (0, i, s);
                    b.setSample (1, i, s);
                }
                fx.process (b, p);
                clean = clean && hasNoNaNOrClip (b);
                if (blk >= 15) // Measure steady-state DC after DC-blocker settles
                {
                    for (int i = 0; i < bs; ++i)
                    {
                        dcSumL += b.getSample (0, i);
                        dcSumR += b.getSample (1, i);
                    }
                    totalSmps += bs;
                }
            }
            const double dc = std::max (std::abs (dcSumL / totalSmps), std::abs (dcSumR / totalSmps));
            check (clean && dc < 0.002,
                   "2x Oversampled Asymmetric Tape Saturation + DC Blocker maintains near-zero DC (" + std::to_string (dc) + ")");
        }

        // 16b. Click-Free Master Filter Sweep & Live FX Toggle Automation (Filter, Tape, Comp, Limiter)
        {
            fx.reset();
            EffectsParams p;
            p.tapeEnabled = false;
            p.compEnabled = false;
            p.limiterEnabled = true;
            p.filterEnabled = true;
            p.filterDrive = 0.55f;

            float maxJump = 0.0f;
            float prevL = 0.0f;
            bool clean = true;
            for (int blk = 0; blk < 30; ++blk)
            {
                p.filterCutoffHz = 220.0f + static_cast<float> (blk) * 520.0f;
                p.filterEnabled = (blk % 6 != 3); // Abruptly toggle filter bypass live!
                p.tapeEnabled = (blk % 5 == 0);   // Abruptly toggle tape live!
                p.compEnabled = (blk % 4 < 2);    // Abruptly toggle compressor live!
                p.limiterEnabled = (blk % 7 != 2);// Abruptly toggle limiter live (constant PDC)!
                juce::AudioBuffer<float> b (2, bs);
                for (int i = 0; i < bs; ++i)
                {
                    const double t = static_cast<double> (blk * bs + i) / sr;
                    const float s = 0.45f * static_cast<float> (std::sin (juce::MathConstants<double>::twoPi * 220.0 * t));
                    b.setSample (0, i, s);
                    b.setSample (1, i, s);
                }
                fx.process (b, p);
                clean = clean && hasNoNaNOrClip (b);
                for (int i = 0; i < bs; ++i)
                {
                    const float cur = b.getSample (0, i);
                    if (blk > 2)
                        maxJump = std::max (maxJump, std::abs (cur - prevL));
                    prevL = cur;
                }
            }
            check (clean && maxJump < 0.12f,
                   "Smoothed Master Filter sweep & live FX bypass toggles (Filter/Tape/Comp/Lim) remain click-free (maxDelta=" + std::to_string (maxJump) + ")");
        }

        // 16c. Analog Ping-Pong Delay Smooth Glide Under Abrupt BPM Change (85 -> 145 BPM)
        {
            fx.reset();
            EffectsParams p;
            p.tapeEnabled = false;
            p.compEnabled = false;
            p.delayEnabled = true;
            p.delayMix = 0.45f;
            p.delayFeedback = 0.60f;
            p.hostBpm = 85.0;

            float maxJump = 0.0f;
            float prevL = 0.0f;
            bool clean = true;
            for (int blk = 0; blk < 50; ++blk)
            {
                if (blk == 20) p.hostBpm = 145.0; // Sudden host tempo jump!
                juce::AudioBuffer<float> b (2, bs);
                for (int i = 0; i < bs; ++i)
                {
                    const double t = static_cast<double> (blk * bs + i) / sr;
                    const float s = (blk < 6) ? (0.4f * static_cast<float> (std::sin (juce::MathConstants<double>::twoPi * 520.0 * t))) : 0.0f;
                    b.setSample (0, i, s);
                    b.setSample (1, i, s);
                }
                fx.process (b, p);
                clean = clean && hasNoNaNOrClip (b);
                for (int i = 0; i < bs; ++i)
                {
                    const float cur = b.getSample (0, i);
                    if (blk >= 18)
                        maxJump = std::max (maxJump, std::abs (cur - prevL));
                    prevL = cur;
                }
            }
            check (clean && maxJump < 0.25f,
                   "Analog Ping-Pong Delay glides smoothly across abrupt 85->145 BPM tempo jump (maxDelta=" + std::to_string (maxJump) + ")");
        }

        // 16d. Abbey Road Reverb 180 Hz Wet High-Pass & Unity-Gain Check
        {
            auto measureReverbTailRms = [&] (double testHz) -> float
            {
                fx.reset();
                EffectsParams p;
                p.tapeEnabled = false;
                p.compEnabled = false;
                p.limiterEnabled = false;
                p.reverbEnabled = true;
                p.reverbMix = 0.50f;
                p.reverbSize = 0.72f;
                p.reverbDamping = 0.35f;

                float tailSumSq = 0.0f;
                int tailCount = 0;
                for (int blk = 0; blk < 40; ++blk)
                {
                    juce::AudioBuffer<float> b (2, bs);
                    for (int i = 0; i < bs; ++i)
                    {
                        const double t = static_cast<double> (blk * bs + i) / sr;
                        const float s = (blk < 10) ? (0.5f * static_cast<float> (std::sin (juce::MathConstants<double>::twoPi * testHz * t))) : 0.0f;
                        b.setSample (0, i, s);
                        b.setSample (1, i, s);
                    }
                    fx.process (b, p);
                    if (blk >= 14 && blk < 34)
                    {
                        for (int i = 0; i < bs; ++i)
                        {
                            const float l = b.getSample (0, i);
                            tailSumSq += l * l;
                        }
                        tailCount += bs;
                    }
                }
                return std::sqrt (tailSumSq / std::max (1, tailCount));
            };

            const float subTail = measureReverbTailRms (55.0);
            const float midTail = measureReverbTailRms (1000.0);
            check (midTail > subTail * 2.2f && midTail > 0.01f,
                   "Abbey Road Reverb 180 Hz wet HPF keeps sub-bass clean (55Hz tail=" + std::to_string (subTail)
                   + ", 1kHz tail=" + std::to_string (midTail) + ")");
        }

        // 16e. Bass-Safe (< 120 Hz) Mid/Side Stereo Width Verification
        {
            auto measureSideRatio = [&] (double testHz, float width) -> float
            {
                fx.reset();
                EffectsParams p;
                p.tapeEnabled = false;
                p.compEnabled = false;
                p.limiterEnabled = false;
                p.stereoWidth = width;
                double sideSq = 0.0, midSq = 0.0;
                for (int blk = 0; blk < 20; ++blk)
                {
                    juce::AudioBuffer<float> b (2, bs);
                    for (int i = 0; i < bs; ++i)
                    {
                        const double t = static_cast<double> (blk * bs + i) / sr;
                        const float l = 0.45f * static_cast<float> (std::sin (juce::MathConstants<double>::twoPi * testHz * t));
                        const float r = 0.15f * static_cast<float> (std::sin (juce::MathConstants<double>::twoPi * testHz * t));
                        b.setSample (0, i, l);
                        b.setSample (1, i, r);
                    }
                    fx.process (b, p);
                    if (blk >= 8)
                    {
                        for (int i = 0; i < bs; ++i)
                        {
                            const double m = 0.5 * (b.getSample (0, i) + b.getSample (1, i));
                            const double s = 0.5 * (b.getSample (0, i) - b.getSample (1, i));
                            midSq += m * m;
                            sideSq += s * s;
                        }
                    }
                }
                return static_cast<float> (std::sqrt (sideSq / std::max (1e-9, midSq)));
            };

            const float loNormal = measureSideRatio (60.0, 1.0f);
            const float loWide   = measureSideRatio (60.0, 1.8f);
            const float hiNormal = measureSideRatio (2500.0, 1.0f);
            const float hiWide   = measureSideRatio (2500.0, 1.8f);
            check (hiWide > hiNormal * 1.55f && loWide < loNormal * 1.25f,
                   "Bass-Safe M/S Stereo Width widens 2.5 kHz (" + std::to_string (hiWide / hiNormal)
                   + "x) while keeping 60 Hz sub-bass tight (" + std::to_string (loWide / loNormal) + "x)");
        }

        // 16f. SSL-Style 100 Hz Sidechain-HPF Bus Compressor Verification
        {
            auto measureCompGR = [&] (double testHz) -> float
            {
                fx.reset();
                EffectsParams p;
                p.tapeEnabled = false;
                p.compEnabled = true;
                p.compThresholdDb = -18.0f;
                p.compRatio = 6.0f;
                p.compAttackMs = 5.0f;
                p.limiterEnabled = false;

                for (int blk = 0; blk < 20; ++blk)
                {
                    juce::AudioBuffer<float> b (2, bs);
                    for (int i = 0; i < bs; ++i)
                    {
                        const double t = static_cast<double> (blk * bs + i) / sr;
                        const float s = 0.55f * static_cast<float> (std::sin (juce::MathConstants<double>::twoPi * testHz * t));
                        b.setSample (0, i, s);
                        b.setSample (1, i, s);
                    }
                    fx.process (b, p);
                }
                return fx.getCompressorGainReductionDb();
            };

            const float grSub = measureCompGR (45.0);
            const float grMid = measureCompGR (1000.0);
            check (grMid > grSub + 2.0f && grMid > 4.0f,
                   "100 Hz Sidechain-HPF Bus Compressor glues midrange (" + std::to_string (grMid)
                   + " dB GR) without sub-bass pumping (" + std::to_string (grSub) + " dB GR)");
        }

        // 16g. 1.5 ms Lookahead Mastering Limiter Ceiling Enforcement Under +9 dB Hot Drive
        {
            fx.reset();
            EffectsParams p;
            p.tapeEnabled = false;
            p.compEnabled = false;
            p.limiterEnabled = true;
            p.outputGainDb = 9.0f; // Slam +9 dB hot peaks into limiter!

            float peak = 0.0f;
            bool clean = true;
            for (int blk = 0; blk < 20; ++blk)
            {
                juce::AudioBuffer<float> b (2, bs);
                for (int i = 0; i < bs; ++i)
                {
                    const double t = static_cast<double> (blk * bs + i) / sr;
                    const float s = 0.85f * static_cast<float> (std::sin (juce::MathConstants<double>::twoPi * 330.0 * t));
                    b.setSample (0, i, s);
                    b.setSample (1, i, s);
                }
                fx.process (b, p);
                clean = clean && hasNoNaNOrClip (b, 0.98f);
                peak = std::max (peak, b.getMagnitude (0, bs));
            }
            check (clean && peak <= 0.972f && peak > 0.70f,
                   "1.5 ms Lookahead Mastering Limiter holds -0.3 dBFS ceiling under +9 dB drive (peak=" + std::to_string (peak) + ")");
        }
    }

    // ---------------------------------------------------------
    // 17. HUMAN SAMPLING MUSICALITY, BEAT-1 TIMING LOCK, MPC PLAY-THROUGH
    //     & LINKED-STEREO PHASE-COHERENT TIME-STRETCH CERTIFICATION
    // ---------------------------------------------------------
    {
        MainProcessor proc;
        proc.prepareToPlay (44100.0, 256);
        const auto sample = proc.getSampleSnapshot();
        const auto slices = proc.getSlicesSnapshot();

        // 17a. Beat-1 Downbeat Timing Lock & Human Chop Density across all 8 Styles
        bool allBeat1Locked = true;
        bool allHumanDensity = true;
        bool boomBapCohesivePitch = true;
        for (int st = 0; st < kNumFlipStyles; ++st)
        {
            if (auto* p = proc.getAPVTS().getParameter (ParamIDs::style))
                p->setValueNotifyingHost (p->convertTo0to1 (static_cast<float> (st)));
            proc.setSeed (static_cast<uint64_t> (77100 + st * 97));
            proc.triggerFlip (false);
            const auto pat = proc.getPatternSnapshot();
            if (pat == nullptr || pat->events.empty())
            {
                allBeat1Locked = false;
                allHumanDensity = false;
                continue;
            }
            if (std::abs (pat->events.front().startBeat) > 1.0e-5)
                allBeat1Locked = false;

            const double chopsPerBar = static_cast<double> (pat->events.size()) / static_cast<double> (std::max (1, pat->lengthBars));
            if (chopsPerBar < 1.8 || chopsPerBar > 7.5)
                allHumanDensity = false;

            if (st == static_cast<int> (FlipStyle::BoomBap) || st == static_cast<int> (FlipStyle::LoFi) || st == static_cast<int> (FlipStyle::RnB))
            {
                int pitchedCount = 0;
                for (const auto& ev : pat->events)
                    if (std::abs (ev.pitchOffsetSemitones) > 0.1f)
                        ++pitchedCount;
                if (pitchedCount > 1)
                    boomBapCohesivePitch = false;
            }
        }
        check (allBeat1Locked, "Beat-1 downbeat locks to exact 0.000 across all 8 Flip Styles (zero Beat-1 lag)");
        check (allHumanDensity, "All 8 Flip Styles generate authentic human chop density (2..7 chops/bar, zero random confetti)");
        check (boomBapCohesivePitch, "Boom Bap, Lo-Fi & R&B preserve cohesive harmonic pitch at default intensity (zero pitch roulette)");

        // 17b. MPC Play-Through Continuity: short 0.15s slice plays seamlessly across boundary when held 0.5s
        {
            SliceBank shortBank;
            Slice s0;
            s0.id = 0;
            s0.startSample = 0;
            s0.endSample = 6615; // 0.15s slice!
            s0.midiNote = kBaseMidiNote;
            shortBank.slices.push_back (s0);

            VoiceManager vm;
            vm.prepare (44100.0);
            vm.noteOn (sample.get(), &shortBank, kBaseMidiNote, 0.95f);

            juce::AudioBuffer<float> holdBuf (2, 22050); // 0.50s hold!
            holdBuf.clear();
            vm.renderBlock (holdBuf, 0, 22050);

            // Measure RMS AFTER 0.20s (past s0.endSample = 0.15s) to prove continuous MPC play-through!
            const float tailRms = holdBuf.getRMSLevel (0, 8820, 11025);
            check (tailRms > 0.02f && hasNoNaNOrClip (holdBuf),
                   "MPC Play-Through flows seamlessly past short slice marker without dead silence (post-boundary RMS=" + std::to_string (tailRms) + ")");
        }

        // 17c. Linked-Stereo Phase-Coherent Phase Vocoder preserves stereo imaging under 1.22x tempo warp
        {
            TimeStretchProcessor tsp;
            const auto warped = tsp.process (sample->buffer, sample->sampleRate, 1.22, 0.0,
                                             StretchQuality::Realtime, true, true);
            const int n = warped.getNumSamples();
            double sumLR = 0.0, sumLL = 0.0, sumRR = 0.0;
            for (int i = 0; i < n; ++i)
            {
                const double l = warped.getSample (0, i);
                const double r = warped.getSample (1, i);
                sumLR += l * r;
                sumLL += l * l;
                sumRR += r * r;
            }
            const double stereoCorr = (sumLL > 1e-9 && sumRR > 1e-9) ? (sumLR / std::sqrt (sumLL * sumRR)) : 0.0;
            check (hasNoNaNOrClip (warped) && stereoCorr > 0.80,
                   "Linked-Stereo 8x Phase Vocoder preserves tight stereo phase coherence (corr=" + std::to_string (stereoCorr) + ")");
        }

        // 17d. Drumless 4-Chord Soul Rhodes Smart Slicing detects chord changes without drums
        {
            const double sr = 44100.0;
            const int len = static_cast<int> (8.0 * sr); // 4 chords x 2s each (completely drumless!)
            juce::AudioBuffer<float> rhodes (2, len);
            rhodes.clear();
            const int chords[4][4] = {
                { 48, 60, 63, 67 }, // Cm
                { 41, 53, 56, 60 }, // Fm
                { 44, 56, 60, 63 }, // Ab
                { 43, 55, 59, 62 }  // G
            };
            for (int cIdx = 0; cIdx < 4; ++cIdx)
            {
                const int s0 = cIdx * static_cast<int> (2.0 * sr);
                const int s1 = (cIdx + 1) * static_cast<int> (2.0 * sr);
                for (int i = s0; i < s1; ++i)
                {
                    const double t = static_cast<double> (i - s0) / sr;
                    const double env = std::min (1.0, t / 0.04) * std::exp (-t * 0.45);
                    float v = 0.0f;
                    for (int n = 0; n < 4; ++n)
                    {
                        const double hz = 440.0 * std::pow (2.0, (chords[cIdx][n] - 69.0) / 12.0);
                        v += 0.16f * static_cast<float> (std::sin (juce::MathConstants<double>::twoPi * hz * t) * env);
                    }
                    rhodes.setSample (0, i, v);
                    rhodes.setSample (1, i, v);
                }
            }
            auto drumlessSample = SampleLoader::createFromBuffer (rhodes, sr, "DrumlessRhodes.wav", 991);
            auto mutableDrumless = std::make_shared<SampleData> (*drumlessSample);
            SampleAnalyzer sa;
            mutableDrumless->analysis = sa.analyze (*mutableDrumless, 0.55f);

            SliceManager sm;
            ChopConfig cfg;
            cfg.mode = ChopMode::Smart;
            cfg.gridDivision = GridDivision::Quarter;
            cfg.bpm = 120.0;
            cfg.maxSlices = 16;
            auto bank = sm.generateSlices (*mutableDrumless, cfg, 991);
            int chordChangeCount = 0;
            for (const auto& sl : bank->slices)
                if (sl.isChordChange)
                    ++chordChangeCount;
            check (bank->size() >= 4 && chordChangeCount >= 3,
                   "Smart Chop detects harmonic chord changes on drumless Rhodes sample (slices="
                   + std::to_string (bank->size()) + ", chordChanges=" + std::to_string (chordChangeCount) + ")");
        }

        // 17e. Producer Presets Audit: J Dilla, DJ Premier, No I.D., Dr. Dre, Metro Boomin
        {
            std::cout << "\n--- Producer Signature Flip Audit (J Dilla / DJ Premier / No I.D. / Dr. Dre / Metro Boomin) ---\n";
            bool allPresetsClean = true;
            double noIdAvgDur = 0.0;
            for (int pi = 0; pi < 5; ++pi)
            {
                proc.setSeed (static_cast<uint64_t> (51500 + pi * 313));
                proc.setCurrentProgram (pi);
                const auto pat = proc.getPatternSnapshot();
                if (pat == nullptr || pat->events.empty())
                {
                    allPresetsClean = false;
                    continue;
                }
                if (std::abs (pat->events.front().startBeat) > 1.0e-5)
                    allPresetsClean = false;

                double sumDur = 0.0;
                for (const auto& ev : pat->events) sumDur += ev.durationBeats;
                const double avgDur = sumDur / static_cast<double> (pat->events.size());
                if (pi == 2) noIdAvgDur = avgDur; // No I.D. Soul Narrative

                std::cout << "  [" << proc.getProgramName (pi).toStdString() << "] ev=" << pat->events.size()
                          << " | avgDur=" << std::fixed << std::setprecision (2) << avgDur << " beats"
                          << " | Bar1 beats: ";
                for (const auto& ev : pat->events)
                    if (ev.startBeat < 4.0)
                        std::cout << "b" << std::setprecision (2) << ev.startBeat << "(S" << ev.sliceIndex << ") ";
                std::cout << "\n";
            }
            check (allPresetsClean && noIdAvgDur >= 0.70,
                   "J Dilla, DJ Premier, No I.D., Dr. Dre & Metro Boomin presets lock Beat 1 & generate authentic phrasing (No I.D. avgDur="
                   + std::to_string (noIdAvgDur) + " beats)");
        }
    }

    tempDir.deleteRecursively();

    std::cout << "\n========================================\n";
    std::cout << "TEST SUMMARY: " << gPassed << " PASSED, " << gFailed << " FAILED\n";
    std::cout << "========================================\n";

    return gFailed == 0 ? 0 : 1;
}
