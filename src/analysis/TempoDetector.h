#pragma once

#include "TransientDetector.h"
#include <atomic>
#include <vector>

namespace flipdna
{

struct TempoAnalysisOutput
{
    double detectedBpm = 120.0;
    float confidence = 0.0f;
    std::vector<int> beatPositions;
    std::vector<int> downbeatPositions;
    std::vector<int> phraseBoundaries;
};

class TempoDetector
{
public:
    TempoDetector() = default;

    // Autocorrelation + comb-filter BPM estimation, beat/downbeat phase estimation,
    // and multi-bar phrase boundary novelty detection.
    TempoAnalysisOutput analyze (const TransientAnalysisOutput& transientData,
                                 int totalSamples,
                                 double sampleRate,
                                 const std::atomic<bool>* cancelFlag = nullptr) const;
};

} // namespace flipdna
