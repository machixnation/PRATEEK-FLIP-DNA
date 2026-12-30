#include "TimeStretchProcessor.h"
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

#if defined (FLIPDNA_HAS_RUBBERBAND) && FLIPDNA_HAS_RUBBERBAND
#include <rubberband/RubberBandStretcher.h>
#endif

namespace flipdna
{

bool TimeStretchProcessor::isUsingRubberBand() noexcept
{
#if defined (FLIPDNA_HAS_RUBBERBAND) && FLIPDNA_HAS_RUBBERBAND
    return true;
#else
    return false;
#endif
}

namespace
{
inline float wrapPhase (float p) noexcept
{
    constexpr float pi = juce::MathConstants<float>::pi;
    constexpr float twoPi = juce::MathConstants<float>::twoPi;
    p = std::fmod (p + pi, twoPi);
    if (p < 0.0f)
        p += twoPi;
    return p - pi;
}

// Compute smooth spectral envelope (formants) in log-magnitude domain using
// a symmetrical moving-average / cepstral smoothing kernel.
void computeSpectralEnvelope (const std::vector<float>& mag, std::vector<float>& envOut, int smoothRadius)
{
    const int n = static_cast<int> (mag.size());
    envOut.resize (static_cast<size_t> (n));
    std::vector<float> logMag (static_cast<size_t> (n));
    for (int i = 0; i < n; ++i)
        logMag[static_cast<size_t> (i)] = std::log (mag[static_cast<size_t> (i)] + 1.0e-6f);

    // Two-pass box filter approximates Gaussian smoothing of the log-spectrum (true formant envelope)
    std::vector<float> tmp (static_cast<size_t> (n));
    auto smoothPass = [&] (const std::vector<float>& src, std::vector<float>& dst)
    {
        for (int i = 0; i < n; ++i)
        {
            const int lo = std::max (0, i - smoothRadius);
            const int hi = std::min (n - 1, i + smoothRadius);
            float sum = 0.0f;
            for (int k = lo; k <= hi; ++k)
                sum += src[static_cast<size_t> (k)];
            dst[static_cast<size_t> (i)] = sum / static_cast<float> (hi - lo + 1);
        }
    };

    smoothPass (logMag, tmp);
    smoothPass (tmp, envOut);
    for (int i = 0; i < n; ++i)
        envOut[static_cast<size_t> (i)] = std::exp (envOut[static_cast<size_t> (i)]);
}

} // namespace

juce::AudioBuffer<float> TimeStretchProcessor::resampleCubic (const juce::AudioBuffer<float>& input, int targetNumSamples)
{
    const int numChannels = input.getNumChannels();
    const int inLen = input.getNumSamples();
    if (numChannels <= 0 || inLen <= 0 || targetNumSamples <= 0)
        return {};
    if (inLen == targetNumSamples)
        return input;

    juce::AudioBuffer<float> out (numChannels, targetNumSamples);
    const double ratio = static_cast<double> (inLen - 1) / static_cast<double> (std::max (1, targetNumSamples - 1));

    for (int ch = 0; ch < numChannels; ++ch)
    {
        const auto* src = input.getReadPointer (ch);
        auto* dst = out.getWritePointer (ch);
        for (int i = 0; i < targetNumSamples; ++i)
        {
            const double pos = static_cast<double> (i) * ratio;
            const int idx = static_cast<int> (std::floor (pos));
            const float f = static_cast<float> (pos - static_cast<double> (idx));

            const float y0 = src[std::clamp (idx - 1, 0, inLen - 1)];
            const float y1 = src[std::clamp (idx,     0, inLen - 1)];
            const float y2 = src[std::clamp (idx + 1, 0, inLen - 1)];
            const float y3 = src[std::clamp (idx + 2, 0, inLen - 1)];

            // Catmull-Rom cubic Hermite interpolation
            const float a0 = -0.5f * y0 + 1.5f * y1 - 1.5f * y2 + 0.5f * y3;
            const float a1 =  1.0f * y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
            const float a2 = -0.5f * y0 + 0.5f * y2;
            const float a3 =  y1;
            dst[i] = ((a0 * f + a1) * f + a2) * f + a3;
        }
    }
    return out;
}

juce::AudioBuffer<float> TimeStretchProcessor::process (const juce::AudioBuffer<float>& input,
                                                        double sampleRate,
                                                        double timeRatio,
                                                        double pitchSemitones,
                                                        StretchQuality quality,
                                                        bool preserveFormants,
                                                        bool preserveTransients) const
{
    const int inSamples = input.getNumSamples();
    const int numChannels = input.getNumChannels();
    if (inSamples <= 0 || numChannels <= 0 || sampleRate <= 0.0)
        return {};

    timeRatio = std::clamp (timeRatio, 0.25, 4.0);
    pitchSemitones = std::clamp (pitchSemitones, -24.0, 24.0);

    // Identity bypass: preserve original sample bit-accurately when no stretch or pitch shift is requested
    if (std::abs (timeRatio - 1.0) < 1.0e-4 && std::abs (pitchSemitones) < 1.0e-3)
        return input;

#if defined (FLIPDNA_HAS_RUBBERBAND) && FLIPDNA_HAS_RUBBERBAND
    {
        using RB = RubberBand::RubberBandStretcher;
        RB::Options opts = RB::OptionProcessOffline
                         | (preserveFormants ? RB::OptionFormantPreserved : RB::OptionFormantShifted)
                         | (preserveTransients ? RB::OptionTransientsCrisp : RB::OptionTransientsSmooth)
                         | (quality == StretchQuality::HighQuality ? RB::OptionEngineFiner : RB::OptionEngineFaster);

        RB stretcher (static_cast<size_t> (sampleRate), static_cast<size_t> (numChannels), opts,
                      timeRatio, std::pow (2.0, pitchSemitones / 12.0));
        stretcher.setExpectedInputDuration (static_cast<size_t> (inSamples));

        std::vector<const float*> inPtrs (static_cast<size_t> (numChannels));
        for (int ch = 0; ch < numChannels; ++ch)
            inPtrs[static_cast<size_t> (ch)] = input.getReadPointer (ch);

        stretcher.study (inPtrs.data(), static_cast<size_t> (inSamples), true);
        stretcher.process (inPtrs.data(), static_cast<size_t> (inSamples), true);

        const int targetLen = std::max (1, static_cast<int> (std::round (static_cast<double> (inSamples) * timeRatio)));
        juce::AudioBuffer<float> output (numChannels, targetLen);
        output.clear();

        int written = 0;
        constexpr int kBlock = 1024;
        juce::AudioBuffer<float> tmp (numChannels, kBlock);
        std::vector<float*> outPtrs (static_cast<size_t> (numChannels));
        for (int ch = 0; ch < numChannels; ++ch)
            outPtrs[static_cast<size_t> (ch)] = tmp.getWritePointer (ch);

        while (stretcher.available() > 0 && written < targetLen)
        {
            const int avail = std::min (kBlock, std::min (stretcher.available(), targetLen - written));
            const size_t got = stretcher.retrieve (outPtrs.data(), static_cast<size_t> (avail));
            if (got == 0)
                break;
            for (int ch = 0; ch < numChannels; ++ch)
                output.copyFrom (ch, written, tmp, ch, 0, static_cast<int> (got));
            written += static_cast<int> (got);
        }
        return output;
    }
#endif

    return processPhaseVocoder (input, sampleRate, timeRatio, pitchSemitones, quality, preserveFormants, preserveTransients);
}

juce::AudioBuffer<float> TimeStretchProcessor::processPhaseVocoder (const juce::AudioBuffer<float>& input,
                                                                    double sampleRate,
                                                                    double timeRatio,
                                                                    double pitchSemitones,
                                                                    StretchQuality quality,
                                                                    bool preserveFormants,
                                                                    bool preserveTransients) const
{
    juce::ignoreUnused (sampleRate);
    const int inSamples = input.getNumSamples();
    const int numChannels = input.getNumChannels();

    // Very short samples: direct time-domain cubic scaling to avoid FFT framing overshoot
    if (inSamples < 512)
    {
        const int targetLen = std::max (1, static_cast<int> (std::round (static_cast<double> (inSamples) * timeRatio)));
        return resampleCubic (input, targetLen);
    }

    const double pitchFactor = std::pow (2.0, pitchSemitones / 12.0);
    // Combined vocoder time stretch factor: stretch by (timeRatio * pitchFactor), then resample by (1 / pitchFactor)
    // Result: duration = inSamples * timeRatio, pitch = pitchFactor (completely independent!)
    const double pvStretch = timeRatio * pitchFactor;
    const int finalTargetSamples = std::max (1, static_cast<int> (std::round (static_cast<double> (inSamples) * timeRatio)));

    const int fftOrder = (quality == StretchQuality::HighQuality && inSamples >= 4096) ? 12
                       : (inSamples >= 2048 ? 11 : 10);
    const int fftSize = 1 << fftOrder;
    const int numBins = fftSize / 2 + 1;
    // 8x overlap (hop = fftSize / 8) gives dramatically cleaner, metallic-free chords & transients!
    const int synHop = fftSize / 8;
    const double anaHopDouble = static_cast<double> (synHop) / pvStretch;

    juce::dsp::FFT fft (fftOrder);

    // Hann window (COLA normalized)
    std::vector<float> window (static_cast<size_t> (fftSize));
    double winSqSum = 0.0;
    for (int i = 0; i < fftSize; ++i)
    {
        const float w = 0.5f * (1.0f - std::cos (juce::MathConstants<float>::twoPi * static_cast<float> (i) / static_cast<float> (fftSize)));
        window[static_cast<size_t> (i)] = w;
        winSqSum += static_cast<double> (w) * static_cast<double> (w);
    }
    const float olaNorm = static_cast<float> (static_cast<double> (synHop) / std::max (1.0e-9, winSqSum));

    const int pvOutSamples = std::max (fftSize, static_cast<int> (std::round (static_cast<double> (inSamples) * pvStretch)));
    const int numFrames = std::max (1, static_cast<int> (std::ceil (static_cast<double> (pvOutSamples) / static_cast<double> (synHop))) + 1);

    juce::AudioBuffer<float> pvOut (numChannels, pvOutSamples + fftSize);
    pvOut.clear();

    const int pad = fftSize / 2;
    const float twoPi = juce::MathConstants<float>::twoPi;
    const int formantSmoothRadius = std::max (6, fftSize / 96);

    std::vector<std::complex<float>> timeIn (static_cast<size_t> (fftSize));
    std::vector<std::complex<float>> freqBuf (static_cast<size_t> (fftSize));
    std::vector<std::complex<float>> timeOut (static_cast<size_t> (fftSize));

    // Per-channel analysis buffers so all channels process in lockstep per frame with IDENTICAL phase rotation!
    std::vector<std::vector<float>> chMag (static_cast<size_t> (numChannels), std::vector<float> (static_cast<size_t> (numBins), 0.0f));
    std::vector<std::vector<float>> chAnaPhase (static_cast<size_t> (numChannels), std::vector<float> (static_cast<size_t> (numBins), 0.0f));

    // Linked-stereo mono reference phase state (guarantees 100% preserved L/R stereo imaging!)
    std::vector<float> monoMag (static_cast<size_t> (numBins), 0.0f);
    std::vector<float> monoAnaPhase (static_cast<size_t> (numBins), 0.0f);
    std::vector<float> prevMonoAnaPhase (static_cast<size_t> (numBins), 0.0f);
    std::vector<float> monoSynPhase (static_cast<size_t> (numBins), 0.0f);
    std::vector<float> newMonoSynPhase (static_cast<size_t> (numBins), 0.0f);
    std::vector<float> deltaPhi (static_cast<size_t> (numBins), 0.0f);
    std::vector<float> envOrig (static_cast<size_t> (numBins), 1.0f);
    std::vector<int> peakBins;
    peakBins.reserve (static_cast<size_t> (numBins / 4));

    // Precompute transient frames from mono mix so L/R stereo image stays phase-coherent!
    std::vector<bool> isTransientFrame (static_cast<size_t> (numFrames), false);
    if (preserveTransients)
    {
        std::vector<float> prevFluxMag (static_cast<size_t> (numBins), 0.0f);
        std::vector<float> fluxHist (static_cast<size_t> (numFrames), 0.0f);
        for (int f = 0; f < numFrames; ++f)
        {
            const int anaPos = static_cast<int> (std::round (static_cast<double> (f) * anaHopDouble));
            for (int i = 0; i < fftSize; ++i)
            {
                const int idx = anaPos + i - pad;
                float s = 0.0f;
                if (idx >= 0 && idx < inSamples)
                {
                    for (int c = 0; c < numChannels; ++c)
                        s += input.getSample (c, idx);
                    s /= static_cast<float> (numChannels);
                }
                timeIn[static_cast<size_t> (i)] = { s * window[static_cast<size_t> (i)], 0.0f };
            }
            fft.perform (timeIn.data(), freqBuf.data(), false);
            float flux = 0.0f;
            float totalMag = 1.0e-5f;
            for (int b = 1; b < numBins; ++b)
            {
                const float m = std::abs (freqBuf[static_cast<size_t> (b)]);
                totalMag += m;
                const float d = m - prevFluxMag[static_cast<size_t> (b)];
                if (d > 0.0f)
                    flux += d;
                prevFluxMag[static_cast<size_t> (b)] = m;
            }
            fluxHist[static_cast<size_t> (f)] = flux / totalMag;
        }
        for (int f = 2; f < numFrames - 1; ++f)
        {
            const float avg = 0.25f * (fluxHist[static_cast<size_t> (f - 2)] + fluxHist[static_cast<size_t> (f - 1)]
                                     + fluxHist[static_cast<size_t> (f)] + fluxHist[static_cast<size_t> (f + 1)]);
            if (fluxHist[static_cast<size_t> (f)] > 0.45f && fluxHist[static_cast<size_t> (f)] > avg * 1.40f)
                isTransientFrame[static_cast<size_t> (f)] = true;
        }
    }

    const float anaHopF = static_cast<float> (anaHopDouble);
    const float synHopF = static_cast<float> (synHop);

    for (int f = 0; f < numFrames; ++f)
    {
        const int anaPos = static_cast<int> (std::round (static_cast<double> (f) * anaHopDouble));
        const int synPos = f * synHop;

        // 1. Analyze every channel & build coherent complex mono reference
        std::fill (monoMag.begin(), monoMag.end(), 0.0f);
        std::vector<std::complex<float>> monoSpec (static_cast<size_t> (numBins), { 0.0f, 0.0f });

        for (int ch = 0; ch < numChannels; ++ch)
        {
            const auto* src = input.getReadPointer (ch);
            for (int i = 0; i < fftSize; ++i)
            {
                const int idx = anaPos + i - pad;
                const float sample = (idx >= 0 && idx < inSamples) ? src[idx] : 0.0f;
                timeIn[static_cast<size_t> (i)] = { sample * window[static_cast<size_t> (i)], 0.0f };
            }
            fft.perform (timeIn.data(), freqBuf.data(), false);

            for (int b = 0; b < numBins; ++b)
            {
                const auto cVal = freqBuf[static_cast<size_t> (b)];
                chMag[static_cast<size_t> (ch)][static_cast<size_t> (b)] = std::abs (cVal);
                chAnaPhase[static_cast<size_t> (ch)][static_cast<size_t> (b)] = std::arg (cVal);
                monoSpec[static_cast<size_t> (b)] += cVal;
            }
        }

        for (int b = 0; b < numBins; ++b)
        {
            monoMag[static_cast<size_t> (b)] = std::abs (monoSpec[static_cast<size_t> (b)]);
            monoAnaPhase[static_cast<size_t> (b)] = std::arg (monoSpec[static_cast<size_t> (b)]);
        }

        // 2. Compute Linked-Stereo Laroche-Dolson Identity Phase Locking ONCE from mono reference
        if (f == 0 || isTransientFrame[static_cast<size_t> (f)])
        {
            for (int b = 0; b < numBins; ++b)
            {
                monoSynPhase[static_cast<size_t> (b)] = monoAnaPhase[static_cast<size_t> (b)];
                deltaPhi[static_cast<size_t> (b)] = 0.0f;
            }
        }
        else
        {
            peakBins.clear();
            for (int b = 2; b < numBins - 2; ++b)
            {
                const float m = monoMag[static_cast<size_t> (b)];
                if (m >= monoMag[static_cast<size_t> (b - 1)] && m >= monoMag[static_cast<size_t> (b + 1)]
                    && m >= monoMag[static_cast<size_t> (b - 2)] && m >= monoMag[static_cast<size_t> (b + 2)])
                {
                    peakBins.push_back (b);
                }
            }

            auto advanceBinPhase = [&] (int b) -> float
            {
                const float expectedAdv = twoPi * static_cast<float> (b) * anaHopF / static_cast<float> (fftSize);
                const float phaseDiff = monoAnaPhase[static_cast<size_t> (b)] - prevMonoAnaPhase[static_cast<size_t> (b)];
                const float dev = wrapPhase (phaseDiff - expectedAdv);
                const float trueFreq = (expectedAdv + dev) / std::max (1.0e-5f, anaHopF);
                return wrapPhase (monoSynPhase[static_cast<size_t> (b)] + trueFreq * synHopF);
            };

            if (peakBins.empty())
            {
                for (int b = 0; b < numBins; ++b)
                    newMonoSynPhase[static_cast<size_t> (b)] = advanceBinPhase (b);
            }
            else
            {
                for (int pk : peakBins)
                    newMonoSynPhase[static_cast<size_t> (pk)] = advanceBinPhase (pk);

                size_t peakCursor = 0;
                for (int b = 0; b < numBins; ++b)
                {
                    while (peakCursor + 1 < peakBins.size()
                           && std::abs (peakBins[peakCursor + 1] - b) <= std::abs (peakBins[peakCursor] - b))
                    {
                        ++peakCursor;
                    }
                    const int nearestPeak = peakBins[peakCursor];
                    if (b != nearestPeak)
                    {
                        const float rotation = newMonoSynPhase[static_cast<size_t> (nearestPeak)] - monoAnaPhase[static_cast<size_t> (nearestPeak)];
                        newMonoSynPhase[static_cast<size_t> (b)] = wrapPhase (monoAnaPhase[static_cast<size_t> (b)] + rotation);
                    }
                }
            }
            monoSynPhase.swap (newMonoSynPhase);

            // Common phase rotation applied identically to L & R -> preserves 100% of inter-channel phase!
            for (int b = 0; b < numBins; ++b)
                deltaPhi[static_cast<size_t> (b)] = wrapPhase (monoSynPhase[static_cast<size_t> (b)] - monoAnaPhase[static_cast<size_t> (b)]);
        }

        prevMonoAnaPhase = monoAnaPhase;

        // 3. Reconstruct each channel using the shared phase rotation (zero hollow stereo phasing!)
        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto& mag = chMag[static_cast<size_t> (ch)];
            const auto& anaPhase = chAnaPhase[static_cast<size_t> (ch)];
            auto* dst = pvOut.getWritePointer (ch);

            if (preserveFormants && std::abs (pitchSemitones) > 0.1)
            {
                computeSpectralEnvelope (mag, envOrig, formantSmoothRadius);
                double origEnergy = 0.0;
                double shapedEnergy = 0.0;
                for (int b = 1; b < numBins - 1; ++b)
                {
                    const float mOrig = mag[static_cast<size_t> (b)];
                    origEnergy += static_cast<double> (mOrig) * static_cast<double> (mOrig);

                    const double targetBin = static_cast<double> (b) * pitchFactor;
                    if (targetBin >= 1.0 && targetBin < static_cast<double> (numBins - 1))
                    {
                        const int b0 = static_cast<int> (std::floor (targetBin));
                        const float frac = static_cast<float> (targetBin - static_cast<double> (b0));
                        const float envAtNewFreq = envOrig[static_cast<size_t> (b0)] * (1.0f - frac)
                                                 + envOrig[static_cast<size_t> (b0 + 1)] * frac;
                        const float ratio = std::clamp (envAtNewFreq / (envOrig[static_cast<size_t> (b)] + 1.0e-5f), 0.35f, 2.8f);
                        mag[static_cast<size_t> (b)] = mOrig * ratio;
                    }
                    const float mNew = mag[static_cast<size_t> (b)];
                    shapedEnergy += static_cast<double> (mNew) * static_cast<double> (mNew);
                }
                if (origEnergy > 1.0e-9 && shapedEnergy > 1.0e-9)
                {
                    const float normGain = static_cast<float> (std::clamp (std::sqrt (origEnergy / shapedEnergy), 0.5, 2.5));
                    for (int b = 1; b < numBins - 1; ++b)
                        mag[static_cast<size_t> (b)] *= normGain;
                }
            }

            const float p0 = anaPhase[0] + deltaPhi[0];
            const float pNyq = anaPhase[static_cast<size_t> (fftSize / 2)] + deltaPhi[static_cast<size_t> (fftSize / 2)];
            freqBuf[0] = { mag[0] * std::cos (p0), 0.0f };
            freqBuf[static_cast<size_t> (fftSize / 2)] = { mag[static_cast<size_t> (fftSize / 2)] * std::cos (pNyq), 0.0f };
            for (int b = 1; b < fftSize / 2; ++b)
            {
                const float ph = anaPhase[static_cast<size_t> (b)] + deltaPhi[static_cast<size_t> (b)];
                const float r = mag[static_cast<size_t> (b)] * std::cos (ph);
                const float im = mag[static_cast<size_t> (b)] * std::sin (ph);
                freqBuf[static_cast<size_t> (b)] = { r, im };
                freqBuf[static_cast<size_t> (fftSize - b)] = { r, -im };
            }

            fft.perform (freqBuf.data(), timeOut.data(), true);

            for (int i = 0; i < fftSize; ++i)
            {
                const int outIdx = synPos + i - pad;
                if (outIdx >= 0 && outIdx < pvOutSamples)
                    dst[outIdx] += timeOut[static_cast<size_t> (i)].real() * window[static_cast<size_t> (i)] * olaNorm;
            }
        }
    }

    // Trim to pvOutSamples and resample to exact finalTargetSamples (completes pitch shift with exact duration preservation)
    juce::AudioBuffer<float> trimmed (numChannels, pvOutSamples);
    for (int ch = 0; ch < numChannels; ++ch)
        trimmed.copyFrom (ch, 0, pvOut, ch, 0, pvOutSamples);

    juce::AudioBuffer<float> finalBuf = resampleCubic (trimmed, finalTargetSamples);

    // Apply micro 2 ms boundary fade to guarantee click-free edges
    const int fadeSamples = std::min (finalTargetSamples / 4, 64);
    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto* p = finalBuf.getWritePointer (ch);
        for (int i = 0; i < fadeSamples; ++i)
        {
            const float g = static_cast<float> (i) / static_cast<float> (std::max (1, fadeSamples));
            p[i] *= g;
            p[finalTargetSamples - 1 - i] *= g;
        }
    }

    return finalBuf;
}

} // namespace flipdna
