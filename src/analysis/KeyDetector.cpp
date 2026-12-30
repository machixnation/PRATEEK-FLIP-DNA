#include "KeyDetector.h"
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <cmath>
#include <numeric>
#include <vector>

namespace flipdna
{

namespace
{
// Temperley / Krumhansl-Kessler blended perceptual key profiles (normalized)
constexpr std::array<double, 12> kMajorProfile {
    6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88
};

constexpr std::array<double, 12> kMinorProfile {
    6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17
};

double pearsonCorrelation (const std::array<double, 12>& chroma,
                           const std::array<double, 12>& profile,
                           int rootShift)
{
    double meanC = 0.0, meanP = 0.0;
    for (int i = 0; i < 12; ++i)
    {
        meanC += chroma[static_cast<size_t> (i)];
        meanP += profile[static_cast<size_t> (i)];
    }
    meanC /= 12.0;
    meanP /= 12.0;

    double num = 0.0, denC = 0.0, denP = 0.0;
    for (int i = 0; i < 12; ++i)
    {
        const double dc = chroma[static_cast<size_t> ((i + rootShift) % 12)] - meanC;
        const double dp = profile[static_cast<size_t> (i)] - meanP;
        num += dc * dp;
        denC += dc * dc;
        denP += dp * dp;
    }
    const double den = std::sqrt (denC * denP);
    return den > 1.0e-12 ? (num / den) : 0.0;
}

} // namespace

KeyAnalysisOutput KeyDetector::analyze (const juce::AudioBuffer<float>& buffer,
                                        double sampleRate,
                                        const std::atomic<bool>* cancelFlag) const
{
    KeyAnalysisOutput out;
    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    if (numSamples < 512 || numChannels <= 0 || sampleRate <= 0.0)
        return out;

    constexpr int kFftOrder = 12; // 4096-point FFT (~10.7 Hz resolution at 44.1 kHz)
    constexpr int kFftSize = 1 << kFftOrder;
    constexpr int kHopSize = 2048;
    constexpr int kNumBins = kFftSize / 2 + 1;

    juce::dsp::FFT fft (kFftOrder);
    std::vector<float> window (kFftSize);
    for (int i = 0; i < kFftSize; ++i)
        window[static_cast<size_t> (i)] = 0.5f * (1.0f - std::cos (juce::MathConstants<float>::twoPi * static_cast<float> (i) / static_cast<float> (kFftSize)));

    // Precompute FFT bin -> pitch class weights (55 Hz .. 3520 Hz)
    const double binHz = sampleRate / static_cast<double> (kFftSize);
    const int minBin = std::max (2, static_cast<int> (std::floor (55.0 / binHz)));
    const int maxBin = std::min (kNumBins - 2, static_cast<int> (std::ceil (3520.0 / binHz)));

    std::array<double, 12> chroma {};
    std::vector<float> fftBuf (static_cast<size_t> (kFftSize * 2), 0.0f);

    const int numFrames = std::max (1, (numSamples - kFftSize) / kHopSize + 1);
    // Cap analyzed frames on very long files by stepping evenly
    const int frameStep = std::max (1, numFrames / 300);
    double totalWeight = 0.0;

    for (int f = 0; f < numFrames; f += frameStep)
    {
        if (cancelFlag != nullptr && cancelFlag->load (std::memory_order_relaxed))
            return out;

        const int start = f * kHopSize;
        std::fill (fftBuf.begin(), fftBuf.end(), 0.0f);
        double frameEnergy = 0.0;
        for (int i = 0; i < kFftSize; ++i)
        {
            const int idx = start + i;
            float s = 0.0f;
            if (idx < numSamples)
            {
                for (int ch = 0; ch < numChannels; ++ch)
                    s += buffer.getSample (ch, idx);
                s /= static_cast<float> (numChannels);
            }
            fftBuf[static_cast<size_t> (i)] = s * window[static_cast<size_t> (i)];
            frameEnergy += static_cast<double> (s) * static_cast<double> (s);
        }

        if (frameEnergy < 1.0e-5)
            continue;

        fft.performFrequencyOnlyForwardTransform (fftBuf.data());

        // Compute spectral flatness to weight harmonic frames higher than noisy/drum transients
        double logSum = 0.0;
        double linSum = 0.0;
        int binCount = 0;
        for (int b = minBin; b <= maxBin; ++b)
        {
            const double p = static_cast<double> (fftBuf[static_cast<size_t> (b)]) + 1.0e-9;
            logSum += std::log (p);
            linSum += p;
            ++binCount;
        }
        const double geomMean = std::exp (logSum / std::max (1, binCount));
        const double arithMean = linSum / std::max (1, binCount);
        const double flatness = arithMean > 1.0e-12 ? (geomMean / arithMean) : 1.0;
        const double tonalityWeight = std::clamp (1.0 - flatness * 1.4, 0.05, 1.0);
        totalWeight += tonalityWeight;

        // Accumulate local spectral peaks into HPCP (reduces broadband drum bleed)
        for (int b = minBin; b <= maxBin; ++b)
        {
            const float m0 = fftBuf[static_cast<size_t> (b - 1)];
            const float m1 = fftBuf[static_cast<size_t> (b)];
            const float m2 = fftBuf[static_cast<size_t> (b + 1)];
            if (m1 < m0 || m1 < m2 || m1 < 1.0e-4f)
                continue;

            // Parabolic frequency refinement
            const double denom = static_cast<double> (m0 - 2.0f * m1 + m2);
            double binOffset = 0.0;
            if (std::abs (denom) > 1.0e-9)
                binOffset = std::clamp (0.5 * static_cast<double> (m0 - m2) / denom, -0.5, 0.5);

            const double freq = (static_cast<double> (b) + binOffset) * binHz;
            if (freq < 50.0)
                continue;

            const double midi = 69.0 + 12.0 * std::log2 (freq / 440.0);
            const double pcFloat = std::fmod (std::fmod (midi, 12.0) + 12.0, 12.0);
            const int pc0 = static_cast<int> (std::floor (pcFloat)) % 12;
            const int pc1 = (pc0 + 1) % 12;
            const double frac = pcFloat - std::floor (pcFloat);

            // Slightly favor midrange fundamentals (100..1200 Hz)
            const double registerWeight = (freq >= 80.0 && freq <= 1400.0) ? 1.0 : 0.65;
            const double magWeight = static_cast<double> (m1) * static_cast<double> (m1) * tonalityWeight * registerWeight;

            // Cosine-squared soft assignment across adjacent pitch classes
            const double w0 = std::cos (frac * juce::MathConstants<double>::halfPi);
            const double w1 = std::sin (frac * juce::MathConstants<double>::halfPi);
            chroma[static_cast<size_t> (pc0)] += magWeight * w0 * w0;
            chroma[static_cast<size_t> (pc1)] += magWeight * w1 * w1;
        }
    }

    double maxChroma = 0.0;
    for (double v : chroma)
        maxChroma = std::max (maxChroma, v);

    if (maxChroma <= 1.0e-12 || totalWeight < 0.05)
    {
        out.confidence = 0.0f;
        out.valid = false;
        return out;
    }

    for (int i = 0; i < 12; ++i)
    {
        chroma[static_cast<size_t> (i)] /= maxChroma;
        out.pitchClassProfile[static_cast<size_t> (i)] = static_cast<float> (chroma[static_cast<size_t> (i)]);
    }

    // Correlate all 24 keys (12 major + 12 minor)
    double bestCorr = -2.0;
    double secondCorr = -2.0;
    int bestRoot = 0;
    MusicalMode bestMode = MusicalMode::Minor;

    for (int root = 0; root < 12; ++root)
    {
        const double corrMaj = pearsonCorrelation (chroma, kMajorProfile, root);
        if (corrMaj > bestCorr)
        {
            secondCorr = bestCorr;
            bestCorr = corrMaj;
            bestRoot = root;
            bestMode = MusicalMode::Major;
        }
        else if (corrMaj > secondCorr)
        {
            secondCorr = corrMaj;
        }

        const double corrMin = pearsonCorrelation (chroma, kMinorProfile, root);
        if (corrMin > bestCorr)
        {
            secondCorr = bestCorr;
            bestCorr = corrMin;
            bestRoot = root;
            bestMode = MusicalMode::Minor;
        }
        else if (corrMin > secondCorr)
        {
            secondCorr = corrMin;
        }
    }

    out.rootPitchClass = bestRoot;
    out.mode = bestMode;
    out.valid = true;

    // Honest confidence score: combines correlation strength and margin over runner-up.
    // Never claims 1.0 (100%) since polyphonic audio key detection always has harmonic ambiguity.
    const double margin = std::max (0.0, bestCorr - secondCorr);
    const double rawConf = 0.55 * std::max (0.0, bestCorr) + 1.6 * margin;
    out.confidence = static_cast<float> (std::clamp (rawConf, 0.05, 0.96));
    return out;
}

int KeyDetector::estimateSlicePitchClass (const juce::AudioBuffer<float>& buffer,
                                          double sampleRate,
                                          int startSample,
                                          int endSample) const
{
    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    startSample = std::clamp (startSample, 0, std::max (0, numSamples - 1));
    endSample = std::clamp (endSample, startSample, numSamples);
    const int len = endSample - startSample;
    if (len < 256 || numChannels <= 0 || sampleRate <= 0.0)
        return -1;

    constexpr int kFftOrder = 11; // 2048
    constexpr int kFftSize = 1 << kFftOrder;
    juce::dsp::FFT fft (kFftOrder);
    std::vector<float> fftBuf (static_cast<size_t> (kFftSize * 2), 0.0f);

    const int copyLen = std::min (len, kFftSize);
    for (int i = 0; i < copyLen; ++i)
    {
        float s = 0.0f;
        for (int ch = 0; ch < numChannels; ++ch)
            s += buffer.getSample (ch, startSample + i);
        s /= static_cast<float> (numChannels);
        const float w = 0.5f * (1.0f - std::cos (juce::MathConstants<float>::twoPi * static_cast<float> (i) / static_cast<float> (copyLen)));
        fftBuf[static_cast<size_t> (i)] = s * w;
    }

    fft.performFrequencyOnlyForwardTransform (fftBuf.data());

    std::array<double, 12> chroma {};
    const double binHz = sampleRate / static_cast<double> (kFftSize);
    const int minBin = std::max (2, static_cast<int> (std::floor (65.0 / binHz)));
    const int maxBin = std::min (kFftSize / 2 - 1, static_cast<int> (std::ceil (2200.0 / binHz)));

    for (int b = minBin; b <= maxBin; ++b)
    {
        const double mag = static_cast<double> (fftBuf[static_cast<size_t> (b)]);
        const double freq = static_cast<double> (b) * binHz;
        const double midi = 69.0 + 12.0 * std::log2 (freq / 440.0);
        const int pc = ((static_cast<int> (std::round (midi)) % 12) + 12) % 12;
        chroma[static_cast<size_t> (pc)] += mag * mag;
    }

    int bestPc = -1;
    double bestVal = 1.0e-6;
    for (int i = 0; i < 12; ++i)
    {
        if (chroma[static_cast<size_t> (i)] > bestVal)
        {
            bestVal = chroma[static_cast<size_t> (i)];
            bestPc = i;
        }
    }
    return bestPc;
}

} // namespace flipdna
