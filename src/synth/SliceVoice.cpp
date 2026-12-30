#include "SliceVoice.h"
#include <algorithm>
#include <cmath>

namespace flipdna
{

void SliceVoice::prepare (double sampleRate)
{
    hostSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    declickDecay = std::exp (-1.0f / static_cast<float> (std::max (8.0, 0.002 * hostSampleRate)));
    adsr.setSampleRate (hostSampleRate);

    juce::dsp::ProcessSpec spec;
    spec.sampleRate = hostSampleRate;
    spec.maximumBlockSize = 2048;
    spec.numChannels = 1;
    filterL.prepare (spec);
    filterR.prepare (spec);
    filterL.reset();
    filterR.reset();
}

void SliceVoice::reset()
{
    active = false;
    releasing = false;
    quickChoking = false;
    quickChokeGain = 1.0f;
    lastOutL = 0.0f;
    lastOutR = 0.0f;
    declickL = 0.0f;
    declickR = 0.0f;
    sliceIndex = -1;
    midiNote = -1;
    bufL = nullptr;
    bufR = nullptr;
    adsr.reset();
    filterL.reset();
    filterR.reset();
}

void SliceVoice::start (const SampleData& sample,
                        const Slice& slice,
                        const VoiceTriggerParams& params,
                        uint64_t ageCounter,
                        const ProcessedSliceAudio* warpedMaster)
{
    if (sample.isEmpty() || slice.getLengthSamples() <= 0)
    {
        active = false;
        return;
    }

    // Capture residual output if stealing an active voice to eliminate step clicks
    if (active)
    {
        declickL = lastOutL;
        declickR = lastOutR;
    }
    else
    {
        declickL = 0.0f;
        declickR = 0.0f;
    }
    lastOutL = 0.0f;
    lastOutR = 0.0f;

    sliceIndex = params.sliceIndex;
    midiNote = params.midiNote;
    chokeGroup = slice.chokeGroup;
    startAge = ageCounter;

    // Direction handling (resolved before setting segment bounds so Forward enables real MPC play-through!)
    const bool reversed = slice.reverse || (slice.direction == PlaybackDirection::Reverse) || params.eventReverseOverride;
    directionMode = (slice.direction == PlaybackDirection::PingPong && ! params.eventReverseOverride)
                  ? PlaybackDirection::PingPong
                  : (reversed ? PlaybackDirection::Reverse : PlaybackDirection::Forward);
    loopEnabled = slice.loop;

    const bool mpcPlayThrough = (directionMode == PlaybackDirection::Forward && ! loopEnabled);

    // Choose audio source:
    // 1. Per-slice custom processedAudio (when slice has individual pitch/stretch override)
    // 2. Continuous whole-sample warpedMasterAudio (when Host BPM Sync or Global Pitch is active)
    // 3. Untouched bit-accurate raw sample buffer
    double residualPitchSemitones = static_cast<double> (params.eventPitchOffsetSemitones);
    const int rawTotalSamples = sample.getNumSamples();

    if (slice.processedAudio != nullptr && slice.processedAudio->buffer.getNumSamples() > 0)
    {
        const auto& pBuf = slice.processedAudio->buffer;
        bufL = pBuf.getReadPointer (0);
        bufR = pBuf.getReadPointer (pBuf.getNumChannels() > 1 ? 1 : 0);
        bufTotalSamples = pBuf.getNumSamples();
        segStart = 0;
        segEnd = bufTotalSamples;
        origSliceStart = slice.startSample;
        origSliceEnd = slice.endSample;
        sourceSampleRate = slice.processedAudio->sampleRate;
        const double bakedPitch = static_cast<double> (slice.processedAudio->pitchSemitones);
        const double desiredPitch = static_cast<double> (params.globalPitchSemitones + slice.pitchSemitones + params.eventPitchOffsetSemitones);
        residualPitchSemitones = desiredPitch - bakedPitch;
    }
    else if (warpedMaster != nullptr && warpedMaster->buffer.getNumSamples() > 0 && rawTotalSamples > 0)
    {
        const auto& wBuf = warpedMaster->buffer;
        bufL = wBuf.getReadPointer (0);
        bufR = wBuf.getReadPointer (wBuf.getNumChannels() > 1 ? 1 : 0);
        bufTotalSamples = wBuf.getNumSamples();
        const double scale = static_cast<double> (bufTotalSamples) / static_cast<double> (rawTotalSamples);
        const int scaledStart = std::clamp (static_cast<int> (std::round (static_cast<double> (slice.startSample) * scale)), 0, std::max (0, bufTotalSamples - 1));
        const int scaledEnd = std::clamp (static_cast<int> (std::round (static_cast<double> (slice.endSample) * scale)), scaledStart + 1, bufTotalSamples);

        segStart = scaledStart;
        // Real MPC / Serato Sample Play-Through: play continuously forward until the next chop chokes it!
        segEnd = mpcPlayThrough ? bufTotalSamples : scaledEnd;
        origSliceStart = slice.startSample;
        origSliceEnd = mpcPlayThrough ? rawTotalSamples : slice.endSample;
        sourceSampleRate = warpedMaster->sampleRate;

        const double bakedPitch = static_cast<double> (warpedMaster->pitchSemitones);
        const double desiredPitch = static_cast<double> (params.globalPitchSemitones + slice.pitchSemitones + params.eventPitchOffsetSemitones);
        residualPitchSemitones = desiredPitch - bakedPitch;
    }
    else
    {
        bufL = sample.buffer.getReadPointer (0);
        bufR = sample.buffer.getReadPointer (sample.getNumChannels() > 1 ? 1 : 0);
        bufTotalSamples = rawTotalSamples;
        segStart = std::clamp (slice.startSample, 0, std::max (0, bufTotalSamples - 1));
        // Real MPC / Serato Sample Play-Through: play continuously forward until the next chop chokes it!
        segEnd = mpcPlayThrough ? bufTotalSamples : std::clamp (slice.endSample, segStart + 1, bufTotalSamples);
        origSliceStart = segStart;
        origSliceEnd = segEnd;
        sourceSampleRate = sample.sampleRate;
        residualPitchSemitones = static_cast<double> (params.globalPitchSemitones + slice.pitchSemitones + params.eventPitchOffsetSemitones);
    }

    const double srRatio = sourceSampleRate / std::max (1.0, hostSampleRate);
    baseIncrement = srRatio * std::pow (2.0, std::clamp (residualPitchSemitones, -24.0, 24.0) / 12.0);

    if (directionMode == PlaybackDirection::Reverse)
    {
        playPos = static_cast<double> (segEnd - 1);
        playDir = -1;
    }
    else
    {
        playPos = static_cast<double> (segStart);
        playDir = 1;
    }

    // Crisp 2.0 ms MPC anti-click auto-fade (keeps drum/piano attacks razor sharp!)
    autoFade = params.autoFadeEnabled;
    const int segLen = std::max (1, segEnd - segStart);
    autoFadeSamples = std::min (segLen / 4, std::max (16, static_cast<int> (0.0020 * sourceSampleRate)));

    // Gain & equal-power pan
    const float sliceGain = juce::Decibels::decibelsToGain (std::clamp (slice.gainDb, -36.0f, 12.0f));
    const float vel = std::clamp (params.velocity, 0.05f, 1.0f);
    velocityGain = sliceGain * (0.25f + 0.75f * vel * vel);

    const float totalPan = std::clamp (slice.pan + params.eventPanOffset, -1.0f, 1.0f);
    const float panAngle = (totalPan + 1.0f) * 0.25f * juce::MathConstants<float>::pi;
    panLeft = std::cos (panAngle);
    panRight = std::sin (panAngle);

    // Per-slice ADSR
    juce::ADSR::Parameters ap;
    ap.attack = std::clamp ((slice.attackMs * params.globalAttackScale) * 0.001f, 0.001f, 2.0f);
    ap.decay = std::clamp (slice.decayMs * 0.001f, 0.005f, 5.0f);
    ap.sustain = std::clamp (slice.sustain, 0.0f, 1.0f);
    ap.release = std::clamp ((slice.releaseMs * params.globalReleaseScale) * 0.001f, 0.004f, 4.0f);
    adsr.setSampleRate (hostSampleRate);
    adsr.setParameters (ap);
    adsr.reset();
    adsr.noteOn();

    // Per-slice SVF filter
    filterMode = slice.filterMode;
    baseCutoffHz = std::clamp (slice.filterCutoffHz * std::clamp (params.eventFilterCutoffMod, 0.08f, 1.0f), 40.0f, 20000.0f);
    smoothCutoffHz = baseCutoffHz;
    filterResonance = std::clamp (slice.filterResonance, 0.5f, 8.0f);

    auto juceMode = juce::dsp::StateVariableTPTFilterType::lowpass;
    if (filterMode == FilterMode::HighPass)
        juceMode = juce::dsp::StateVariableTPTFilterType::highpass;
    else if (filterMode == FilterMode::BandPass)
        juceMode = juce::dsp::StateVariableTPTFilterType::bandpass;

    filterL.setType (juceMode);
    filterR.setType (juceMode);
    filterL.setResonance (filterResonance);
    filterR.setResonance (filterResonance);
    filterL.setCutoffFrequency (std::min (baseCutoffHz, static_cast<float> (hostSampleRate * 0.45)));
    filterR.setCutoffFrequency (std::min (baseCutoffHz, static_cast<float> (hostSampleRate * 0.45)));
    filterL.reset();
    filterR.reset();

    active = true;
    releasing = false;
    quickChoking = false;
    quickChokeGain = 1.0f;
    // Silky 6 ms MPC choke crossfade glues adjacent chops together seamlessly!
    quickChokeStep = 1.0f / static_cast<float> (std::max (24, static_cast<int> (0.006 * hostSampleRate)));
}

void SliceVoice::noteOff()
{
    if (! active)
        return;
    releasing = true;
    adsr.noteOff();
}

void SliceVoice::chokeQuick()
{
    if (! active)
        return;
    releasing = true;
    quickChoking = true;
}

float SliceVoice::getNormalizedPosition() const noexcept
{
    if (! active || segEnd <= segStart)
        return 0.0f;
    return static_cast<float> (std::clamp ((playPos - static_cast<double> (segStart)) / static_cast<double> (segEnd - segStart), 0.0, 1.0));
}

int SliceVoice::getCurrentSamplePosition() const noexcept
{
    if (! active)
        return 0;
    const float norm = getNormalizedPosition();
    return origSliceStart + static_cast<int> (std::round (norm * static_cast<float> (std::max (0, origSliceEnd - origSliceStart))));
}

float SliceVoice::sampleCubic (const float* data, int numSamples, double pos) noexcept
{
    const int idx = static_cast<int> (std::floor (pos));
    const float f = static_cast<float> (pos - static_cast<double> (idx));
    const float y0 = data[std::clamp (idx - 1, 0, numSamples - 1)];
    const float y1 = data[std::clamp (idx,     0, numSamples - 1)];
    const float y2 = data[std::clamp (idx + 1, 0, numSamples - 1)];
    const float y3 = data[std::clamp (idx + 2, 0, numSamples - 1)];

    const float a0 = -0.5f * y0 + 1.5f * y1 - 1.5f * y2 + 0.5f * y3;
    const float a1 =  1.0f * y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const float a2 = -0.5f * y0 + 0.5f * y2;
    const float a3 =  y1;
    return ((a0 * f + a1) * f + a2) * f + a3;
}

void SliceVoice::render (float* outL,
                         float* outR,
                         int numSamples,
                         float pitchBendSemitones,
                         float modWheel01)
{
    if (! active || bufL == nullptr || bufR == nullptr || segEnd <= segStart)
        return;

    const double bendMult = std::abs (pitchBendSemitones) > 1.0e-4f
                          ? std::pow (2.0, static_cast<double> (pitchBendSemitones) / 12.0)
                          : 1.0;
    const double step = baseIncrement * bendMult;

    // Mod wheel gently sweeps filter cutoff downward for expressive live performance
    const float modFactor = 1.0f - 0.65f * std::clamp (modWheel01, 0.0f, 1.0f);
    const float effCutoff = std::clamp (baseCutoffHz * modFactor, 45.0f, static_cast<float> (hostSampleRate * 0.45));
    const bool useFilter = (filterMode != FilterMode::LowPass) || (effCutoff < 17500.0f) || (smoothCutoffHz < 17500.0f) || (filterResonance > 0.85f);
    const float cutSmoothCoeff = 1.0f - std::exp (-1.0f / static_cast<float> (std::max (1.0, 0.008 * hostSampleRate)));

    const double dStart = static_cast<double> (segStart);
    const double dEnd = static_cast<double> (segEnd - 1);
    const double dFade = static_cast<double> (std::max (1, autoFadeSamples));

    for (int i = 0; i < numSamples; ++i)
    {
        const float env = adsr.getNextSample();
        if (! adsr.isActive())
        {
            active = false;
            return;
        }

        if (quickChoking)
        {
            quickChokeGain -= quickChokeStep;
            if (quickChokeGain <= 0.0f)
            {
                active = false;
                return;
            }
        }

        if (playPos < dStart || playPos > dEnd)
        {
            if (directionMode == PlaybackDirection::PingPong)
            {
                if (playPos > dEnd)
                {
                    playPos = dEnd - (playPos - dEnd);
                    playDir = -1;
                }
                else
                {
                    if (! loopEnabled)
                    {
                        active = false;
                        return;
                    }
                    playPos = dStart + (dStart - playPos);
                    playDir = 1;
                }
            }
            else if (loopEnabled)
            {
                if (playDir > 0)
                    playPos = dStart + std::fmod (playPos - dStart, std::max (1.0, dEnd - dStart));
                else
                    playPos = dEnd - std::fmod (dEnd - playPos, std::max (1.0, dEnd - dStart));
            }
            else
            {
                active = false;
                return;
            }
        }

        const double clampedPos = std::clamp (playPos, dStart, dEnd);
        float sL = sampleCubic (bufL, bufTotalSamples, clampedPos);
        float sR = sampleCubic (bufR, bufTotalSamples, clampedPos);

        // Click-free auto-fade at segment boundaries
        if (autoFade)
        {
            const double distStart = clampedPos - dStart;
            const double distEnd = dEnd - clampedPos;
            float fadeGain = 1.0f;
            if (distStart < dFade)
                fadeGain *= 0.5f * (1.0f - std::cos (juce::MathConstants<float>::pi * static_cast<float> (distStart / dFade)));
            if (distEnd < dFade)
                fadeGain *= 0.5f * (1.0f - std::cos (juce::MathConstants<float>::pi * static_cast<float> (distEnd / dFade)));
            sL *= fadeGain;
            sR *= fadeGain;
        }

        if (useFilter)
        {
            smoothCutoffHz += cutSmoothCoeff * (effCutoff - smoothCutoffHz);
            filterL.setCutoffFrequency (smoothCutoffHz);
            filterR.setCutoffFrequency (smoothCutoffHz);
            sL = filterL.processSample (0, sL);
            sR = filterR.processSample (0, sR);
        }

        const float chokeAmp = quickChoking
                             ? (0.5f * (1.0f - std::cos (juce::MathConstants<float>::pi * std::clamp (quickChokeGain, 0.0f, 1.0f))))
                             : 1.0f;
        const float g = env * velocityGain * chokeAmp;
        const float sampleOutL = sL * g * panLeft + declickL;
        const float sampleOutR = sR * g * panRight + declickR;
        declickL *= declickDecay;
        declickR *= declickDecay;
        lastOutL = sampleOutL;
        lastOutR = sampleOutR;

        outL[i] += sampleOutL;
        outR[i] += sampleOutR;

        playPos += step * static_cast<double> (playDir);
    }
}

} // namespace flipdna
