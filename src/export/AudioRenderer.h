#pragma once

#include "../core/SampleData.h"
#include "../core/Slice.h"
#include "../core/Pattern.h"
#include "../dsp/EffectsProcessor.h"
#include "../dsp/PitchShiftProcessor.h"
#include <juce_audio_formats/juce_audio_formats.h>

namespace flipdna
{

struct AudioExportOptions
{
    double sampleRate = 44100.0;
    ExportBitDepth bitDepth = ExportBitDepth::Bits24;
    double renderBpm = 0.0;         // 0 = use pattern BPM
    double tailSeconds = 1.5;       // Extra reverb/delay decay tail
    bool includeTail = true;
    bool normalize = false;         // Peak normalize to -0.5 dBFS
    bool highQualityStretch = true; // Use HighQuality phase vocoder offline
    bool preserveFormants = true;
    float globalPitchSemitones = 0.0f;
    double globalTimeStretchRatio = 1.0;
    bool autoFadeEnabled = true;
    int maxVoices = 16;
    bool polyphonic = true;
};

// Offline sample-accurate audio renderer replicating the exact VoiceManager + EffectsProcessor DSP chain.
class AudioRenderer
{
public:
    AudioRenderer() = default;

    // Renders the complete FlipPattern arrangement to a stereo buffer.
    juce::AudioBuffer<float> renderPattern (const SampleData& sample,
                                            const SliceBank& slices,
                                            const FlipPattern& pattern,
                                            const EffectsParams& fxParams,
                                            const AudioExportOptions& options) const;

    // Renders a single individual slice (with its pitch, stretch, reverse, envelope, filter, and optional FX).
    juce::AudioBuffer<float> renderSingleSlice (const SampleData& sample,
                                                const Slice& slice,
                                                const EffectsParams& fxParams,
                                                const AudioExportOptions& options,
                                                bool applyEffects = true) const;

    // Writes a stereo buffer to WAV (16-bit PCM, 24-bit PCM, or 32-bit IEEE float).
    static bool writeWavFile (const juce::AudioBuffer<float>& buffer,
                              double sampleRate,
                              ExportBitDepth bitDepth,
                              const juce::File& targetFile);

private:
    static void applyPeakNormalization (juce::AudioBuffer<float>& buffer, float targetPeakLinear = 0.944f);
};

} // namespace flipdna
