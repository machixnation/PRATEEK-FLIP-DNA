#include "SampleAnalyzer.h"

namespace flipdna
{

AnalysisResult SampleAnalyzer::analyze (const SampleData& sample,
                                        float transientSensitivity,
                                        const std::atomic<bool>* cancelFlag) const
{
    AnalysisResult res;
    if (sample.isEmpty())
    {
        res.isMostlySilent = true;
        res.isValid = false;
        return res;
    }

    const auto transOut = transientDetector.analyze (sample.buffer, sample.sampleRate, transientSensitivity, cancelFlag);
    if (cancelFlag != nullptr && cancelFlag->load (std::memory_order_relaxed))
        return res;

    res.transients = transOut.transients;
    res.integratedLoudnessDb = transOut.integratedLoudnessDb;
    res.peakAmplitude = transOut.peakAmplitude;
    res.harmonicRatio = transOut.harmonicRatio;
    res.isMostlySilent = transOut.isMostlySilent;
    res.firstNonSilentSample = transOut.firstNonSilentSample;
    res.lastNonSilentSample = transOut.lastNonSilentSample;

    if (res.isMostlySilent)
    {
        res.detectedBpm = 120.0;
        res.bpmConfidence = 0.0f;
        res.keyConfidence = 0.0f;
        res.isValid = true;
        return res;
    }

    const auto tempoOut = tempoDetector.analyze (transOut, sample.getNumSamples(), sample.sampleRate, cancelFlag);
    if (cancelFlag != nullptr && cancelFlag->load (std::memory_order_relaxed))
        return res;

    res.detectedBpm = tempoOut.detectedBpm;
    res.bpmConfidence = tempoOut.confidence;
    res.beatPositions = tempoOut.beatPositions;
    res.downbeatPositions = tempoOut.downbeatPositions;
    res.phraseBoundaries = tempoOut.phraseBoundaries;

    const auto keyOut = keyDetector.analyze (sample.buffer, sample.sampleRate, cancelFlag);
    if (cancelFlag != nullptr && cancelFlag->load (std::memory_order_relaxed))
        return res;

    res.detectedKeyRoot = keyOut.rootPitchClass;
    res.detectedMode = keyOut.mode;
    res.keyConfidence = keyOut.confidence;
    res.pitchClassProfile = keyOut.pitchClassProfile;
    res.isValid = true;

    return res;
}

} // namespace flipdna
