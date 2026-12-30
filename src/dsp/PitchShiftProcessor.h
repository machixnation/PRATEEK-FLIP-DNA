#pragma once

#include "TimeStretchProcessor.h"
#include "../core/SampleData.h"
#include "../core/Slice.h"

namespace flipdna
{

// Musical Key & Pitch Shifting Engine.
// Wraps TimeStretchProcessor to perform duration-preserving pitch shifting
// with optional formant preservation, key transposition math, and per-slice pre-rendering.
class PitchShiftProcessor
{
public:
    PitchShiftProcessor() = default;

    // Computes shortest musical semitone delta from detectedKeyRoot -> targetKeyRoot in [-6, +6].
    static int computeKeyShiftSemitones (int detectedRoot, int targetRoot) noexcept;

    // Constrains a semitone shift to the chosen scale if scaleMode == ScaleConstrained.
    static float constrainPitch (float rawSemitones,
                                 int targetRoot,
                                 MusicalMode targetMode,
                                 PitchScaleMode scaleMode) noexcept;

    // Duration-preserving pitch shift of an audio buffer.
    juce::AudioBuffer<float> shiftPitch (const juce::AudioBuffer<float>& input,
                                         double sampleRate,
                                         double semitones,
                                         StretchQuality quality = StretchQuality::Realtime,
                                         bool preserveFormants = true) const;

    // Pre-renders a single Slice's audio segment with independent pitch + time stretch
    // for zero-latency-spike real-time playback.
    std::shared_ptr<const ProcessedSliceAudio> renderSlice (const SampleData& sample,
                                                            const Slice& slice,
                                                            double globalPitchSemitones,
                                                            double globalTimeStretchRatio,
                                                            StretchQuality quality = StretchQuality::Realtime,
                                                            bool preserveFormants = true) const;

private:
    TimeStretchProcessor stretcher;
};

} // namespace flipdna
