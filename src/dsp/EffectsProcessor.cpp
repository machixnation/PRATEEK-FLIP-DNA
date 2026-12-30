#include "EffectsProcessor.h"
#include <algorithm>
#include <cmath>

namespace flipdna
{

float EffectsProcessor::readCubicRing (const std::vector<float>& buf, int writePos, double delaySamples) noexcept
{
    const int size = static_cast<int> (buf.size());
    if (size < 4)
        return 0.0f;

    double rPos = static_cast<double> (writePos) - delaySamples;
    while (rPos < 0.0)
        rPos += static_cast<double> (size);
    while (rPos >= static_cast<double> (size))
        rPos -= static_cast<double> (size);

    const int i1 = static_cast<int> (std::floor (rPos)) % size;
    const int i0 = (i1 - 1 + size) % size;
    const int i2 = (i1 + 1) % size;
    const int i3 = (i1 + 2) % size;
    const float f = static_cast<float> (rPos - std::floor (rPos));

    const float y0 = buf[static_cast<size_t> (i0)];
    const float y1 = buf[static_cast<size_t> (i1)];
    const float y2 = buf[static_cast<size_t> (i2)];
    const float y3 = buf[static_cast<size_t> (i3)];

    // 4-point Catmull-Rom cubic Hermite interpolation (transparent high frequencies!)
    const float a0 = -0.5f * y0 + 1.5f * y1 - 1.5f * y2 + 0.5f * y3;
    const float a1 =  1.0f * y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const float a2 = -0.5f * y0 + 0.5f * y2;
    const float a3 =  y1;
    return ((a0 * f + a1) * f + a2) * f + a3;
}

void EffectsProcessor::prepare (double sr, int blockSize)
{
    sampleRate = sr > 0.0 ? sr : 44100.0;
    maxBlockSize = std::max (1024, blockSize * 2);

    // Parameter smoothers (15 ms standard, 45 ms for analog delay time glide)
    smoothFilterCutoff.reset (sampleRate, 0.015);
    smoothFilterReso.reset (sampleRate, 0.015);
    smoothFilterMix.reset (sampleRate, 0.015);
    smoothTapeMix.reset (sampleRate, 0.015);
    smoothCompMix.reset (sampleRate, 0.015);
    smoothReverbMix.reset (sampleRate, 0.020);
    smoothDelayMix.reset (sampleRate, 0.020);
    smoothDelaySamplesL.reset (sampleRate, 0.045);
    smoothDelaySamplesR.reset (sampleRate, 0.045);
    smoothStereoWidth.reset (sampleRate, 0.015);
    smoothOutputGain.reset (sampleRate, 0.015);

    juce::dsp::ProcessSpec monoSpec { sampleRate, static_cast<juce::uint32> (maxBlockSize), 1 };
    masterFilterL.prepare (monoSpec);
    masterFilterR.prepare (monoSpec);
    dryScratch.setSize (2, maxBlockSize, false, true, true);

    filterOversampling.initProcessing (static_cast<size_t> (maxBlockSize));
    tapeOversampling.initProcessing (static_cast<size_t> (maxBlockSize));

    const int tapeBufSize = std::max (2048, static_cast<int> (std::ceil (sampleRate * 0.08)));
    tapeDelayL.assign (static_cast<size_t> (tapeBufSize), 0.0f);
    tapeDelayR.assign (static_cast<size_t> (tapeBufSize), 0.0f);

    const int maxDelaySamples = std::max (8192, static_cast<int> (std::ceil (sampleRate * 2.5)));
    delayBufL.assign (static_cast<size_t> (maxDelaySamples), 0.0f);
    delayBufR.assign (static_cast<size_t> (maxDelaySamples), 0.0f);

    juce::dsp::ProcessSpec stereoSpec { sampleRate, static_cast<juce::uint32> (maxBlockSize), 2 };
    reverb.prepare (stereoSpec);
    reverbScratch.setSize (2, maxBlockSize, false, true, true);
    revHpL.prepare (monoSpec);
    revHpR.prepare (monoSpec);
    revHpL.setType (juce::dsp::StateVariableTPTFilterType::highpass);
    revHpR.setType (juce::dsp::StateVariableTPTFilterType::highpass);
    revHpL.setCutoffFrequency (220.0f);
    revHpR.setCutoffFrequency (220.0f);
    revHpL.setResonance (0.707f);
    revHpR.setResonance (0.707f);

    preDelaySamples = std::max (64, static_cast<int> (std::round (0.018 * sampleRate))); // 18 ms studio pre-delay
    preDelayL.assign (static_cast<size_t> (preDelaySamples + 16), 0.0f);
    preDelayR.assign (static_cast<size_t> (preDelaySamples + 16), 0.0f);

    limiterLookaheadSamples = std::max (32, static_cast<int> (std::round (0.0015 * sampleRate))); // 1.5 ms lookahead
    limBufL.assign (static_cast<size_t> (limiterLookaheadSamples + 8), 0.0f);
    limBufR.assign (static_cast<size_t> (limiterLookaheadSamples + 8), 0.0f);

    reset();
}

void EffectsProcessor::reset()
{
    smoothFilterCutoff.setCurrentAndTargetValue (18000.0f);
    smoothFilterReso.setCurrentAndTargetValue (0.707f);
    smoothFilterMix.setCurrentAndTargetValue (0.0f);
    smoothTapeMix.setCurrentAndTargetValue (0.0f);
    smoothCompMix.setCurrentAndTargetValue (0.0f);
    smoothReverbMix.setCurrentAndTargetValue (0.0f);
    smoothDelayMix.setCurrentAndTargetValue (0.0f);
    smoothDelaySamplesL.setCurrentAndTargetValue (static_cast<float> (0.5 * sampleRate));
    smoothDelaySamplesR.setCurrentAndTargetValue (static_cast<float> (0.375 * sampleRate));
    smoothStereoWidth.setCurrentAndTargetValue (1.0f);
    smoothOutputGain.setCurrentAndTargetValue (1.0f);
    filterWasActive = false;
    tapeWasActive = false;

    masterFilterL.reset();
    masterFilterR.reset();
    filterOversampling.reset();
    tapeOversampling.reset();

    dcPrevInL = dcPrevOutL = dcPrevInR = dcPrevOutR = 0.0f;
    tapeHeadLpL = tapeHeadLpR = tapeBumpLpL = tapeBumpLpR = 0.0f;
    std::fill (tapeDelayL.begin(), tapeDelayL.end(), 0.0f);
    std::fill (tapeDelayR.begin(), tapeDelayR.end(), 0.0f);
    tapeWritePos = 0;
    wowPhase1 = wowPhase2 = flutterPhase = 0.0;
    tapeHissLpL = tapeHissLpR = 0.0f;

    scHpPrevInL = scHpOutL = scHpPrevInR = scHpOutR = 0.0f;
    compEnv = 0.0f;
    transFastEnv = transSlowEnv = 0.0f;
    lastGainReductionDb.store (0.0f, std::memory_order_relaxed);

    std::fill (delayBufL.begin(), delayBufL.end(), 0.0f);
    std::fill (delayBufR.begin(), delayBufR.end(), 0.0f);
    delayWritePos = 0;
    delayLpL = delayLpR = 0.0f;
    delayHpInL = delayHpOutL = delayHpInR = delayHpOutR = 0.0f;

    reverb.reset();
    revHpL.reset();
    revHpR.reset();
    std::fill (preDelayL.begin(), preDelayL.end(), 0.0f);
    std::fill (preDelayR.begin(), preDelayR.end(), 0.0f);
    preDelayWritePos = 0;
    revLpL = revLpR = 0.0f;

    widthLowLpL = widthLowLpR = 0.0f;
    std::fill (limBufL.begin(), limBufL.end(), 0.0f);
    std::fill (limBufR.begin(), limBufR.end(), 0.0f);
    limWritePos = 0;
    limiterEnv = 1.0f;
}

void EffectsProcessor::snapSmoothersTo (const EffectsParams& params)
{
    const float targetCutoff = std::clamp (params.filterCutoffHz, 30.0f, static_cast<float> (sampleRate * 0.45));
    const float targetReso = std::clamp (params.filterResonance, 0.5f, 6.5f);
    smoothFilterCutoff.setCurrentAndTargetValue (targetCutoff);
    smoothFilterReso.setCurrentAndTargetValue (targetReso);
    smoothFilterMix.setCurrentAndTargetValue (params.filterEnabled ? 1.0f : 0.0f);
    smoothTapeMix.setCurrentAndTargetValue (params.tapeEnabled ? 1.0f : 0.0f);
    smoothCompMix.setCurrentAndTargetValue (params.compEnabled ? 1.0f : 0.0f);
    smoothReverbMix.setCurrentAndTargetValue (params.reverbEnabled ? std::clamp (params.reverbMix, 0.0f, 0.85f) : 0.0f);
    smoothDelayMix.setCurrentAndTargetValue (params.delayEnabled ? std::clamp (params.delayMix, 0.0f, 0.85f) : 0.0f);
    smoothStereoWidth.setCurrentAndTargetValue (std::clamp (params.stereoWidth, 0.0f, 2.0f));
    smoothOutputGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (std::clamp (params.outputGainDb, -24.0f, 12.0f)));

