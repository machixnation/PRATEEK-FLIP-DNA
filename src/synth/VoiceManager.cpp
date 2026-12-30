#include "VoiceManager.h"
#include <algorithm>

namespace flipdna
{

void VoiceManager::prepare (double sr)
{
    sampleRate = sr > 0.0 ? sr : 44100.0;
    for (auto& v : voices)
        v.prepare (sampleRate);
}

void VoiceManager::reset()
{
    for (auto& v : voices)
        v.reset();
    activeSliceMask.store (0, std::memory_order_relaxed);
    primaryPlayheadSample.store (0, std::memory_order_relaxed);
    activeVoiceCount.store (0, std::memory_order_relaxed);
}

SliceVoice* VoiceManager::allocateVoice (int chokeGroup)
{
    const int limit = polyphonic ? std::clamp (maxActiveVoices, 1, kMaxVoices) : 1;

    // Enforce choke groups and mono mode
    for (int i = 0; i < kMaxVoices; ++i)
    {
        if (! voices[static_cast<size_t> (i)].isActive())
            continue;
        if (! polyphonic || (chokeGroup > 0 && voices[static_cast<size_t> (i)].getChokeGroup() == chokeGroup))
            voices[static_cast<size_t> (i)].chokeQuick();
    }

    // 1. Prefer a free voice slot within polyphony cap
    int activeCount = 0;
    for (int i = 0; i < kMaxVoices; ++i)
    {
        if (voices[static_cast<size_t> (i)].isActive())
            ++activeCount;
    }

    if (activeCount < limit)
    {
        for (int i = 0; i < kMaxVoices; ++i)
        {
            if (! voices[static_cast<size_t> (i)].isActive())
                return &voices[static_cast<size_t> (i)];
        }
    }

    // 2. Steal oldest releasing voice first
    SliceVoice* candidate = nullptr;
    uint64_t oldestAge = UINT64_MAX;
    for (int i = 0; i < kMaxVoices; ++i)
    {
        auto& v = voices[static_cast<size_t> (i)];
        if (v.isActive() && v.isReleasing() && v.getStartAge() < oldestAge)
        {
            oldestAge = v.getStartAge();
            candidate = &v;
        }
    }
    if (candidate != nullptr)
        return candidate;

    // 3. Otherwise steal oldest active voice
    oldestAge = UINT64_MAX;
    for (int i = 0; i < kMaxVoices; ++i)
    {
        auto& v = voices[static_cast<size_t> (i)];
        if (v.getStartAge() < oldestAge)
        {
            oldestAge = v.getStartAge();
            candidate = &v;
        }
    }
    return candidate != nullptr ? candidate : &voices[0];
}

void VoiceManager::noteOn (const SampleData* sample,
                           const SliceBank* slices,
                           int midiNote,
                           float velocity,
                           float eventPitchOffset,
                           float eventFilterCutoffMod,
                           float eventPanOffset,
                           bool eventReverseOverride)
{
    if (sample == nullptr || sample->isEmpty() || slices == nullptr || slices->empty())
        return;

    const int sliceIdx = slices->findIndexByMidiNote (midiNote);
    if (sliceIdx < 0 || sliceIdx >= slices->size())
        return;

    const auto& slice = slices->slices[static_cast<size_t> (sliceIdx)];

    // Check solo / mute state
    bool anySolo = false;
    for (const auto& s : slices->slices)
    {
        if (s.solo)
        {
            anySolo = true;
            break;
        }
    }
    if (slice.muted || (anySolo && ! slice.solo))
        return;

    auto* voice = allocateVoice (slice.chokeGroup);
    if (voice == nullptr)
        return;

    VoiceTriggerParams params;
    params.sliceIndex = sliceIdx;
    params.midiNote = midiNote;
    params.velocity = velocity;
    params.eventPitchOffsetSemitones = eventPitchOffset;
    params.eventFilterCutoffMod = eventFilterCutoffMod;
    params.eventPanOffset = eventPanOffset;
    params.eventReverseOverride = eventReverseOverride;
    params.globalPitchSemitones = globalPitchSemitones;
    params.autoFadeEnabled = autoFadeEnabled;
    params.globalAttackScale = globalAttackScale;
    params.globalReleaseScale = globalReleaseScale;

    voice->start (*sample, slice, params, ++voiceAgeCounter, slices->warpedMasterAudio.get());
}

void VoiceManager::noteOff (int midiNote)
{
    for (auto& v : voices)
    {
        if (v.isActive() && v.getMidiNote() == midiNote)
            v.noteOff();
    }
}

void VoiceManager::allNotesOff (bool immediate)
{
    for (auto& v : voices)
    {
        if (immediate)
            v.reset();
        else
            v.chokeQuick();
    }
    if (immediate)
    {
        activeSliceMask.store (0, std::memory_order_relaxed);
        activeVoiceCount.store (0, std::memory_order_relaxed);
    }
}

void VoiceManager::renderBlock (juce::AudioBuffer<float>& buffer, int startSample, int numSamples)
{
    if (numSamples <= 0 || buffer.getNumChannels() <= 0)
        return;

    auto* outL = buffer.getWritePointer (0) + startSample;
    auto* outR = (buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : buffer.getWritePointer (0)) + startSample;

    uint64_t mask = 0;
    int count = 0;
    uint64_t newestAge = 0;
    int newestPos = primaryPlayheadSample.load (std::memory_order_relaxed);

    for (auto& v : voices)
    {
        if (! v.isActive())
            continue;

        v.render (outL, outR, numSamples, pitchBendSemitones, modWheel);

        if (v.isActive())
        {
            ++count;
            const int idx = v.getSliceIndex();
            if (idx >= 0 && idx < 64)
                mask |= (1ULL << static_cast<uint64_t> (idx));
            if (v.getStartAge() >= newestAge)
            {
                newestAge = v.getStartAge();
                newestPos = v.getCurrentSamplePosition();
            }
        }
    }

    activeSliceMask.store (mask, std::memory_order_relaxed);
    activeVoiceCount.store (count, std::memory_order_relaxed);
    if (count > 0)
        primaryPlayheadSample.store (newestPos, std::memory_order_relaxed);
}

} // namespace flipdna
