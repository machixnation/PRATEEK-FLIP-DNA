#pragma once

#include "../core/Types.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <vector>

namespace flipdna
{

struct EffectsParams
{
    // Master Filter
    bool filterEnabled = false;
    FilterMode filterMode = FilterMode::LowPass;
    float filterCutoffHz = 18000.0f;
    float filterResonance = 0.707f;
    float filterDrive = 0.0f; // [0..1]

    // Tape Character
    bool tapeEnabled = true;
    float tapeSaturation = 0.22f; // [0..1]
    float tapeWow = 0.12f;        // [0..1]
    float tapeFlutter = 0.08f;    // [0..1]
    float tapeNoise = 0.02f;      // [0..1]

    // Dynamics (Compressor + Transient Shaper + Lookahead Limiter)
    bool compEnabled = true;
    float compThresholdDb = -14.0f;
    float compRatio = 3.0f;
    float compAttackMs = 12.0f;
    float compReleaseMs = 110.0f;
    float transientAttack = 0.0f;  // [-1..+1]
    float transientSustain = 0.0f; // [-1..+1]
    bool limiterEnabled = true;

    // Space (Pre-Delayed Abbey-Road Filtered Reverb + Analog Tempo Delay + Bass-Safe Stereo Width)
    bool reverbEnabled = false;
    float reverbMix = 0.18f;      // [0..1]
    float reverbSize = 0.45f;     // [0..1]
    float reverbDamping = 0.55f;  // [0..1]

    bool delayEnabled = false;
    float delayMix = 0.18f;       // [0..1]
    float delayFeedback = 0.32f;  // [0..0.85]
    float delayDivisionBeats = 0.75f; // Dotted 8th default
    double hostBpm = 90.0;

    float stereoWidth = 1.0f;     // 0 = mono, 1 = normal, 1.8 = wide (bass-safe < 120 Hz)
    float outputGainDb = 0.0f;    // -24..+12 dB
};

// Mastering-grade real-time effects chain:
// 1. Master TPT SVF Filter with smoothed cutoff/reso + 2x-oversampled soft drive
// 2. Analog Tape: 2x-oversampled asymmetric saturation + DC blocker + warm head bump/HF roll-off
//    + 4-point cubic-interpolated dual-drift Wow/Flutter + pink tape hiss
// 3. Dynamics: Dual-envelope Transient Shaper + SSL-style 100 Hz Sidechain-HPF Bus Compressor
// 4. Space: Fractional smoothed-time cubic-interpolated Analog Ping-Pong Delay (180Hz HP / 4.5kHz LP feedback)
//    + 18 ms Pre-Delayed Abbey-Road Filtered (180Hz HP / 8.5kHz LP) Unity-Gain Stereo Reverb
// 5. Mastering Output: Bass-Safe (>120 Hz) Mid/Side Stereo Width + 1.5 ms Lookahead Transparent Limiter (-0.3 dBFS)
class EffectsProcessor
{
public:
    EffectsProcessor() = default;

    void prepare (double sampleRate, int maxBlockSize);
    void reset();
    void snapSmoothersTo (const EffectsParams& params);

    void process (juce::AudioBuffer<float>& buffer, const EffectsParams& params);

    float getCompressorGainReductionDb() const noexcept { return lastGainReductionDb.load (std::memory_order_relaxed); }
    int getLatencySamples() const noexcept { return limiterLookaheadSamples; }

private:
    static float readCubicRing (const std::vector<float>& buf, int writePos, double delaySamples) noexcept;

    double sampleRate = 44100.0;
    int maxBlockSize = 1024;

    // Smoothed parameters (eliminates zipper noise & bypass clicks)
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> smoothFilterCutoff;
    juce::SmoothedValue<float> smoothFilterReso;
    juce::SmoothedValue<float> smoothFilterMix;
    juce::SmoothedValue<float> smoothTapeMix;
    juce::SmoothedValue<float> smoothCompMix;
    juce::SmoothedValue<float> smoothReverbMix;
    juce::SmoothedValue<float> smoothDelayMix;
    juce::SmoothedValue<float> smoothDelaySamplesL;
    juce::SmoothedValue<float> smoothDelaySamplesR;
    juce::SmoothedValue<float> smoothStereoWidth;
    juce::SmoothedValue<float> smoothOutputGain;

    bool filterWasActive = false;
    bool tapeWasActive = false;

    // 1. Master Filter + dedicated 2x Oversampling for Filter Drive
    juce::dsp::StateVariableTPTFilter<float> masterFilterL;
    juce::dsp::StateVariableTPTFilter<float> masterFilterR;
    juce::dsp::Oversampling<float> filterOversampling { 2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true };
    juce::AudioBuffer<float> dryScratch;

    // 2. Tape Character + dedicated 2x Oversampling for Asymmetric Tape Saturation
    juce::dsp::Oversampling<float> tapeOversampling { 2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true };
    float dcPrevInL = 0.0f, dcPrevOutL = 0.0f;
    float dcPrevInR = 0.0f, dcPrevOutR = 0.0f;
    float tapeHeadLpL = 0.0f, tapeHeadLpR = 0.0f;
    float tapeBumpLpL = 0.0f, tapeBumpLpR = 0.0f;
    std::vector<float> tapeDelayL;
    std::vector<float> tapeDelayR;
    int tapeWritePos = 0;
    double wowPhase1 = 0.0;
    double wowPhase2 = 0.0;
    double flutterPhase = 0.0;
    uint32_t noiseRng = 0x51A7F319u;
    float tapeHissLpL = 0.0f;
    float tapeHissLpR = 0.0f;

    // 3. Dynamics (Transient Shaper + 100 Hz Sidechain-HPF Bus Compressor)
    float scHpPrevInL = 0.0f, scHpOutL = 0.0f;
    float scHpPrevInR = 0.0f, scHpOutR = 0.0f;
    float compEnv = 0.0f;
    float transFastEnv = 0.0f;
    float transSlowEnv = 0.0f;
    std::atomic<float> lastGainReductionDb { 0.0f };

    // 4. Analog Ping-Pong Delay (SR-independent 180 Hz HP + 4.5 kHz LP feedback)
    std::vector<float> delayBufL;
    std::vector<float> delayBufR;
    int delayWritePos = 0;
    float delayLpL = 0.0f, delayLpR = 0.0f;
    float delayHpInL = 0.0f, delayHpOutL = 0.0f;
    float delayHpInR = 0.0f, delayHpOutR = 0.0f;

    // 5. Pre-Delayed Abbey-Road Filtered Stereo Reverb (2nd-order 220 Hz TPT HPF + 8.5 kHz LPF)
    juce::dsp::Reverb reverb;
    juce::AudioBuffer<float> reverbScratch;
    juce::dsp::StateVariableTPTFilter<float> revHpL;
    juce::dsp::StateVariableTPTFilter<float> revHpR;
    std::vector<float> preDelayL;
    std::vector<float> preDelayR;
    int preDelayWritePos = 0;
    int preDelaySamples = 794; // ~18 ms
    float revLpL = 0.0f, revLpR = 0.0f;

    // 6. Bass-Safe (< 120 Hz) M/S Crossover + 1.5 ms Lookahead Mastering Limiter
    float widthLowLpL = 0.0f, widthLowLpR = 0.0f;
    std::vector<float> limBufL;
    std::vector<float> limBufR;
    int limWritePos = 0;
    int limiterLookaheadSamples = 66; // ~1.5 ms @ 44.1 kHz
    float limiterEnv = 1.0f;
};

} // namespace flipdna
