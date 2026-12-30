#pragma once

#include "../core/Types.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>

namespace flipdna
{

struct KeyAnalysisOutput
{
    int rootPitchClass = 0; // 0=C .. 11=B
    MusicalMode mode = MusicalMode::Minor;
    float confidence = 0.0f; // Honest uncertainty score [0..1]
    std::array<float, 12> pitchClassProfile {};
    bool valid = false;
};

class KeyDetector
{
public:
    KeyDetector() = default;

    // Harmonic Pitch Class Profile (HPCP / chromagram) using 4096-pt FFT + spectral-flatness
    // harmonic frame weighting + Krumhansl-Schmuckler / Temperley correlation across 24 keys.
    KeyAnalysisOutput analyze (const juce::AudioBuffer<float>& buffer,
                               double sampleRate,
                               const std::atomic<bool>* cancelFlag = nullptr) const;

    // Lightweight dominant pitch-class estimation for a single slice range.
    int estimateSlicePitchClass (const juce::AudioBuffer<float>& buffer,
                                 double sampleRate,
                                 int startSample,
                                 int endSample) const;
};

} // namespace flipdna
