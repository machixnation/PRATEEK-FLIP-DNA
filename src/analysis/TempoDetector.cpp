#include "TempoDetector.h"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace flipdna
{

TempoAnalysisOutput TempoDetector::analyze (const TransientAnalysisOutput& transientData,
                                            int totalSamples,
                                            double sampleRate,
                                            const std::atomic<bool>* cancelFlag) const
{
    TempoAnalysisOutput out;
    const auto& odf = transientData.onsetEnvelope;
    const int n = static_cast<int> (odf.size());
    if (n < 16 || totalSamples <= 0 || sampleRate <= 0.0 || transientData.isMostlySilent)
    {
        out.detectedBpm = 120.0;
        out.confidence = 0.0f;
        return out;
    }

    const double frameRate = sampleRate / static_cast<double> (std::max (1, transientData.hopSize));

    // Remove DC mean from onset envelope
    double mean = 0.0;
    for (float v : odf)
        mean += static_cast<double> (v);
    mean /= static_cast<double> (n);

    std::vector<double> centered (static_cast<size_t> (n), 0.0);
    double energy = 0.0;
    for (int i = 0; i < n; ++i)
    {
        centered[static_cast<size_t> (i)] = std::max (0.0, static_cast<double> (odf[static_cast<size_t> (i)]) - mean * 0.5);
        energy += centered[static_cast<size_t> (i)] * centered[static_cast<size_t> (i)];
    }

    if (energy < 1.0e-9)
    {
        out.detectedBpm = 120.0;
        out.confidence = 0.0f;
        return out;
    }

    // Search lag range corresponding to 62 BPM .. 182 BPM
    const double minBpm = 62.0;
    const double maxBpm = 182.0;
    const int minLag = std::max (4, static_cast<int> (std::floor (frameRate * 60.0 / maxBpm)));
    const int maxLag = std::min (n / 2, static_cast<int> (std::ceil (frameRate * 60.0 / minBpm)));

    if (maxLag <= minLag + 2)
    {
        out.detectedBpm = 120.0;
        out.confidence = 0.1f;
        return out;
    }

    // Compute autocorrelation + multi-harmonic comb score weighted by log-normal musical prior
    std::vector<double> rawAcf (static_cast<size_t> (maxLag + 1), 0.0);
    for (int lag = minLag; lag <= maxLag; ++lag)
    {
        if (cancelFlag != nullptr && (lag & 31) == 0 && cancelFlag->load (std::memory_order_relaxed))
            return out;

        double sum = 0.0;
        const int count = n - lag;
        for (int i = 0; i < count; ++i)
            sum += centered[static_cast<size_t> (i)] * centered[static_cast<size_t> (i + lag)];
        rawAcf[static_cast<size_t> (lag)] = sum / static_cast<double> (count);
    }

    double bestScore = -1.0;
    double secondBestScore = 0.0;
    int bestLag = minLag;
    std::vector<double> scores (static_cast<size_t> (maxLag + 1), 0.0);

    for (int lag = minLag; lag <= maxLag; ++lag)
    {
        const double bpm = 60.0 * frameRate / static_cast<double> (lag);
        // Log-Gaussian prior centered at 108 BPM (broad enough for 70-160 BPM)
        const double logRatio = std::log2 (bpm / 108.0);
        const double prior = std::exp (-0.5 * (logRatio / 0.65) * (logRatio / 0.65));

        // Harmonic reinforcement: check 2x lag (half-tempo / bar reinforcement) & 0.5x lag (eighth subdivision)
        double comb = rawAcf[static_cast<size_t> (lag)];
        if (lag * 2 <= maxLag)
            comb += 0.45 * rawAcf[static_cast<size_t> (lag * 2)];
        if (lag / 2 >= minLag)
            comb += 0.25 * rawAcf[static_cast<size_t> (lag / 2)];

        const double score = comb * (0.45 + 0.55 * prior);
        scores[static_cast<size_t> (lag)] = score;

        if (score > bestScore)
        {
            bestScore = score;
            bestLag = lag;
        }
    }

    // Parabolic interpolation around bestLag for sub-frame precision
    double refinedLag = static_cast<double> (bestLag);
    if (bestLag > minLag && bestLag < maxLag)
    {
        const double y0 = scores[static_cast<size_t> (bestLag - 1)];
        const double y1 = scores[static_cast<size_t> (bestLag)];
        const double y2 = scores[static_cast<size_t> (bestLag + 1)];
        const double denom = (y0 - 2.0 * y1 + y2);
        if (std::abs (denom) > 1.0e-12)
        {
            const double shift = std::clamp (0.5 * (y0 - y2) / denom, -0.5, 0.5);
            refinedLag += shift;
        }
    }

    // Estimate confidence from peak sharpness vs non-harmonic background median/second peak
    for (int lag = minLag; lag <= maxLag; ++lag)
    {
        if (std::abs (lag - bestLag) > std::max (4, bestLag / 10))
            secondBestScore = std::max (secondBestScore, scores[static_cast<size_t> (lag)]);
    }

    double detectedBpm = 60.0 * frameRate / std::max (1.0, refinedLag);
    // Keep within typical musical production range
    while (detectedBpm < 65.0) detectedBpm *= 2.0;
    while (detectedBpm > 180.0) detectedBpm *= 0.5;

    // Studio loop-duration reinforcement: if the sample is an exact 2, 4, or 8-bar loop
    // whose implied BPM is within 1.8% of our autocorrelation peak, lock to that exact BPM!
    const double durSec = static_cast<double> (totalSamples) / std::max (1.0, sampleRate);
    if (durSec >= 2.0 && durSec <= 28.0)
    {
        for (int bars : { 2, 4, 8 })
        {
            const double loopBpm = (static_cast<double> (bars * 4) * 60.0) / durSec;
            if (loopBpm >= 65.0 && loopBpm <= 180.0)
            {
                const double relErr = std::abs (loopBpm - detectedBpm) / std::max (1.0, detectedBpm);
                if (relErr < 0.018)
                {
                    detectedBpm = loopBpm;
                    break;
                }
            }
        }
    }

    // Snap very close integer tempos (within 0.20 BPM) cleanly
    const double nearestInt = std::round (detectedBpm);
    if (std::abs (detectedBpm - nearestInt) < 0.20)
        detectedBpm = nearestInt;

    out.detectedBpm = std::clamp (detectedBpm, 50.0, 200.0);

    const double ratio = bestScore > 1.0e-12 ? (bestScore - secondBestScore) / bestScore : 0.0;
    const double transientFactor = std::min (1.0, static_cast<double> (transientData.transients.size()) / 8.0);
    out.confidence = static_cast<float> (std::clamp ((0.35 + 1.45 * ratio) * transientFactor, 0.05, 0.98));

    // Beat phase estimation: search phase offset in [0, beatPeriodFrames) maximizing onset alignment
    const double beatFrames = (60.0 / out.detectedBpm) * frameRate;
    const int phaseSteps = std::max (8, static_cast<int> (std::round (beatFrames)));
    double bestPhaseScore = -1.0;
    double bestPhaseFrame = 0.0;

    for (int p = 0; p < phaseSteps; ++p)
    {
        const double phase = static_cast<double> (p) * (beatFrames / static_cast<double> (phaseSteps));
        double score = 0.0;
        for (double pos = phase; pos < static_cast<double> (n); pos += beatFrames)
        {
            const int idx = std::clamp (static_cast<int> (std::round (pos)), 0, n - 1);
            score += centered[static_cast<size_t> (idx)];
            if (idx > 0) score += 0.5 * centered[static_cast<size_t> (idx - 1)];
            if (idx + 1 < n) score += 0.5 * centered[static_cast<size_t> (idx + 1)];
        }
        if (score > bestPhaseScore)
        {
            bestPhaseScore = score;
            bestPhaseFrame = phase;
        }
    }

    // Generate beat positions
    const double samplesPerBeat = (60.0 / out.detectedBpm) * sampleRate;
    const double firstBeatSample = bestPhaseFrame * static_cast<double> (transientData.hopSize);
    for (double s = firstBeatSample; s < static_cast<double> (totalSamples); s += samplesPerBeat)
    {
        const int si = static_cast<int> (std::round (s));
        if (si >= 0 && si < totalSamples)
            out.beatPositions.push_back (si);
    }

    // Estimate downbeat phase (0, 1, 2, or 3 mod 4) maximizing RMS + onset accent
    int bestDownbeatMod = 0;
    double bestDownbeatEnergy = -1.0;
    for (int mod = 0; mod < 4; ++mod)
    {
        double e = 0.0;
        for (size_t i = static_cast<size_t> (mod); i < out.beatPositions.size(); i += 4)
        {
            const int f = std::clamp (out.beatPositions[i] / std::max (1, transientData.hopSize), 0, n - 1);
            e += static_cast<double> (odf[static_cast<size_t> (f)]) * 1.4
               + static_cast<double> (transientData.rmsEnvelope[static_cast<size_t> (f)]);
        }
        if (e > bestDownbeatEnergy)
        {
            bestDownbeatEnergy = e;
            bestDownbeatMod = mod;
        }
    }

    for (size_t i = static_cast<size_t> (bestDownbeatMod); i < out.beatPositions.size(); i += 4)
        out.downbeatPositions.push_back (out.beatPositions[i]);

    // Phrase boundary detection: evaluate bar-level energy novelty (every 1, 2, or 4 bars)
    if (! out.downbeatPositions.empty())
    {
        out.phraseBoundaries.push_back (out.downbeatPositions.front());
        const size_t numBars = out.downbeatPositions.size();
        std::vector<double> barEnergies (numBars, 0.0);
        for (size_t b = 0; b < numBars; ++b)
        {
            const int s0 = out.downbeatPositions[b];
            const int s1 = (b + 1 < numBars) ? out.downbeatPositions[b + 1] : totalSamples;
            const int f0 = std::clamp (s0 / std::max (1, transientData.hopSize), 0, n - 1);
            const int f1 = std::clamp (s1 / std::max (1, transientData.hopSize), f0 + 1, n);
            double sum = 0.0;
            for (int f = f0; f < f1; ++f)
                sum += static_cast<double> (transientData.rmsEnvelope[static_cast<size_t> (f)]);
            barEnergies[b] = sum / static_cast<double> (std::max (1, f1 - f0));
        }

        const size_t phraseStep = (numBars >= 8) ? 2 : 1;
        for (size_t b = phraseStep; b < numBars; b += phraseStep)
        {
            const double novelty = std::abs (barEnergies[b] - barEnergies[b - 1]);
            if (b % 2 == 0 || novelty > 0.03)
                out.phraseBoundaries.push_back (out.downbeatPositions[b]);
        }
    }
    else
    {
        // Fallback: split into 4 equal phrases
        const int numPhrases = 4;
        for (int p = 0; p < numPhrases; ++p)
            out.phraseBoundaries.push_back ((totalSamples * p) / numPhrases);
    }

    return out;
}

} // namespace flipdna
