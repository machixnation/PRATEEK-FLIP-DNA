#pragma once

#include "TransientDetector.h"
#include "TempoDetector.h"
#include "KeyDetector.h"
#include "../core/SampleData.h"
#include <atomic>
#include <functional>

namespace flipdna
{

class SampleAnalyzer
{
public:
    SampleAnalyzer() = default;

    // Runs complete synchronous analysis (call on background thread or offline tests).
    AnalysisResult analyze (const SampleData& sample,
                            float transientSensitivity = 0.55f,
                            const std::atomic<bool>* cancelFlag = nullptr) const;

private:
    TransientDetector transientDetector;
    TempoDetector tempoDetector;
    KeyDetector keyDetector;
};

} // namespace flipdna
