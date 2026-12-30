#include "TransientDetector.h"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace flipdna
{

namespace
{
float computeMedian (std::vector<float>& scratch)
{
    if (scratch.empty())
        return 0.0f;
    const size_t mid = scratch.size() / 2;
    std::nth_element (scratch.begin(), scratch.begin() + static_cast<ptrdiff_t> (mid), scratch.end());
    return scratch[mid];
}
} // namespace

TransientAnalysisOutput TransientDetector::analyze (const juce::AudioBuffer<float>& buffer,
                                                    double sampleRate,
                                                    float sensitivity,
                                                    const std::atomic<bool>* cancelFlag) const
{
    TransientAnalysisOutput out;
    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    if (numSamples <= 0 || numChannels <= 0 || sampleRate <= 0.0)
    {
        out.isMostlySilent = true;
        return out;
    }

    // Downmix to mono & compute peak, RMS, and silence boundaries
    std::vector<float> mono (static_cast<size_t> (numSamples), 0.0f);
    double sumSq = 0.0;
    float peak = 0.0f;
    const float silenceThresh = 0.0025f; // ~ -52 dBFS
    int firstNonSilent = numSamples;
    int lastNonSilent = 0;

    for (int i = 0; i < numSamples; ++i)
    {
        float s = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch)
            s += buffer.getSample (ch, i);
        s /= static_cast<float> (numChannels);
        mono[static_cast<size_t> (i)] = s;
        const float a = std::abs (s);
        if (a > peak)
            peak = a;
        sumSq += static_cast<double> (s) * static_cast<double> (s);
        if (a >= silenceThresh)
        {
            if (i < firstNonSilent)
                firstNonSilent = i;
            lastNonSilent = i;
        }
    }

    out.peakAmplitude = peak;
    const double rms = std::sqrt (sumSq / static_cast<double> (numSamples));
    out.integratedLoudnessDb = rms > 1.0e-9 ? 20.0 * std::log10 (rms) : -96.0;
    out.isMostlySilent = (peak < silenceThresh || rms < 1.0e-4);
    out.firstNonSilentSample = out.isMostlySilent ? 0 : firstNonSilent;
    out.lastNonSilentSample = out.isMostlySilent ? 0 : lastNonSilent;

    if (out.isMostlySilent)
        return out;

    // STFT parameters: 1024 FFT, 256 hop (5.8 ms at 44.1 kHz)
    constexpr int kFftOrder = 10;
    constexpr int kFftSize = 1 << kFftOrder;
    constexpr int kHopSize = 256;
    constexpr int kNumBins = kFftSize / 2 + 1;
    out.hopSize = kHopSize;

    const int numFrames = std::max (1, (numSamples - 1) / kHopSize + 1);
    juce::dsp::FFT fft (kFftOrder);

    // Precompute Hann window
    std::vector<float> window (kFftSize);
    for (int i = 0; i < kFftSize; ++i)
        window[static_cast<size_t> (i)] = 0.5f * (1.0f - std::cos (juce::MathConstants<float>::twoPi * static_cast<float> (i) / static_cast<float> (kFftSize)));

    std::vector<float> fftBuf (static_cast<size_t> (kFftSize * 2), 0.0f);
    std::vector<float> prevLogMag (kNumBins, 0.0f);
    std::vector<float> curLogMag (kNumBins, 0.0f);

    out.onsetEnvelope.assign (static_cast<size_t> (numFrames), 0.0f);
    out.rmsEnvelope.assign (static_cast<size_t> (numFrames), 0.0f);

    // Downsampled spectrogram for HPSS (64 coarse frequency bands to keep memory/CPU tight even on long files)
    constexpr int kHpssBands = 64;
    const int hpssStride = std::max (1, numFrames / 2000); // cap HPSS frames at ~2000
    const int hpssFrames = (numFrames + hpssStride - 1) / hpssStride;
    std::vector<float> hpssSpec (static_cast<size_t> (hpssFrames * kHpssBands), 0.0f);

    for (int f = 0; f < numFrames; ++f)
    {
        if (cancelFlag != nullptr && (f & 63) == 0 && cancelFlag->load (std::memory_order_relaxed))
            return out;

        const int start = f * kHopSize;
        double frameSq = 0.0;
        std::fill (fftBuf.begin(), fftBuf.end(), 0.0f);
        for (int i = 0; i < kFftSize; ++i)
        {
            const int idx = start + i - kFftSize / 2;
            const float sample = (idx >= 0 && idx < numSamples) ? mono[static_cast<size_t> (idx)] : 0.0f;
            fftBuf[static_cast<size_t> (i)] = sample * window[static_cast<size_t> (i)];
            if (i >= kFftSize / 2 - kHopSize / 2 && i < kFftSize / 2 + kHopSize / 2)
                frameSq += static_cast<double> (sample) * static_cast<double> (sample);
        }
        out.rmsEnvelope[static_cast<size_t> (f)] = static_cast<float> (std::sqrt (frameSq / static_cast<double> (kHopSize)));

        fft.performFrequencyOnlyForwardTransform (fftBuf.data());

        // Spectral flux (log-compressed magnitude) + High-Frequency Content weighting
        float flux = 0.0f;
        float hfcFlux = 0.0f;
        const bool storeHpss = (f % hpssStride == 0) && (f / hpssStride < hpssFrames);
        const int hFrame = f / hpssStride;

        for (int b = 1; b < kNumBins; ++b)
        {
            const float mag = fftBuf[static_cast<size_t> (b)];
            const float lm = std::log1p (10.0f * mag);
            curLogMag[static_cast<size_t> (b)] = lm;
            const float diff = lm - prevLogMag[static_cast<size_t> (b)];
            if (diff > 0.0f)
            {
                flux += diff;
                const float freqWeight = static_cast<float> (b) / static_cast<float> (kNumBins);
                hfcFlux += diff * (0.4f + 1.6f * freqWeight);
            }

            if (storeHpss)
            {
                const int band = std::min (kHpssBands - 1, (b * kHpssBands) / kNumBins);
                hpssSpec[static_cast<size_t> (hFrame * kHpssBands + band)] += mag;
            }
        }

        prevLogMag.swap (curLogMag);
        out.onsetEnvelope[static_cast<size_t> (f)] = (f == 0) ? 0.0f : (0.65f * flux + 0.35f * hfcFlux);
    }

    // Harmonic vs Percussive Separation (Fitzgerald median filtering on coarse spectrogram)
    double totalHarmonicEnergy = 0.0;
    double totalPercussiveEnergy = 0.0;
    std::vector<float> framePercussiveness (static_cast<size_t> (hpssFrames), 0.5f);
    std::vector<float> scratch;
    scratch.reserve (15);

    for (int f = 0; f < hpssFrames; ++f)
    {
        double fHarm = 0.0;
        double fPerc = 0.0;
        for (int b = 0; b < kHpssBands; ++b)
        {
            // Horizontal median (across time -> harmonic)
            scratch.clear();
            for (int dt = -4; dt <= 4; ++dt)
            {
                const int tf = std::clamp (f + dt, 0, hpssFrames - 1);
                scratch.push_back (hpssSpec[static_cast<size_t> (tf * kHpssBands + b)]);
            }
            const float hMed = computeMedian (scratch);

            // Vertical median (across frequency -> percussive)
            scratch.clear();
            for (int db = -4; db <= 4; ++db)
            {
                const int tb = std::clamp (b + db, 0, kHpssBands - 1);
                scratch.push_back (hpssSpec[static_cast<size_t> (f * kHpssBands + tb)]);
            }
            const float pMed = computeMedian (scratch);

            const float h2 = hMed * hMed;
            const float p2 = pMed * pMed;
            fHarm += h2;
            fPerc += p2;
        }
        totalHarmonicEnergy += fHarm;
        totalPercussiveEnergy += fPerc;
        const double denom = fHarm + fPerc + 1.0e-12;
        framePercussiveness[static_cast<size_t> (f)] = static_cast<float> (fPerc / denom);
    }
    out.harmonicRatio = static_cast<float> (totalHarmonicEnergy / (totalHarmonicEnergy + totalPercussiveEnergy + 1.0e-12));

    // Normalize onset envelope
    float maxOdf = 0.0f;
    for (float v : out.onsetEnvelope)
        maxOdf = std::max (maxOdf, v);
    if (maxOdf > 1.0e-9f)
    {
        for (float& v : out.onsetEnvelope)
            v /= maxOdf;
    }

    // Adaptive local-median + local-mean peak picking
    const float sens = std::clamp (sensitivity, 0.05f, 0.98f);
    const float delta = 0.24f - 0.19f * sens; // higher sensitivity -> lower threshold offset
    const float multiplier = 1.65f - 0.65f * sens;
    const int minDistFrames = std::max (2, static_cast<int> (std::round ((0.065 * sampleRate) / static_cast<double> (kHopSize))));
    const int halfWin = 8;

    int lastPeakFrame = -minDistFrames;
    std::vector<float> winScratch;
    winScratch.reserve (static_cast<size_t> (halfWin * 2 + 1));

    for (int f = 1; f < numFrames - 1; ++f)
    {
        const float cur = out.onsetEnvelope[static_cast<size_t> (f)];
        if (cur <= out.onsetEnvelope[static_cast<size_t> (f - 1)] || cur < out.onsetEnvelope[static_cast<size_t> (f + 1)])
            continue;
        if (f - lastPeakFrame < minDistFrames)
            continue;

        // Ignore silent regions
        if (out.rmsEnvelope[static_cast<size_t> (f)] < silenceThresh * 0.65f)
            continue;

        winScratch.clear();
        const int wStart = std::max (0, f - halfWin);
        const int wEnd = std::min (numFrames - 1, f + halfWin);
        for (int w = wStart; w <= wEnd; ++w)
            winScratch.push_back (out.onsetEnvelope[static_cast<size_t> (w)]);

        const float localMed = computeMedian (winScratch);
        const float thresh = localMed * multiplier + delta;

        if (cur >= thresh)
        {
            // Refine sample index slightly backwards to catch the true attack zero-crossing/rise
            int sampleIdx = std::clamp (f * kHopSize, 0, numSamples - 1);
            const int lookBack = std::min (sampleIdx, kHopSize);
            int refinedIdx = sampleIdx;
            const float peakLocal = std::max (0.005f, out.rmsEnvelope[static_cast<size_t> (f)]);
            for (int k = sampleIdx - lookBack; k <= sampleIdx; ++k)
            {
                if (std::abs (mono[static_cast<size_t> (k)]) >= peakLocal * 0.25f)
                {
                    refinedIdx = k;
                    break;
                }
            }

            const int hIdx = std::clamp (f / hpssStride, 0, hpssFrames - 1);
            OnsetMarker marker;
            marker.sampleIndex = refinedIdx;
            marker.strength = std::clamp (cur, 0.0f, 1.0f);
            marker.percussiveness = framePercussiveness[static_cast<size_t> (hIdx)];
            out.transients.push_back (marker);
            lastPeakFrame = f;
        }
    }

    // Ensure the very first non-silent attack is always represented if no transient near start
    if (out.transients.empty() || out.transients.front().sampleIndex > out.firstNonSilentSample + static_cast<int> (0.08 * sampleRate))
    {
        OnsetMarker first;
        first.sampleIndex = out.firstNonSilentSample;
        first.strength = 0.85f;
        first.percussiveness = 1.0f - out.harmonicRatio;
        out.transients.insert (out.transients.begin(), first);
    }

    return out;
}

} // namespace flipdna
