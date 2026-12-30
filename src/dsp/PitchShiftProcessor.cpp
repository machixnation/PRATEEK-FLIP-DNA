#include "PitchShiftProcessor.h"
#include <algorithm>
#include <cmath>

namespace flipdna
{

int PitchShiftProcessor::computeKeyShiftSemitones (int detectedRoot, int targetRoot) noexcept
{
    int diff = ((targetRoot - detectedRoot) % 12 + 12) % 12;
    if (diff > 6)
        diff -= 12;
    return diff;
}

float PitchShiftProcessor::constrainPitch (float rawSemitones,
                                           int targetRoot,
                                           MusicalMode targetMode,
                                           PitchScaleMode scaleMode) noexcept
{
    if (scaleMode == PitchScaleMode::Chromatic)
        return std::clamp (rawSemitones, -24.0f, 24.0f);

    const int rounded = static_cast<int> (std::round (rawSemitones));
    const int snapped = quantizeSemitoneToScale (rounded, targetRoot, targetMode);
    return static_cast<float> (std::clamp (snapped, -24, 24));
}

juce::AudioBuffer<float> PitchShiftProcessor::shiftPitch (const juce::AudioBuffer<float>& input,
                                                          double sampleRate,
                                                          double semitones,
                                                          StretchQuality quality,
                                                          bool preserveFormants) const
{
    return stretcher.process (input, sampleRate, 1.0, semitones, quality, preserveFormants, true);
}

std::shared_ptr<const ProcessedSliceAudio> PitchShiftProcessor::renderSlice (const SampleData& sample,
                                                                             const Slice& slice,
                                                                             double globalPitchSemitones,
                                                                             double globalTimeStretchRatio,
                                                                             StretchQuality quality,
                                                                             bool preserveFormants) const
{
    const int total = sample.getNumSamples();
    const int start = std::clamp (slice.startSample, 0, std::max (0, total - 1));
    const int end = std::clamp (slice.endSample, start, total);
    const int len = end - start;
    if (len <= 0 || sample.getNumChannels() <= 0)
        return nullptr;

    const double totalPitch = std::clamp (globalPitchSemitones + static_cast<double> (slice.pitchSemitones), -24.0, 24.0);
    const double totalStretch = std::clamp (globalTimeStretchRatio * static_cast<double> (slice.timeStretchRatio), 0.25, 4.0);

    // If neither pitch nor stretch deviates meaningfully from 1:1, no pre-rendered buffer is needed
    if (std::abs (totalPitch) < 0.01 && std::abs (totalStretch - 1.0) < 0.005)
        return nullptr;

    const int chs = sample.getNumChannels();
    juce::AudioBuffer<float> sliceSeg (chs, len);
    for (int ch = 0; ch < chs; ++ch)
        sliceSeg.copyFrom (ch, 0, sample.buffer, ch, start, len);

    auto processed = std::make_shared<ProcessedSliceAudio>();
    processed->buffer = stretcher.process (sliceSeg, sample.sampleRate, totalStretch, totalPitch, quality, preserveFormants, true);
    processed->sampleRate = sample.sampleRate;
    processed->pitchSemitones = static_cast<float> (totalPitch);
    processed->timeStretchRatio = static_cast<float> (totalStretch);
    processed->formantPreserved = preserveFormants;
    return processed;
}

} // namespace flipdna
