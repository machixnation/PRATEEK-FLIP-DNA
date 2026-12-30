#pragma once

#include "../core/Types.h"
#include <array>
#include <vector>

namespace flipdna
{

// Genuine musical arrangement profile for each of the 8 production styles.
struct StyleProfile
{
    FlipStyle style = FlipStyle::BoomBap;
    juce::String name;

    // 16-step (1-bar of 16th notes) base groove probability weights [0..1]
    // Distinct bar-A (call) and bar-B (response) rhythmic templates.
    std::array<float, 16> barAWeights {};
    std::array<float, 16> barBWeights {};

    float defaultSwing = 0.58f;        // 0.5 = straight .. 0.72 = heavy swing
    float restProbability = 0.20f;     // Rhythmic space / breathability
    float repeatPhraseProb = 0.65f;    // How strongly Bar 1 motif repeats in Bar 3
    float reverseProb = 0.08f;         // Probability of tasteful reverse chops
    float stutterProb = 0.08f;         // Probability of 1/32 or triplet stutters
    float pitchVariationProb = 0.25f;  // Probability of non-zero melodic pitch shift
    float filterMotionAmount = 0.20f;  // Subtle per-step filter cutoff phrasing
    float panSpread = 0.15f;           // Stereo chop movement
    float microTimingBiasMs = 0.0f;    // Positive = laid-back behind the beat (Lo-Fi / Boom Bap)
    float velocityDynamicRange = 0.30f;

    bool preferHalfTime = false;
    bool preferDoubleTime = false;
    bool preferLongPhrases = false;
    bool preferTriplets = false;
    bool fourOnFloorSyncopation = false;

    // Allowed musical pitch shift intervals (semitones) tailored to genre character
    std::vector<int> preferredPitchOffsets;

    // Ideal number of active steps per bar (base, scaled by complexity)
    int minStepsPerBar = 4;
    int maxStepsPerBar = 10;
};

class StyleEngine
{
public:
    StyleEngine() = default;

    static StyleProfile getProfile (FlipStyle style);
    static std::vector<FlipStyle> getAllStyles();
};

} // namespace flipdna
