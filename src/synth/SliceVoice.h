#pragma once

#include "../core/SampleData.h"
#include "../core/Slice.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

namespace flipdna
{

struct VoiceTriggerParams
{
    int sliceIndex = 0;
    int midiNote = kBaseMidiNote;
    float velocity = 0.85f;
    float eventPitchOffsetSemitones = 0.0f;
    float eventFilterCutoffMod = 1.0f;
    float eventPanOffset = 0.0f;
    bool eventReverseOverride = false;
    float globalPitchSemitones = 0.0f;
    bool autoFadeEnabled = true;
    float globalAttackScale = 1.0f;
    float globalReleaseScale = 1.0f;
};

class SliceVoice
{
public:
    SliceVoice() = default;

    void prepare (double sampleRate);
    void reset();

    void start (const SampleData& sample,
                const Slice& slice,
                const VoiceTriggerParams& params,
                uint64_t ageCounter,
                const ProcessedSliceAudio* warpedMaster = nullptr);

    void noteOff();
    void chokeQuick();

    bool isActive() const noexcept { return active; }
    bool isReleasing() const noexcept { return releasing; }
    int getSliceIndex() const noexcept { return sliceIndex; }
    int getMidiNote() const noexcept { return midiNote; }
    int getChokeGroup() const noexcept { return chokeGroup; }
    uint64_t getStartAge() const noexcept { return startAge; }

    // Normalized playback progress within the slice [0..1] for UI playhead visualization.
    float getNormalizedPosition() const noexcept;
    int getCurrentSamplePosition() const noexcept;

    // Adds this voice's stereo output into outL / outR for numSamples frames (zero allocations).
    void render (float* outL,
                 float* outR,
                 int numSamples,
                 float pitchBendSemitones,
                 float modWheel01);

private:
    static float sampleCubic (const float* data, int numSamples, double pos) noexcept;

    double hostSampleRate = 44100.0;
    bool active = false;
    bool releasing = false;
    bool quickChoking = false;
    float quickChokeGain = 1.0f;
    float quickChokeStep = 0.01f;

    int sliceIndex = -1;
    int midiNote = -1;
    int chokeGroup = 0;
    uint64_t startAge = 0;

    // Pointers to audio data (valid for current audio snapshot)
    const float* bufL = nullptr;
    const float* bufR = nullptr;
    int bufTotalSamples = 0;
    int segStart = 0;
    int segEnd = 0;
    int origSliceStart = 0;
    int origSliceEnd = 0;
    double sourceSampleRate = 44100.0;

    double playPos = 0.0;       // Relative to segStart..segEnd
    double baseIncrement = 1.0; // Base playback rate (sampleRate ratio * pitch delta)
    int playDir = 1;            // +1 forward, -1 backward
    PlaybackDirection directionMode = PlaybackDirection::Forward;
    bool loopEnabled = false;
    bool autoFade = true;
    int autoFadeSamples = 128;

    float velocityGain = 1.0f;
    float panLeft = 0.7071f;
    float panRight = 0.7071f;

    float baseCutoffHz = 18000.0f;
    float smoothCutoffHz = 18000.0f;
    float filterResonance = 0.707f;
    FilterMode filterMode = FilterMode::LowPass;

    // Anti-click voice stealing residual
    float lastOutL = 0.0f;
    float lastOutR = 0.0f;
    float declickL = 0.0f;
    float declickR = 0.0f;
    float declickDecay = 0.94f;

    juce::ADSR adsr;
    juce::dsp::StateVariableTPTFilter<float> filterL;
    juce::dsp::StateVariableTPTFilter<float> filterR;
};

} // namespace flipdna