    if (! delayBufL.empty())
    {
        const double bpm = std::clamp (params.hostBpm, 40.0, 240.0);
        const double delaySec = std::clamp ((60.0 / bpm) * static_cast<double> (params.delayDivisionBeats), 0.04, 2.2);
        const int dSize = static_cast<int> (delayBufL.size());
        smoothDelaySamplesL.setCurrentAndTargetValue (std::clamp (static_cast<float> (delaySec * sampleRate), 32.0f, static_cast<float> (dSize - 8)));
        smoothDelaySamplesR.setCurrentAndTargetValue (std::clamp (static_cast<float> (delaySec * 0.75 * sampleRate), 32.0f, static_cast<float> (dSize - 8)));
    }
    filterWasActive = params.filterEnabled;
    tapeWasActive = params.tapeEnabled;
}

void EffectsProcessor::process (juce::AudioBuffer<float>& buffer, const EffectsParams& params)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    if (numSamples <= 0 || numChannels <= 0)
        return;

    auto* chL = buffer.getWritePointer (0);
    auto* chR = numChannels > 1 ? buffer.getWritePointer (1) : buffer.getWritePointer (0);
    const bool isStereo = numChannels > 1;
    const bool canUseScratch = (numSamples <= maxBlockSize);

    // Update smoothed targets
    const float targetCutoff = std::clamp (params.filterCutoffHz, 30.0f, static_cast<float> (sampleRate * 0.45));
    const float targetReso = std::clamp (params.filterResonance, 0.5f, 6.5f);
    smoothFilterCutoff.setTargetValue (targetCutoff);
    smoothFilterReso.setTargetValue (targetReso);
    smoothFilterMix.setTargetValue (params.filterEnabled ? 1.0f : 0.0f);
    smoothTapeMix.setTargetValue (params.tapeEnabled ? 1.0f : 0.0f);
    smoothCompMix.setTargetValue (params.compEnabled ? 1.0f : 0.0f);
    smoothReverbMix.setTargetValue (params.reverbEnabled ? std::clamp (params.reverbMix, 0.0f, 0.85f) : 0.0f);
    smoothDelayMix.setTargetValue (params.delayEnabled ? std::clamp (params.delayMix, 0.0f, 0.85f) : 0.0f);
    smoothStereoWidth.setTargetValue (std::clamp (params.stereoWidth, 0.0f, 2.0f));
    smoothOutputGain.setTargetValue (juce::Decibels::decibelsToGain (std::clamp (params.outputGainDb, -24.0f, 12.0f)));

    // =========================================================================
    // 1. MASTER TPT SVF FILTER (Per-Sample Smoothed Cutoff/Reso + 2x Oversampled Drive)
    // =========================================================================
    if (params.filterEnabled || smoothFilterMix.isSmoothing())
    {
        if (! filterWasActive)
        {
            masterFilterL.reset();
            masterFilterR.reset();
            filterOversampling.reset();
            filterWasActive = true;
        }

        auto fType = juce::dsp::StateVariableTPTFilterType::lowpass;
        if (params.filterMode == FilterMode::HighPass)
            fType = juce::dsp::StateVariableTPTFilterType::highpass;
        else if (params.filterMode == FilterMode::BandPass)
            fType = juce::dsp::StateVariableTPTFilterType::bandpass;
        masterFilterL.setType (fType);
        masterFilterR.setType (fType);

        if (canUseScratch)
        {
            dryScratch.copyFrom (0, 0, buffer, 0, 0, numSamples);
            if (isStereo) dryScratch.copyFrom (1, 0, buffer, 1, 0, numSamples);
        }

        for (int i = 0; i < numSamples; ++i)
        {
            const float cut = smoothFilterCutoff.getNextValue();
            const float res = smoothFilterReso.getNextValue();
            masterFilterL.setCutoffFrequency (cut);
            masterFilterR.setCutoffFrequency (cut);
            masterFilterL.setResonance (res);
            masterFilterR.setResonance (res);

            chL[i] = masterFilterL.processSample (0, chL[i]);
            if (isStereo) chR[i] = masterFilterR.processSample (0, chR[i]);
        }

        // 2x Oversampled analog filter drive (dedicated oversampler -> zero cross-stage state jump!)
        const float driveAmt = std::clamp (params.filterDrive, 0.0f, 1.0f);
        if (driveAmt > 0.008f && isStereo && canUseScratch)
        {
            juce::dsp::AudioBlock<float> block (buffer);
            auto osBlock = filterOversampling.processSamplesUp (block);
            const size_t osLen = osBlock.getNumSamples();
            const float driveGain = 1.0f + driveAmt * 3.0f;
            const float driveNorm = 1.0f / std::tanh (driveGain);
            for (size_t ch = 0; ch < osBlock.getNumChannels(); ++ch)
            {
                auto* p = osBlock.getChannelPointer (ch);
                for (size_t i = 0; i < osLen; ++i)
                    p[i] = std::tanh (p[i] * driveGain) * driveNorm;
            }
            filterOversampling.processSamplesDown (block);
        }

        // Click-free smooth bypass crossfade
        if (canUseScratch)
        {
            const auto* dryL = dryScratch.getReadPointer (0);
            const auto* dryR = dryScratch.getReadPointer (isStereo ? 1 : 0);
            for (int i = 0; i < numSamples; ++i)
            {
                const float wet = smoothFilterMix.getNextValue();
                chL[i] = dryL[i] * (1.0f - wet) + chL[i] * wet;
                if (isStereo) chR[i] = dryR[i] * (1.0f - wet) + chR[i] * wet;
            }
        }
    }
    else
    {
        filterWasActive = false;
        smoothFilterCutoff.skip (numSamples);
        smoothFilterReso.skip (numSamples);
        smoothFilterMix.skip (numSamples);
    }

    // =========================================================================
    // 2. ANALOG TAPE (2x Oversampled Asymmetric Saturation + DC Blocker
    //                 + Warm Head Bump / HF Softness + Cubic Dual-Drift Wow/Flutter)
    // =========================================================================
    const int tSize = static_cast<int> (tapeDelayL.size());
    if (params.tapeEnabled || smoothTapeMix.isSmoothing())
    {
        if (! tapeWasActive)
        {
            tapeOversampling.reset();
            dcPrevInL = dcPrevOutL = dcPrevInR = dcPrevOutR = 0.0f;
            tapeHeadLpL = tapeHeadLpR = tapeBumpLpL = tapeBumpLpR = 0.0f;
            tapeWasActive = true;
        }

        if (canUseScratch)
        {
            dryScratch.copyFrom (0, 0, buffer, 0, 0, numSamples);
            if (isStereo) dryScratch.copyFrom (1, 0, buffer, 1, 0, numSamples);
        }

        // 2a. 2x Oversampled asymmetric magnetic tape hysteresis saturation
        const float sat = std::clamp (params.tapeSaturation, 0.0f, 1.0f);
        if (sat > 0.005f && isStereo && canUseScratch)
        {
            juce::dsp::AudioBlock<float> block (buffer);
            auto osBlock = tapeOversampling.processSamplesUp (block);
            const size_t osLen = osBlock.getNumSamples();
            const float drive = 1.0f + sat * 2.4f;
            const float bias = sat * 0.045f; // Warm 2nd-harmonic magnetic bias
            const float biasOffset = std::tanh (bias);
            const float norm = 1.0f / std::tanh (drive);
            const float satBlend = std::clamp (sat * 0.72f, 0.0f, 0.85f);

            for (size_t ch = 0; ch < osBlock.getNumChannels(); ++ch)
            {
                auto* p = osBlock.getChannelPointer (ch);
                for (size_t i = 0; i < osLen; ++i)
                {
                    const float x = p[i];
                    const float y = (std::tanh (x * drive + bias) - biasOffset) * norm;
                    p[i] = x * (1.0f - satBlend) + y * satBlend;
                }
            }
            tapeOversampling.processSamplesDown (block);
        }

        // 2b. DC Blocker (15 Hz) + Analog Tape Head EQ (subtle 90 Hz head bump & 14.5 kHz HF softness)
        //     + 4-point Cubic Interpolated Dual-Drift Wow/Flutter + Pink Hiss
        const float dcR = static_cast<float> (1.0 - (juce::MathConstants<double>::twoPi * 15.0 / sampleRate));
        const float bumpCoeff = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 90.0f / static_cast<float> (sampleRate));
        const float hfCutoff = std::clamp (17500.0f - sat * 4500.0f, 9500.0f, static_cast<float> (sampleRate * 0.44));
        const float hfCoeff = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * hfCutoff / static_cast<float> (sampleRate));
        const float bumpGain = sat * 0.14f; // Subtle +1.1 dB analog low-end head warmth at full sat

        const float wow = std::clamp (params.tapeWow, 0.0f, 1.0f);
        const float flutter = std::clamp (params.tapeFlutter, 0.0f, 1.0f);
        const float noiseAmt = std::clamp (params.tapeNoise, 0.0f, 1.0f);

        const double wowInc1 = juce::MathConstants<double>::twoPi * 0.57 / sampleRate;
        const double wowInc2 = juce::MathConstants<double>::twoPi * 0.93 / sampleRate; // Irrational dual-LFO organic drift
        const double flutInc = juce::MathConstants<double>::twoPi * 6.3 / sampleRate;
        const double baseDelay = 0.006 * sampleRate; // 6 ms center
        const double wowDepth = wow * 0.0032 * sampleRate;
        const double flutDepth = flutter * 0.00048 * sampleRate;
        const bool applyMod = (wow > 0.004f || flutter > 0.004f) && tSize > 64;
        const float hissLpCoeff = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 3200.0f / static_cast<float> (sampleRate));

        for (int i = 0; i < numSamples; ++i)
        {
            const float mix = smoothTapeMix.getNextValue();
            const float dryL = canUseScratch ? dryScratch.getSample (0, i) : chL[i];
            const float dryR = canUseScratch ? dryScratch.getSample (isStereo ? 1 : 0, i) : (isStereo ? chR[i] : dryL);

            // DC blocker removes any residual offset from asymmetric saturation
            const float inL = chL[i];
            const float inR = isStereo ? chR[i] : inL;
            float l = inL - dcPrevInL + dcR * dcPrevOutL;
            float r = inR - dcPrevInR + dcR * dcPrevOutR;
            dcPrevInL = inL; dcPrevOutL = l;
            dcPrevInR = inR; dcPrevOutR = r;

            // Tape head warmth (90 Hz head bump + gentle HF smoothing)
            tapeBumpLpL += bumpCoeff * (l - tapeBumpLpL);
            tapeBumpLpR += bumpCoeff * (r - tapeBumpLpR);
            l += tapeBumpLpL * bumpGain;
            r += tapeBumpLpR * bumpGain;

            tapeHeadLpL += hfCoeff * (l - tapeHeadLpL);
            tapeHeadLpR += hfCoeff * (r - tapeHeadLpR);
            l = tapeHeadLpL;
            r = tapeHeadLpR;

            // Write crossfaded dry->tape into the ring buffer so there is NEVER a seam
            // when tape toggles on/off live (even 6 ms later when readCubicRing crosses this index!)
            if (tSize > 64)
            {
                const float toRingL = dryL * (1.0f - mix) + l * mix;
                const float toRingR = dryR * (1.0f - mix) + r * mix;
                tapeDelayL[static_cast<size_t> (tapeWritePos)] = toRingL;
                tapeDelayR[static_cast<size_t> (tapeWritePos)] = toRingR;

                if (applyMod)
                {
                    const double mod = (0.68 * std::sin (wowPhase1) + 0.32 * std::sin (wowPhase2)) * wowDepth
                                     + std::sin (flutterPhase) * flutDepth;
                    l = readCubicRing (tapeDelayL, tapeWritePos, baseDelay + mod);
                    r = readCubicRing (tapeDelayR, tapeWritePos, baseDelay + mod + 0.00012 * sampleRate * wow);
                }
                tapeWritePos = (tapeWritePos + 1) % tSize;
            }

            wowPhase1 += wowInc1; if (wowPhase1 > juce::MathConstants<double>::twoPi) wowPhase1 -= juce::MathConstants<double>::twoPi;
            wowPhase2 += wowInc2; if (wowPhase2 > juce::MathConstants<double>::twoPi) wowPhase2 -= juce::MathConstants<double>::twoPi;
            flutterPhase += flutInc; if (flutterPhase > juce::MathConstants<double>::twoPi) flutterPhase -= juce::MathConstants<double>::twoPi;

            if (noiseAmt > 0.002f)
            {
                noiseRng = noiseRng * 1664525u + 1013904223u;
                const float nL = static_cast<float> (static_cast<int32_t> (noiseRng)) / 2147483648.0f;
                noiseRng = noiseRng * 1664525u + 1013904223u;
                const float nR = static_cast<float> (static_cast<int32_t> (noiseRng)) / 2147483648.0f;
                tapeHissLpL += hissLpCoeff * (nL - tapeHissLpL);
                tapeHissLpR += hissLpCoeff * (nR - tapeHissLpR);
                const float hissGain = noiseAmt * 0.0045f; // Subtle -47 dBFS floor at max
                l += tapeHissLpL * hissGain;
                r += tapeHissLpR * hissGain;
            }

            if (canUseScratch && mix < 0.999f)
            {
                l = dryL * (1.0f - mix) + l * mix;
                if (isStereo) r = dryR * (1.0f - mix) + r * mix;
            }

            chL[i] = l;
            if (isStereo) chR[i] = r;
        }
    }
    else
    {
        tapeWasActive = false;
        smoothTapeMix.skip (numSamples);
        // Keep 6 ms tape ring continuously fed with live audio while bypassed -> zero seam on re-enable!
        if (tSize > 64)
        {
            for (int i = 0; i < numSamples; ++i)
            {
                tapeDelayL[static_cast<size_t> (tapeWritePos)] = chL[i];
                tapeDelayR[static_cast<size_t> (tapeWritePos)] = isStereo ? chR[i] : chL[i];
                tapeWritePos = (tapeWritePos + 1) % tSize;
            }
        }
    }

    // =========================================================================
    // 3. DYNAMICS (Transient Shaper + SSL-Style 100 Hz Sidechain-HPF Bus Compressor)
    // =========================================================================
    const bool useTransient = std::abs (params.transientAttack) > 0.01f || std::abs (params.transientSustain) > 0.01f;
    if (useTransient)
    {
        const float fastAtt = std::exp (-1.0f / static_cast<float> (0.002 * sampleRate));
        const float fastRel = std::exp (-1.0f / static_cast<float> (0.025 * sampleRate));
        const float slowAtt = std::exp (-1.0f / static_cast<float> (0.032 * sampleRate));
        const float slowRel = std::exp (-1.0f / static_cast<float> (0.220 * sampleRate));

        for (int i = 0; i < numSamples; ++i)
        {
            const float det = std::max (std::abs (chL[i]), std::abs (chR[i]));
            transFastEnv = (det > transFastEnv) ? (fastAtt * transFastEnv + (1.0f - fastAtt) * det)
                                                : (fastRel * transFastEnv + (1.0f - fastRel) * det);
            transSlowEnv = (det > transSlowEnv) ? (slowAtt * transSlowEnv + (1.0f - slowAtt) * det)
                                                : (slowRel * transSlowEnv + (1.0f - slowRel) * det);

            const float diff = transFastEnv - transSlowEnv;
            float gainDb = 0.0f;
            if (diff > 0.0f)
                gainDb += params.transientAttack * std::min (1.0f, diff * 9.0f) * 6.0f;
            else
                gainDb += params.transientSustain * std::min (1.0f, -diff * 9.0f) * 6.0f;

            const float g = juce::Decibels::decibelsToGain (std::clamp (gainDb, -9.0f, 9.0f));
            chL[i] *= g;
            if (isStereo) chR[i] *= g;
        }
    }

    if (params.compEnabled || smoothCompMix.isSmoothing())
    {
        const float threshDb = std::clamp (params.compThresholdDb, -40.0f, 0.0f);
        const float ratio = std::clamp (params.compRatio, 1.0f, 12.0f);
        const float attCoeff = std::exp (-1.0f / static_cast<float> (std::max (0.001, params.compAttackMs * 0.001) * sampleRate));
        const float relCoeff = std::exp (-1.0f / static_cast<float> (std::max (0.015, params.compReleaseMs * 0.001) * sampleRate));
        // 100 Hz sidechain HPF prevents sub-bass kicks from pumping the midrange/highs!
        const float scHpR = static_cast<float> (std::exp (-juce::MathConstants<double>::twoPi * 100.0 / sampleRate));
        const float makeupGain = juce::Decibels::decibelsToGain (std::clamp ((-threshDb) * (1.0f - 1.0f / ratio) * 0.20f, 0.0f, 4.5f));
        float maxGrDb = 0.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            const float inL = chL[i];
            const float inR = isStereo ? chR[i] : inL;

            scHpOutL = scHpR * (scHpOutL + inL - scHpPrevInL);
            scHpOutR = scHpR * (scHpOutR + inR - scHpPrevInR);
            scHpPrevInL = inL;
            scHpPrevInR = inR;

            // Hybrid RMS/peak stereo-linked detector
            const float det = std::sqrt (0.5f * (scHpOutL * scHpOutL + scHpOutR * scHpOutR) + 1.0e-12f);
            compEnv = (det > compEnv) ? (attCoeff * compEnv + (1.0f - attCoeff) * det)
                                      : (relCoeff * compEnv + (1.0f - relCoeff) * det);

            const float envDb = compEnv > 1.0e-6f ? 20.0f * std::log10 (compEnv) : -120.0f;
            float grDb = 0.0f;
            constexpr float knee = 5.0f; // Smooth musical 5 dB soft knee
            if (envDb > threshDb - knee * 0.5f)
            {
                if (envDb < threshDb + knee * 0.5f)
                {
                    const float x = envDb - (threshDb - knee * 0.5f);
                    grDb = -((1.0f - 1.0f / ratio) * (x * x) / (2.0f * knee));
                }
                else
                {
                    grDb = -(envDb - threshDb) * (1.0f - 1.0f / ratio);
                }
            }

            if (-grDb > maxGrDb)
                maxGrDb = -grDb;

            const float cMix = smoothCompMix.getNextValue();
            const float compGain = juce::Decibels::decibelsToGain (grDb) * makeupGain;
            const float g = 1.0f + (compGain - 1.0f) * cMix;
            chL[i] *= g;
            if (isStereo) chR[i] *= g;
        }
        lastGainReductionDb.store (params.compEnabled ? maxGrDb : 0.0f, std::memory_order_relaxed);
    }
    else
    {
        smoothCompMix.skip (numSamples);
        lastGainReductionDb.store (0.0f, std::memory_order_relaxed);
    }

    // =========================================================================
    // 4. ANALOG TEMPO-SYNCED PING-PONG DELAY
    //    (Smoothed Fractional Cubic Read + SR-Independent 180 Hz HP / 4.5 kHz LP + Soft Clip Feedback)
    // =========================================================================
    if (! delayBufL.empty())
    {
        const double bpm = std::clamp (params.hostBpm, 40.0, 240.0);
        const double delaySec = std::clamp ((60.0 / bpm) * static_cast<double> (params.delayDivisionBeats), 0.04, 2.2);
        const int dSize = static_cast<int> (delayBufL.size());
        const float targetDelL = std::clamp (static_cast<float> (delaySec * sampleRate), 32.0f, static_cast<float> (dSize - 8));
        const float targetDelR = std::clamp (static_cast<float> (delaySec * 0.75 * sampleRate), 32.0f, static_cast<float> (dSize - 8));
        smoothDelaySamplesL.setTargetValue (targetDelL);
        smoothDelaySamplesR.setTargetValue (targetDelR);

        if (params.delayEnabled || smoothDelayMix.isSmoothing())
        {
            const float fb = std::clamp (params.delayFeedback, 0.0f, 0.80f);
            const float lpCoeff = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 4500.0f / static_cast<float> (sampleRate));
            const float hpR = static_cast<float> (std::exp (-juce::MathConstants<double>::twoPi * 180.0 / sampleRate));

            for (int i = 0; i < numSamples; ++i)
            {
                const float dL = smoothDelaySamplesL.getNextValue();
                const float dR = smoothDelaySamplesR.getNextValue();
                const float wet = smoothDelayMix.getNextValue();

                const float tapL = readCubicRing (delayBufL, delayWritePos, static_cast<double> (dL));
                const float tapR = readCubicRing (delayBufR, delayWritePos, static_cast<double> (dR));

                // Sample-rate-independent band-limited analog feedback (180 Hz HP + 4.5 kHz LP + soft sat)
                delayHpOutL = hpR * (delayHpOutL + tapL - delayHpInL); delayHpInL = tapL;
                delayHpOutR = hpR * (delayHpOutR + tapR - delayHpInR); delayHpInR = tapR;
                delayLpL += lpCoeff * (delayHpOutL - delayLpL);
                delayLpR += lpCoeff * (delayHpOutR - delayLpR);

                const float fbL = std::tanh (delayLpL * 1.15f) * fb;
                const float fbR = std::tanh (delayLpR * 1.15f) * fb;

                const float inL = chL[i];
                const float inR = isStereo ? chR[i] : inL;

                // Cross-coupled stereo ping-pong
                delayBufL[static_cast<size_t> (delayWritePos)] = inL + fbR;
                delayBufR[static_cast<size_t> (delayWritePos)] = inR + fbL;

                chL[i] = inL + delayLpL * wet;
                if (isStereo) chR[i] = inR + delayLpR * wet;

                delayWritePos = (delayWritePos + 1) % dSize;
            }
        }
        else
        {
            smoothDelaySamplesL.setCurrentAndTargetValue (targetDelL);
            smoothDelaySamplesR.setCurrentAndTargetValue (targetDelR);
            smoothDelayMix.skip (numSamples);
        }
    }

    // =========================================================================
    // 5. PRE-DELAYED ABBEY-ROAD FILTERED STEREO REVERB (True Unity-Gain Parallel Send)
    //    18 ms Pre-Delay + 220 Hz 2nd-Order TPT Wet High-Pass + 8.5 kHz Wet Low-Pass
    // =========================================================================
    const int pdSize = static_cast<int> (preDelayL.size());
    if ((params.reverbEnabled || smoothReverbMix.isSmoothing()) && isStereo && numSamples <= reverbScratch.getNumSamples() && pdSize > preDelaySamples)
    {
        auto* sendL = reverbScratch.getWritePointer (0);
        auto* sendR = reverbScratch.getWritePointer (1);

        // Feed 18 ms pre-delay ring into reverb send so attack transients punch cleanly first
        for (int i = 0; i < numSamples; ++i)
        {
            preDelayL[static_cast<size_t> (preDelayWritePos)] = chL[i];
            preDelayR[static_cast<size_t> (preDelayWritePos)] = chR[i];
            const int rIdx = (preDelayWritePos - preDelaySamples + pdSize) % pdSize;
            sendL[i] = preDelayL[static_cast<size_t> (rIdx)];
            sendR[i] = preDelayR[static_cast<size_t> (rIdx)];
            preDelayWritePos = (preDelayWritePos + 1) % pdSize;
        }

        juce::dsp::Reverb::Parameters rp;
        rp.roomSize = std::clamp (params.reverbSize, 0.05f, 0.92f);
        rp.damping = std::clamp (params.reverbDamping, 0.15f, 0.95f);
        rp.wetLevel = 0.34f; // Compensated for JUCE Freeverb's internal 3.0x wetScaleFactor
        rp.dryLevel = 0.0f;  // Exact 0.0 dB dry remains untouched in main buffer
        rp.width = 0.92f;
        rp.freezeMode = 0.0f;
        reverb.setParameters (rp);

        juce::dsp::AudioBlock<float> wetBlock (reverbScratch.getArrayOfWritePointers(), 2, static_cast<size_t> (numSamples));
        juce::dsp::ProcessContextReplacing<float> ctx (wetBlock);
        reverb.process (ctx);

        // Abbey Road Reverb EQ: 2nd-order 220 Hz TPT HPF (eliminates bass mud) + 8.5 kHz LPF (silky air)
        const float lpCoeff = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 8500.0f / static_cast<float> (sampleRate));

        for (int i = 0; i < numSamples; ++i)
        {
            const float hpL = revHpL.processSample (0, sendL[i]);
            const float hpR = revHpR.processSample (0, sendR[i]);
            revLpL += lpCoeff * (hpL - revLpL);
            revLpR += lpCoeff * (hpR - revLpR);

            const float mix = smoothReverbMix.getNextValue();
            const float dryGain = 1.0f - mix * 0.18f;
            chL[i] = chL[i] * dryGain + revLpL * mix;
            chR[i] = chR[i] * dryGain + revLpR * mix;
        }
    }
    else
    {
        smoothReverbMix.skip (numSamples);
        if (isStereo && pdSize > preDelaySamples)
        {
            for (int i = 0; i < numSamples; ++i)
            {
                preDelayL[static_cast<size_t> (preDelayWritePos)] = chL[i];
                preDelayR[static_cast<size_t> (preDelayWritePos)] = chR[i];
                preDelayWritePos = (preDelayWritePos + 1) % pdSize;
            }
        }
    }

    // =========================================================================
    // 6. BASS-SAFE (< 120 Hz) MID/SIDE STEREO WIDTH + OUTPUT GAIN
    //    + CONSTANT-LATENCY 1.5 ms LOOKAHEAD MASTERING LIMITER
    // =========================================================================
    const float bassSplitCoeff = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 120.0f / static_cast<float> (sampleRate));
    const float ceiling = 0.966f; // -0.3 dBFS studio ceiling
    const float limAttCoeff = std::exp (-1.0f / static_cast<float> (std::max (1.0, 0.0008 * sampleRate)));
    const float limRelCoeff = std::exp (-1.0f / static_cast<float> (0.055 * sampleRate));
    const int limSize = static_cast<int> (limBufL.size());

    for (int i = 0; i < numSamples; ++i)
    {
        const float outGain = smoothOutputGain.getNextValue();
        const float width = smoothStereoWidth.getNextValue();

        float l = chL[i] * outGain;
        float r = (isStereo ? chR[i] : chL[i]) * outGain;

        // Always track 120 Hz crossover state -> zero cold-start transient when automating stereo width!
        if (isStereo)
        {
            widthLowLpL += bassSplitCoeff * (l - widthLowLpL);
            widthLowLpR += bassSplitCoeff * (r - widthLowLpR);
            if (std::abs (width - 1.0f) > 0.004f)
            {
                const float hiL = l - widthLowLpL;
                const float hiR = r - widthLowLpR;
                const float hiMid = 0.5f * (hiL + hiR);
                const float hiSide = 0.5f * (hiL - hiR) * width;
                // Below 120 Hz, keep mono if width < 1.0, otherwise keep tight natural stereo <= 1.0
                const float lowWidth = std::min (1.0f, width);
                const float loMid = 0.5f * (widthLowLpL + widthLowLpR);
                const float loSide = 0.5f * (widthLowLpL - widthLowLpR) * lowWidth;
                l = (loMid + loSide) + (hiMid + hiSide);
                r = (loMid - loSide) + (hiMid - hiSide);
            }
        }

        // Constant-latency lookahead ring preserves DAW PDC alignment & click-free limiter bypass!
        if (limSize > limiterLookaheadSamples)
        {
            limBufL[static_cast<size_t> (limWritePos)] = l;
            limBufR[static_cast<size_t> (limWritePos)] = r;

            const float pk = std::max (std::abs (l), std::abs (r));
            const float targetGain = (params.limiterEnabled && pk > ceiling) ? (ceiling / pk) : 1.0f;
            if (targetGain < limiterEnv)
                limiterEnv = limAttCoeff * limiterEnv + (1.0f - limAttCoeff) * targetGain;
            else
                limiterEnv = limRelCoeff * limiterEnv + (1.0f - limRelCoeff) * targetGain;

            const int rIdx = (limWritePos - limiterLookaheadSamples + limSize) % limSize;
            float outL = limBufL[static_cast<size_t> (rIdx)] * limiterEnv;
            float outR = limBufR[static_cast<size_t> (rIdx)] * limiterEnv;

            if (params.limiterEnabled)
            {
                // Soft-knee safety ceiling catches any rare inter-sample peak transparently
                if (std::abs (outL) > ceiling) outL = ceiling * std::tanh (outL / ceiling);
                if (std::abs (outR) > ceiling) outR = ceiling * std::tanh (outR / ceiling);
            }

            l = outL;
            r = outR;
            limWritePos = (limWritePos + 1) % limSize;
        }

        chL[i] = l;
        if (isStereo) chR[i] = r;
    }
}

} // namespace flipdna
