#pragma once

#include "SliceVoice.h"
#include "../core/SampleData.h"
#include "../core/Slice.h"
#include <array>
#include <atomic>

namespace flipdna
{

class VoiceManager
{
public:
    VoiceManager() = default;

    void prepare (double sampleRate);
    void reset();

    void setMaxVoices (int count) noexcept { maxActiveVoices = std::clamp (count, 1, kMaxVoices); }
    int getMaxVoices() const noexcept { return maxActiveVoices; }

    void setPolyphonic (bool isPoly) noexcept { polyphonic = isPoly; }
    bool isPolyphonic() const noexcept { return polyphonic; }

    void setGlobalPitchSemitones (float semis) noexcept { globalPitchSemitones = std::clamp (semis, -24.0f, 24.0f); }
    void setAutoFadeEnabled (bool enabled) noexcept { autoFadeEnabled = enabled; }
    void setGlobalEnvelopeScales (float attackScale, float releaseScale) noexcept
    {
        globalAttackScale = std::clamp (attackScale, 0.1f, 4.0f);
        globalReleaseScale = std::clamp (releaseScale, 0.1f, 4.0f);
    }

    // Trigger slice by MIDI note (36..99) or explicit slice index + optional PatternEvent overrides
    void noteOn (const SampleData* sample,
                 const SliceBank* slices,
                 int midiNote,
                 float velocity,
                 float eventPitchOffset = 0.0f,
                 float eventFilterCutoffMod = 1.0f,
                 float eventPanOffset = 0.0f,
                 bool eventReverseOverride = false);

    void noteOff (int midiNote);
    void allNotesOff (bool immediate = false);

    void setPitchBend (float normalizedMinusOneToPlusOne) noexcept
    {
        pitchBendSemitones = std::clamp (normalizedMinusOneToPlusOne, -1.0f, 1.0f) * 2.0f;
    }

    void setModWheel (float normalizedZeroToOne) noexcept
    {
        modWheel = std::clamp (normalizedZeroToOne, 0.0f, 1.0f);
    }

    // Render all active voices into stereo buffer (adds to buffer; caller should clear first).
    void renderBlock (juce::AudioBuffer<float>& buffer, int startSample, int numSamples);

    // Atomic state readouts for UI thread (zero locks)
    uint64_t getActiveSliceMask() const noexcept { return activeSliceMask.load (std::memory_order_relaxed); }
    int getPrimaryPlayheadSample() const noexcept { return primaryPlayheadSample.load (std::memory_order_relaxed); }
    int getActiveVoiceCount() const noexcept { return activeVoiceCount.load (std::memory_order_relaxed); }

private:
    SliceVoice* allocateVoice (int chokeGroup);

    std::array<SliceVoice, kMaxVoices> voices;
    double sampleRate = 44100.0;
    int maxActiveVoices = kDefaultVoices;
    bool polyphonic = true;
    float globalPitchSemitones = 0.0f;
    bool autoFadeEnabled = true;
    float globalAttackScale = 1.0f;
    float globalReleaseScale = 1.0f;
    float pitchBendSemitones = 0.0f;
    float modWheel = 0.0f;
    uint64_t voiceAgeCounter = 0;

    std::atomic<uint64_t> activeSliceMask { 0 };
    std::atomic<int> primaryPlayheadSample { 0 };
    std::atomic<int> activeVoiceCount { 0 };
};

} // namespace flipdna
