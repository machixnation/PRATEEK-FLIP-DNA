#pragma once

#include "Types.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <memory>
#include <vector>

namespace flipdna
{

// Optional pre-rendered time-stretched / pitch-shifted stereo audio buffer for a slice
// so real-time voice playback incurs zero heavy STFT allocation or latency spikes.
struct ProcessedSliceAudio
{
    juce::AudioBuffer<float> buffer;
    double sampleRate = 44100.0;
    float pitchSemitones = 0.0f;
    float timeStretchRatio = 1.0f;
    bool formantPreserved = true;
};

struct Slice
{
    int id = 0;
    int startSample = 0;
    int endSample = 0;

    // Musical & sound-shaping parameters
    float pitchSemitones = 0.0f;   // -24..+24
    float gainDb = 0.0f;           // -24..+12 dB
    float pan = 0.0f;              // -1..+1
    float timeStretchRatio = 1.0f; // 0.5..2.0 (1.0 = original duration)

    // Per-slice ADSR envelope (punchy MPC 3000 defaults)
    float attackMs = 1.5f;
    float decayMs = 120.0f;
    float sustain = 1.0f;
    float releaseMs = 30.0f;

    // Per-slice filter
    FilterMode filterMode = FilterMode::LowPass;
    float filterCutoffHz = 18000.0f;
    float filterResonance = 0.707f;

    // Playback flags
    PlaybackDirection direction = PlaybackDirection::Forward;
    bool reverse = false;
    bool loop = false;
    int midiNote = kBaseMidiNote;
    bool muted = false;
    bool solo = false;
    bool locked = false;
    int chokeGroup = 1; // 0 = no choke, 1..8 = mutually exclusive choke group

    // Analysis metadata used by FlipEngine for J Dilla / No I.D. harmonic & musical chop selection
    float rmsEnergy = 0.0f;
    float peakEnergy = 0.0f;
    float attackSharpness = 0.0f;
    float percussiveness = 0.5f;
    float spectralCentroidHz = 1000.0f;
    int estimatedPitchClass = -1;
    std::array<float, 12> chroma {};     // Normalized 12-bin pitch-class profile (chord DNA!)
    float harmonicClarity = 0.0f;        // How rich/tonal the chord or melody is [0..1]
    float bassEnergy = 0.0f;             // Low-end foundation energy [0..1]
    bool isChordChange = false;          // True when slice begins on a fresh harmonic chord change
    float usefulnessScore = 0.5f;
    bool isSilent = false;

    // Pre-rendered independent pitch/time stretched audio (optional per-slice override cache)
    std::shared_ptr<const ProcessedSliceAudio> processedAudio;

    int getLengthSamples() const noexcept { return std::max (0, endSample - startSample); }
};

struct SliceBank
{
    std::vector<Slice> slices;
    ChopMode mode = ChopMode::Smart;
    GridDivision gridDivision = GridDivision::Quarter;
    uint64_t sampleRevisionId = 0;
    uint64_t revisionId = 0;

    // Continuous whole-sample warped/pitched master buffer for seamless MPC play-through
    // when Host BPM Tempo Sync or Global Pitch is active (zero boundary gaps between slices!).
    std::shared_ptr<const ProcessedSliceAudio> warpedMasterAudio;

    bool empty() const noexcept { return slices.empty(); }
    int size() const noexcept { return static_cast<int> (slices.size()); }

    const Slice* findByMidiNote (int midiNote) const noexcept
    {
        for (const auto& s : slices)
            if (s.midiNote == midiNote)
                return &s;
        return nullptr;
    }

    int findIndexByMidiNote (int midiNote) const noexcept
    {
        for (size_t i = 0; i < slices.size(); ++i)
            if (slices[i].midiNote == midiNote)
                return static_cast<int> (i);
        return -1;
    }
};

using SliceBankSnapshotPtr = std::shared_ptr<const SliceBank>;

} // namespace flipdna
