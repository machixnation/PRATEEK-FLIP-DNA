#pragma once

#include "../core/Types.h"
#include <juce_audio_basics/juce_audio_basics.h>

namespace flipdna
{

// Independent professional Time-Stretch & Pitch-Shift DSP engine.
//
// Default backend: Built-in Phase-Locked STFT Phase Vocoder
//  - Laroche-Dolson Identity Phase Locking (eliminates vocoder phasiness)
//  - Spectral-flux Transient Phase Reset (preserves crisp drum & guitar attacks)
//  - Real-cepstrum Spectral Envelope Formant Preservation
//  - Dual quality modes:
//      Realtime:    1024-pt FFT, 256-sample synthesis hop (4x COLA overlap)
//      HighQuality: 4096-pt FFT, 512-sample synthesis hop (8x COLA overlap)
//
// Optional backend: Rubber Band Library (enabled via -DFLIPDNA_USE_RUBBERBAND=ON;
// requires GPLv2 compliance or a commercial Rubber Band license).
class TimeStretchProcessor
{
public:
    TimeStretchProcessor() = default;

    // Stretches input audio by timeRatio (e.g. 2.0 = half-time / twice as long,
    // 0.5 = double-time / half as long) WITHOUT changing pitch, and simultaneously
    // shifts pitch by pitchSemitones WITHOUT changing the stretched duration.
    juce::AudioBuffer<float> process (const juce::AudioBuffer<float>& input,
                                      double sampleRate,
                                      double timeRatio,
                                      double pitchSemitones,
                                      StretchQuality quality = StretchQuality::Realtime,
                                      bool preserveFormants = true,
                                      bool preserveTransients = true) const;

    // Latency in samples for a given quality mode (for host/offline latency compensation).
    static int getProcessingLatencySamples (StretchQuality quality) noexcept
    {
        return quality == StretchQuality::HighQuality ? 2048 : 512;
    }

    static bool isUsingRubberBand() noexcept;

private:
    juce::AudioBuffer<float> processPhaseVocoder (const juce::AudioBuffer<float>& input,
                                                  double sampleRate,
                                                  double timeRatio,
                                                  double pitchSemitones,
                                                  StretchQuality quality,
                                                  bool preserveFormants,
                                                  bool preserveTransients) const;

    static juce::AudioBuffer<float> resampleCubic (const juce::AudioBuffer<float>& input, int targetNumSamples);
};

} // namespace flipdna
