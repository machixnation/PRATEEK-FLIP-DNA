#pragma once

#include "Types.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <memory>
#include <vector>

namespace flipdna
{

struct OnsetMarker
{
    int sampleIndex = 0;
    float strength = 0.0f;     // [0..1] normalized onset strength
    float percussiveness = 0.5f; // [0..1] 1 = percussive, 0 = harmonic
};

struct AnalysisResult
{
    double detectedBpm = 120.0;
    float bpmConfidence = 0.0f; // [0..1]

    int detectedKeyRoot = 0; // 0=C .. 11=B
    MusicalMode detectedMode = MusicalMode::Minor;
    float keyConfidence = 0.0f; // [0..1]
    std::array<float, 12> pitchClassProfile {};

    double integratedLoudnessDb = -60.0;
    float peakAmplitude = 0.0f;
    float harmonicRatio = 0.5f; // [0..1] harmonic vs percussive energy ratio
    bool isMostlySilent = false;

    int firstNonSilentSample = 0;
    int lastNonSilentSample = 0;

    std::vector<OnsetMarker> transients;
    std::vector<int> beatPositions;     // sample indices
    std::vector<int> downbeatPositions; // sample indices
    std::vector<int> phraseBoundaries;  // sample indices

    bool isValid = false;
};

// Immutable loaded audio sample container published safely to the audio thread.
struct SampleData
{
    juce::AudioBuffer<float> buffer;
    double sampleRate = 44100.0;
    int bitDepth = 24;
    juce::File sourceFile;
    juce::String displayName { "No Sample Loaded" };
    AnalysisResult analysis;
    uint64_t revisionId = 0;

    int getNumSamples() const noexcept { return buffer.getNumSamples(); }
    int getNumChannels() const noexcept { return buffer.getNumChannels(); }
    double getDurationSeconds() const noexcept
    {
        return sampleRate > 0.0 ? static_cast<double> (buffer.getNumSamples()) / sampleRate : 0.0;
    }
    bool isEmpty() const noexcept { return buffer.getNumSamples() <= 0 || buffer.getNumChannels() <= 0; }
};

using SampleSnapshotPtr = std::shared_ptr<const SampleData>;

} // namespace flipdna
