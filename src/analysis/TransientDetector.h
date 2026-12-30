#pragma once

#include "../core/SampleData.h"
#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <vector>

namespace flipdna
{

struct TransientAnalysisOutput
{
    std::vector<OnsetMarker> transients;
    std::vector<float> onsetEnvelope;  // hop-rate onset detection function
    std::vector<float> rmsEnvelope;    // hop-rate RMS energy
    int hopSize = 256;
    double integratedLoudnessDb = -60.0;
    float peakAmplitude = 0.0f;
    float harmonicRatio = 0.5f;
    bool isMostlySilent = false;
    int firstNonSilentSample = 0;
    int lastNonSilentSample = 0;
};

class TransientDetector
{
public:
    TransientDetector() = default;

    // Runs STFT spectral flux + HFC + RMS + HPSS median separation + adaptive peak picking.
    // sensitivity in [0..1] (default 0.55; higher = more transients detected).
    TransientAnalysisOutput analyze (const juce::AudioBuffer<float>& buffer,
                                     double sampleRate,
                                     float sensitivity = 0.55f,
                                     const std::atomic<bool>* cancelFlag = nullptr) const;
};

} // namespace flipdna
