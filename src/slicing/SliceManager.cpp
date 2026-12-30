#include "SliceManager.h"
#include "../analysis/TransientDetector.h"
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <cmath>
#include <complex>
#include <set>

namespace flipdna
{

namespace
{
// Fast 12-bin Harmonic Chroma + Bass Energy extractor for a slice window (65 Hz .. 2800 Hz).
void computeSliceChromaAndBass (const SampleData& sample,
                                int startSample,
                                int lengthSamples,
                                std::array<float, 12>& outChroma,
                                float& outHarmonicClarity,
                                float& outBassEnergy,
                                int& outDominantPc)
{
    outChroma.fill (0.0f);
    outHarmonicClarity = 0.0f;
    outBassEnergy = 0.0f;
    outDominantPc = -1;

    const int total = sample.getNumSamples();
    const int chs = sample.getNumChannels();
    if (total <= 0 || chs <= 0 || lengthSamples < 128 || sample.sampleRate <= 0.0)
        return;

    constexpr int kOrder = 11; // 2048-pt FFT (~21.5 Hz resolution @ 44.1 kHz)
    constexpr int kSize = 1 << kOrder;
    constexpr int kBins = kSize / 2 + 1;
    juce::dsp::FFT fft (kOrder);

    std::vector<std::complex<float>> timeIn (kSize, { 0.0f, 0.0f });
    std::vector<std::complex<float>> freqOut (kSize, { 0.0f, 0.0f });

    // Analyze up to 2 frames inside the first 0.45s of the slice so we capture the chord body cleanly
    const int inspectLen = std::min (lengthSamples, static_cast<int> (0.45 * sample.sampleRate));
    const int numFrames = (inspectLen >= kSize + 1024) ? 2 : 1;
    double bassSum = 0.0;
    double totalSpecSum = 0.0;

    for (int f = 0; f < numFrames; ++f)
    {
        const int frameStart = startSample + (f * std::max (0, inspectLen - kSize));
        for (int i = 0; i < kSize; ++i)
        {
            const int idx = frameStart + i;
            float s = 0.0f;
            if (idx >= startSample && idx < std::min (total, startSample + lengthSamples))
            {
                for (int c = 0; c < chs; ++c)
                    s += sample.buffer.getSample (c, idx);
                s /= static_cast<float> (chs);
            }
            const float w = 0.5f * (1.0f - std::cos (juce::MathConstants<float>::twoPi * static_cast<float> (i) / static_cast<float> (kSize)));
            timeIn[static_cast<size_t> (i)] = { s * w, 0.0f };
        }

        fft.perform (timeIn.data(), freqOut.data(), false);

        for (int b = 2; b < kBins; ++b)
        {
            const double hz = static_cast<double> (b) * sample.sampleRate / static_cast<double> (kSize);
            if (hz < 45.0 || hz > 4200.0)
                continue;
            const float mag = std::abs (freqOut[static_cast<size_t> (b)]);
            const float pow2 = mag * mag;
            totalSpecSum += static_cast<double> (pow2);
            if (hz <= 165.0)
                bassSum += static_cast<double> (pow2);

            if (hz >= 65.0 && hz <= 2800.0)
            {
                const double midi = 69.0 + 12.0 * std::log2 (hz / 440.0);
                const int pc = ((static_cast<int> (std::round (midi)) % 12) + 12) % 12;
                // Mild bass-root weighting so chord roots stand out clearly
                const float rootWeight = (hz < 320.0) ? 1.35f : 1.0f;
                outChroma[static_cast<size_t> (pc)] += pow2 * rootWeight;
            }
        }
    }

    float maxC = 0.0f;
    float sumC = 0.0f;
    int bestPc = -1;
    for (int i = 0; i < 12; ++i)
    {
        sumC += outChroma[static_cast<size_t> (i)];
        if (outChroma[static_cast<size_t> (i)] > maxC)
        {
            maxC = outChroma[static_cast<size_t> (i)];
            bestPc = i;
        }
    }

    if (sumC > 1.0e-9f)
    {
        for (int i = 0; i < 12; ++i)
            outChroma[static_cast<size_t> (i)] /= sumC;
        // Tonality / clarity: how concentrated the pitch classes are (triads/7ths score high, pure noise scores low)
        const float topNorm = maxC / sumC;
        outHarmonicClarity = std::clamp ((topNorm - 0.083f) * 3.8f, 0.0f, 1.0f);
        outDominantPc = bestPc;
    }

    if (totalSpecSum > 1.0e-9)
        outBassEnergy = static_cast<float> (std::clamp (bassSum / totalSpecSum * 2.2, 0.0, 1.0));
}

// Compute harmonic chord-change onset positions across a sample via frame-to-frame chroma novelty.
// Catches smooth Rhodes/strings/piano/vocal chord shifts even when there are ZERO drums!
std::vector<OnsetMarker> detectChordChangeMarkers (const SampleData& sample)
{
    std::vector<OnsetMarker> markers;
    const int total = sample.getNumSamples();
    const int chs = sample.getNumChannels();
    if (total < 4096 || chs <= 0 || sample.sampleRate <= 0.0)
        return markers;

    constexpr int kOrder = 11; // 2048-pt FFT
    constexpr int kSize = 1 << kOrder;
    constexpr int kHop = 1024; // ~23 ms steps
    constexpr int kBins = kSize / 2 + 1;

    // Limit heavy chroma scan to first 90 seconds if a giant file is dropped
    const int scanSamples = std::min (total, static_cast<int> (90.0 * sample.sampleRate));
    const int numFrames = std::max (0, (scanSamples - kSize) / kHop);
    if (numFrames < 6)
        return markers;

    juce::dsp::FFT fft (kOrder);
    std::vector<std::complex<float>> timeIn (kSize);
    std::vector<std::complex<float>> freqOut (kSize);
    std::vector<std::array<float, 12>> chromas (static_cast<size_t> (numFrames));
    std::vector<float> frameRms (static_cast<size_t> (numFrames), 0.0f);

    for (int f = 0; f < numFrames; ++f)
    {
        const int pos = f * kHop;
        double sq = 0.0;
        for (int i = 0; i < kSize; ++i)
        {
            float s = 0.0f;
            for (int c = 0; c < chs; ++c)
                s += sample.buffer.getSample (c, pos + i);
            s /= static_cast<float> (chs);
            sq += static_cast<double> (s) * static_cast<double> (s);
            const float w = 0.5f * (1.0f - std::cos (juce::MathConstants<float>::twoPi * static_cast<float> (i) / static_cast<float> (kSize)));
            timeIn[static_cast<size_t> (i)] = { s * w, 0.0f };
        }
        frameRms[static_cast<size_t> (f)] = static_cast<float> (std::sqrt (sq / static_cast<double> (kSize)));
        fft.perform (timeIn.data(), freqOut.data(), false);

        std::array<float, 12> c {};
        float sum = 0.0f;
        for (int b = 3; b < kBins; ++b)
        {
            const double hz = static_cast<double> (b) * sample.sampleRate / static_cast<double> (kSize);
            if (hz < 65.0 || hz > 2600.0)
                continue;
            const float m = std::abs (freqOut[static_cast<size_t> (b)]);
            const double midi = 69.0 + 12.0 * std::log2 (hz / 440.0);
            const int pc = ((static_cast<int> (std::round (midi)) % 12) + 12) % 12;
            c[static_cast<size_t> (pc)] += m * m;
            sum += m * m;
        }
        if (sum > 1.0e-8f)
            for (float& v : c) v /= sum;
        chromas[static_cast<size_t> (f)] = c;
    }

    // Half-wave L1 harmonic novelty comparing 2-frame lookback vs 2-frame lookahead
    std::vector<float> novelty (static_cast<size_t> (numFrames), 0.0f);
    float maxNov = 0.0f;
    for (int f = 2; f < numFrames - 2; ++f)
    {
        if (frameRms[static_cast<size_t> (f)] < 0.008f)
            continue;
        float diff = 0.0f;
        for (int pc = 0; pc < 12; ++pc)
        {
            const float prev = 0.5f * (chromas[static_cast<size_t> (f - 2)][static_cast<size_t> (pc)]
                                     + chromas[static_cast<size_t> (f - 1)][static_cast<size_t> (pc)]);
            const float next = 0.5f * (chromas[static_cast<size_t> (f)][static_cast<size_t> (pc)]
                                     + chromas[static_cast<size_t> (f + 1)][static_cast<size_t> (pc)]);
            diff += std::abs (next - prev);
        }
        novelty[static_cast<size_t> (f)] = diff * 0.5f; // [0..1]
        maxNov = std::max (maxNov, novelty[static_cast<size_t> (f)]);
    }

    if (maxNov < 0.12f)
        return markers;

    const int minSpacingFrames = std::max (4, static_cast<int> (0.18 * sample.sampleRate / static_cast<double> (kHop)));
    int lastPicked = -minSpacingFrames;
    for (int f = 3; f < numFrames - 3; ++f)
    {
        const float v = novelty[static_cast<size_t> (f)];
        if (v < std::max (0.18f, maxNov * 0.34f))
            continue;
        if (v >= novelty[static_cast<size_t> (f - 1)] && v >= novelty[static_cast<size_t> (f + 1)]
            && v >= novelty[static_cast<size_t> (f - 2)] && v >= novelty[static_cast<size_t> (f + 2)]
            && (f - lastPicked) >= minSpacingFrames)
        {
            OnsetMarker om;
            om.sampleIndex = f * kHop;
            om.strength = std::clamp (v / std::max (0.2f, maxNov), 0.1f, 1.0f);
            markers.push_back (om);
            lastPicked = f;
        }
    }
    return markers;
}
} // namespace

int SliceManager::findNearestZeroCrossing (const SampleData& sample, int targetSample, int searchRadius) const
{
    const int n = sample.getNumSamples();
    if (n <= 2 || sample.getNumChannels() <= 0)
        return std::clamp (targetSample, 0, std::max (0, n - 1));

    targetSample = std::clamp (targetSample, 0, n - 1);
    if (targetSample == 0)
        return 0;

    const auto* ch0 = sample.buffer.getReadPointer (0);
    int bestPos = targetSample;
    int bestDist = searchRadius + 1;

    const int lo = std::max (1, targetSample - searchRadius);
    const int hi = std::min (n - 1, targetSample + searchRadius);
    for (int i = lo; i <= hi; ++i)
    {
        if ((ch0[i - 1] <= 0.0f && ch0[i] >= 0.0f) || (ch0[i - 1] >= 0.0f && ch0[i] <= 0.0f))
        {
            const int d = std::abs (i - targetSample);
            if (d < bestDist)
            {
                bestDist = d;
                bestPos = i;
            }
        }
    }
    return bestPos;
}

void SliceManager::analyzeSliceFeatures (const SampleData& sample, Slice& slice) const
{
    const int total = sample.getNumSamples();
    const int chs = sample.getNumChannels();
    slice.startSample = std::clamp (slice.startSample, 0, std::max (0, total - 1));
    slice.endSample = std::clamp (slice.endSample, slice.startSample, total);
    const int len = slice.getLengthSamples();
    if (len <= 0 || chs <= 0)
    {
        slice.isSilent = true;
        slice.usefulnessScore = 0.0f;
        slice.chroma.fill (0.0f);
        slice.harmonicClarity = 0.0f;
        slice.bassEnergy = 0.0f;
        return;
    }

    double sumSq = 0.0;
    float peak = 0.0f;
    double attackSq = 0.0;
    const int attackLen = std::min (len, std::max (64, static_cast<int> (0.025 * sample.sampleRate)));
    double zeroCrossings = 0.0;
    float prevMono = 0.0f;

    for (int i = 0; i < len; ++i)
    {
        float s = 0.0f;
        for (int c = 0; c < chs; ++c)
            s += sample.buffer.getSample (c, slice.startSample + i);
        s /= static_cast<float> (chs);

        const float a = std::abs (s);
        if (a > peak)
            peak = a;
        const double sq = static_cast<double> (s) * static_cast<double> (s);
        sumSq += sq;
        if (i < attackLen)
            attackSq += sq;
        if (i > 0 && ((prevMono <= 0.0f && s > 0.0f) || (prevMono >= 0.0f && s < 0.0f)))
            zeroCrossings += 1.0;
        prevMono = s;
    }

    const float rms = static_cast<float> (std::sqrt (sumSq / static_cast<double> (len)));
    const float attackRms = static_cast<float> (std::sqrt (attackSq / static_cast<double> (std::max (1, attackLen))));

    slice.rmsEnergy = rms;
    slice.peakEnergy = peak;
    slice.isSilent = (peak < 0.004f || rms < 0.0012f);

    // Attack sharpness: ratio of initial 25 ms RMS vs overall slice RMS
    slice.attackSharpness = rms > 1.0e-5f ? std::clamp (attackRms / (rms * 2.2f), 0.0f, 1.0f) : 0.0f;

    // Approximate spectral centroid via zero-crossing rate
    const double zcr = zeroCrossings / static_cast<double> (std::max (1, len));
    slice.spectralCentroidHz = static_cast<float> (std::clamp (zcr * sample.sampleRate * 0.5, 60.0, 12000.0));

    // Percussiveness heuristic combining crest factor + attack sharpness
    const float crest = rms > 1.0e-5f ? (peak / rms) : 1.0f;
    slice.percussiveness = std::clamp (0.5f * slice.attackSharpness + 0.5f * std::clamp ((crest - 1.5f) / 6.0f, 0.0f, 1.0f), 0.0f, 1.0f);

    // Rich 12-bin Chroma DNA, Harmonic Clarity, Bass Energy, and Dominant Pitch Class
    if (slice.isSilent)
    {
        slice.chroma.fill (0.0f);
        slice.harmonicClarity = 0.0f;
        slice.bassEnergy = 0.0f;
        slice.estimatedPitchClass = -1;
        slice.usefulnessScore = 0.02f;
    }
    else
    {
        int domPc = -1;
        computeSliceChromaAndBass (sample, slice.startSample, len,
                                   slice.chroma, slice.harmonicClarity, slice.bassEnergy, domPc);
        slice.estimatedPitchClass = (domPc >= 0) ? domPc
            : keyDetector.estimateSlicePitchClass (sample.buffer, sample.sampleRate, slice.startSample, slice.endSample);

        const float durationSec = static_cast<float> (len) / static_cast<float> (std::max (1.0, sample.sampleRate));
        const float durScore = std::clamp (durationSec / 0.22f, 0.15f, 1.0f);
        const float energyScore = std::clamp (rms * 5.0f, 0.1f, 1.0f);
        const float onsetScore = 0.35f + 0.65f * slice.attackSharpness;
        const float harmonicScore = 0.35f + 0.65f * slice.harmonicClarity;
        slice.usefulnessScore = std::clamp (0.34f * energyScore + 0.26f * harmonicScore + 0.22f * onsetScore + 0.18f * durScore, 0.05f, 1.0f);
    }
}

SliceBankSnapshotPtr SliceManager::buildBankFromStarts (const SampleData& sample,
                                                        std::vector<int> starts,
                                                        ChopMode mode,
                                                        GridDivision gridDiv,
                                                        uint64_t newRevisionId,
                                                        const SliceBank* preserveEditsFrom) const
{
    auto bank = std::make_shared<SliceBank>();
    bank->mode = mode;
    bank->gridDivision = gridDiv;
    bank->sampleRevisionId = sample.revisionId;
    bank->revisionId = newRevisionId;

    const int totalSamples = sample.getNumSamples();
    if (totalSamples <= 0)
        return bank;

    // Sort, deduplicate, and enforce minimum slice length (20 ms or 64 samples)
    const int minLen = std::min (totalSamples, std::max (64, static_cast<int> (0.02 * sample.sampleRate)));
    std::sort (starts.begin(), starts.end());

    std::vector<int> cleaned;
    for (int pos : starts)
    {
        pos = std::clamp (pos, 0, std::max (0, totalSamples - 1));
        if (cleaned.empty() || (pos - cleaned.back()) >= minLen)
        {
            if (totalSamples - pos >= std::min (minLen, totalSamples))
                cleaned.push_back (pos);
        }
    }

    if (cleaned.empty())
        cleaned.push_back (0);

    if (static_cast<int> (cleaned.size()) > kMaxSlices)
        cleaned.resize (kMaxSlices);

    for (size_t i = 0; i < cleaned.size(); ++i)
    {
        Slice s;
        s.id = static_cast<int> (i);
        s.startSample = cleaned[i];
        s.endSample = (i + 1 < cleaned.size()) ? cleaned[i + 1] : totalSamples;
        s.midiNote = kBaseMidiNote + static_cast<int> (i);
        s.chokeGroup = 1;

        // Preserve locked slice edits if regenerating in manual/smart updates
        if (preserveEditsFrom != nullptr && i < preserveEditsFrom->slices.size())
        {
            const auto& prev = preserveEditsFrom->slices[i];
            if (prev.locked || mode == ChopMode::Manual)
            {
                s.pitchSemitones = prev.pitchSemitones;
                s.gainDb = prev.gainDb;
                s.pan = prev.pan;
                s.timeStretchRatio = prev.timeStretchRatio;
                s.attackMs = prev.attackMs;
                s.decayMs = prev.decayMs;
                s.sustain = prev.sustain;
                s.releaseMs = prev.releaseMs;
                s.filterMode = prev.filterMode;
                s.filterCutoffHz = prev.filterCutoffHz;
                s.filterResonance = prev.filterResonance;
                s.direction = prev.direction;
                s.reverse = prev.reverse;
                s.loop = prev.loop;
                s.muted = prev.muted;
                s.solo = prev.solo;
                s.locked = prev.locked;
                s.chokeGroup = prev.chokeGroup;
            }
        }

        analyzeSliceFeatures (sample, s);
        bank->slices.push_back (std::move (s));
    }

    // Tag slices that begin on a fresh harmonic chord change (gold pads for J Dilla / No I.D. flipping!)
    for (size_t i = 0; i < bank->slices.size(); ++i)
    {
        auto& cur = bank->slices[i];
        if (i == 0)
        {
            cur.isChordChange = ! cur.isSilent;
            continue;
        }
        const auto& prev = bank->slices[i - 1];
        float l1 = 0.0f;
        for (int pc = 0; pc < 12; ++pc)
            l1 += std::abs (cur.chroma[static_cast<size_t> (pc)] - prev.chroma[static_cast<size_t> (pc)]);
        cur.isChordChange = (! cur.isSilent) && ((l1 * 0.5f) >= 0.28f || prev.isSilent);
        if (cur.isChordChange)
            cur.usefulnessScore = std::min (1.0f, cur.usefulnessScore + 0.14f);
    }

    return bank;
}

SliceBankSnapshotPtr SliceManager::generateSlices (const SampleData& sample,
                                                   const ChopConfig& config,
                                                   uint64_t newRevisionId,
                                                   const SliceBank* previousBank) const
{
    const int totalSamples = sample.getNumSamples();
    if (totalSamples <= 0)
        return buildBankFromStarts (sample, {}, config.mode, config.gridDivision, newRevisionId, previousBank);

    const int maxCount = std::clamp (config.maxSlices, 1, kMaxSlices);
    const double bpm = std::clamp (config.bpm > 20.0 ? config.bpm : sample.analysis.detectedBpm, 40.0, 240.0);
    const double samplesPerBeat = (60.0 / bpm) * sample.sampleRate;

    std::vector<int> starts;

    if (config.mode == ChopMode::Manual && previousBank != nullptr && ! previousBank->slices.empty()
        && previousBank->sampleRevisionId == sample.revisionId)
    {
        for (const auto& s : previousBank->slices)
            starts.push_back (s.startSample);
        return buildBankFromStarts (sample, starts, ChopMode::Manual, config.gridDivision, newRevisionId, previousBank);
    }

    if (config.mode == ChopMode::Transient)
    {
        // Use analyzed transients; re-run detector if sensitivity differs significantly or analysis empty
        std::vector<OnsetMarker> markers = sample.analysis.transients;
        if (markers.empty())
        {
            TransientDetector td;
            markers = td.analyze (sample.buffer, sample.sampleRate, config.transientSensitivity).transients;
        }

        if (static_cast<int> (markers.size()) > maxCount)
        {
            // Keep the strongest transients, always keeping the first onset
            std::vector<OnsetMarker> sorted = markers;
            std::sort (sorted.begin() + 1, sorted.end(), [] (const OnsetMarker& a, const OnsetMarker& b) {
                return a.strength > b.strength;
            });
            sorted.resize (static_cast<size_t> (maxCount));
            std::sort (sorted.begin(), sorted.end(), [] (const OnsetMarker& a, const OnsetMarker& b) {
                return a.sampleIndex < b.sampleIndex;
            });
            markers = std::move (sorted);
        }

        for (const auto& m : markers)
            starts.push_back (config.snapToZeroCrossing ? findNearestZeroCrossing (sample, m.sampleIndex) : m.sampleIndex);

        // Fallback if sample has very few transients (e.g., smooth pad): split into 8 musical slices
        if (starts.size() < 2 && totalSamples > static_cast<int> (0.4 * sample.sampleRate))
        {
            starts.clear();
            const int fallbackN = std::min (8, maxCount);
            for (int i = 0; i < fallbackN; ++i)
                starts.push_back ((totalSamples * i) / fallbackN);
        }
    }
    else if (config.mode == ChopMode::Grid)
    {
        const double stepBeats = getGridDivisionBeats (config.gridDivision);
        const double stepSamples = std::max (64.0, samplesPerBeat * stepBeats);
        const int origin = sample.analysis.firstNonSilentSample < static_cast<int> (0.15 * sample.sampleRate)
                         ? sample.analysis.firstNonSilentSample : 0;

        for (int i = 0; i < maxCount; ++i)
        {
            const int pos = origin + static_cast<int> (std::round (static_cast<double> (i) * stepSamples));
            if (pos >= totalSamples - 64)
                break;
            starts.push_back (config.snapToZeroCrossing ? findNearestZeroCrossing (sample, pos, 64) : pos);
        }
    }
    else if (config.mode == ChopMode::Smart)
    {
        // SMART MODE (J Dilla / No I.D. / Serato "Find Samples" Musical Chop Engine):
        // Combines Acoustic Transients + Harmonic Chord-Change Novelty with self-correcting
        // beat tracking so chops lock to real chord changes & musical attacks on BOTH
        // live 1970s soul records (with human tempo drift) AND drumless Rhodes/strings/vocals!
        const double stepBeats = std::max (0.5, getGridDivisionBeats (config.gridDivision));
        const double totalBeats = static_cast<double> (totalSamples) / std::max (1.0, samplesPerBeat);
        double effectiveBeats = stepBeats;
        while (totalBeats / effectiveBeats > static_cast<double> (maxCount) && effectiveBeats < 4.0)
            effectiveBeats *= 2.0;

        const double stepSamples = std::max (128.0, samplesPerBeat * effectiveBeats);
        const double transientWindow = std::min (stepSamples * 0.14, 0.032 * sample.sampleRate);
        const double chordWindow = std::min (stepSamples * 0.22, 0.075 * sample.sampleRate);

        const auto& transients = sample.analysis.transients;
        const auto chordMarkers = detectChordChangeMarkers (sample);

        int anchor = sample.analysis.firstNonSilentSample;
        if (! sample.analysis.downbeatPositions.empty() && sample.analysis.downbeatPositions.front() < static_cast<int> (samplesPerBeat))
            anchor = sample.analysis.downbeatPositions.front();
        else if (! sample.analysis.beatPositions.empty() && sample.analysis.beatPositions.front() < static_cast<int> (samplesPerBeat * 0.5))
            anchor = sample.analysis.beatPositions.front();

        // If sample is drumless (very few transients) and has strong harmonic chord changes,
        // lock directly onto the detected chord changes first!
        const bool isDrumlessHarmonic = (transients.size() < 4 && chordMarkers.size() >= 2);
        if (isDrumlessHarmonic)
        {
            starts.push_back (config.snapToZeroCrossing ? findNearestZeroCrossing (sample, anchor, 64) : anchor);
            for (const auto& cm : chordMarkers)
            {
                if (static_cast<int> (starts.size()) >= maxCount)
                    break;
                if (cm.sampleIndex > anchor + static_cast<int> (0.18 * sample.sampleRate))
                    starts.push_back (config.snapToZeroCrossing ? findNearestZeroCrossing (sample, cm.sampleIndex, 64) : cm.sampleIndex);
            }
        }
        else
        {
            // Self-correcting musical beat tracking: step from previous locked beat (prevPos + stepSamples)
            // so live recordings never drift mid-word across 16 pads!
            double currentBeatPos = static_cast<double> (anchor);
            for (int i = 0; i < maxCount; ++i)
            {
                if (currentBeatPos >= static_cast<double> (totalSamples - 64))
                    break;

                const double idealPos = currentBeatPos;
                int chosen = static_cast<int> (std::round (idealPos));
                float bestScore = -1.0f;
                bool snapped = false;

                // 1. Check acoustic transients within tight musical beat window
                for (const auto& t : transients)
                {
                    const double dist = std::abs (static_cast<double> (t.sampleIndex) - idealPos);
                    if (dist <= transientWindow)
                    {
                        const float proximity = 1.0f - static_cast<float> (dist / std::max (1.0, transientWindow));
                        const float score = t.strength * 0.65f + proximity * 0.35f;
                        if (score > bestScore)
                        {
                            bestScore = score;
                            chosen = t.sampleIndex;
                            snapped = true;
                        }
                    }
                }

                // 2. Also reward harmonic chord-change peaks (catches smooth Rhodes/string changes!)
                for (const auto& cm : chordMarkers)
                {
                    const double dist = std::abs (static_cast<double> (cm.sampleIndex) - idealPos);
                    if (dist <= chordWindow)
                    {
                        const float proximity = 1.0f - static_cast<float> (dist / std::max (1.0, chordWindow));
                        const float score = cm.strength * 0.72f + proximity * 0.32f;
                        if (score > bestScore)
                        {
                            bestScore = score;
                            chosen = cm.sampleIndex;
                            snapped = true;
                        }
                    }
                }

                const int finalPos = config.snapToZeroCrossing ? findNearestZeroCrossing (sample, chosen, 64) : chosen;
                starts.push_back (finalPos);

                // Gently self-correct tracker (70% snapped beat + 30% ideal) so live tempo drift stays locked
                // without jittering wildly on syncopated pickups!
                const double nextBase = snapped ? (0.70 * static_cast<double> (finalPos) + 0.30 * idealPos) : idealPos;
                currentBeatPos = nextBase + stepSamples;
            }
        }
    }
    else if (config.mode == ChopMode::MusicalPhrase)
    {
        // MUSICAL PHRASE MODE: preserve 1-bar / 2-bar phrases using detected phrase boundaries
        // or downbeats, keeping full melodic motifs intact.
        if (sample.analysis.phraseBoundaries.size() >= 2)
        {
            for (int pb : sample.analysis.phraseBoundaries)
                starts.push_back (config.snapToZeroCrossing ? findNearestZeroCrossing (sample, pb, 128) : pb);
        }
        else if (sample.analysis.downbeatPositions.size() >= 2)
        {
            for (int db : sample.analysis.downbeatPositions)
                starts.push_back (config.snapToZeroCrossing ? findNearestZeroCrossing (sample, db, 128) : db);
        }
        else
        {
            const double phraseSamples = samplesPerBeat * 2.0; // half-bar / 2-beat musical phrases
            const int count = std::clamp (static_cast<int> (std::round (static_cast<double> (totalSamples) / std::max (1.0, phraseSamples))), 2, std::min (12, maxCount));
            for (int i = 0; i < count; ++i)
            {
                const int pos = (totalSamples * i) / count;
                starts.push_back (config.snapToZeroCrossing ? findNearestZeroCrossing (sample, pos, 128) : pos);
            }
        }
    }
    else
    {
        // Manual fallback when no previous bank exists: create 8 even markers
        const int count = std::min (8, maxCount);
        for (int i = 0; i < count; ++i)
            starts.push_back ((totalSamples * i) / count);
    }

    return buildBankFromStarts (sample, starts, config.mode, config.gridDivision, newRevisionId, previousBank);
}

SliceBankSnapshotPtr SliceManager::addMarker (const SampleData& sample,
                                              const SliceBank& current,
                                              int samplePosition,
                                              uint64_t newRevisionId) const
{
    std::vector<int> starts;
    starts.reserve (current.slices.size() + 1);
    for (const auto& s : current.slices)
        starts.push_back (s.startSample);
    starts.push_back (findNearestZeroCrossing (sample, samplePosition, 64));
    return buildBankFromStarts (sample, starts, ChopMode::Manual, current.gridDivision, newRevisionId, &current);
}

SliceBankSnapshotPtr SliceManager::moveMarker (const SampleData& sample,
                                               const SliceBank& current,
                                               int sliceIndex,
                                               int newStartSample,
                                               uint64_t newRevisionId) const
{
    if (sliceIndex < 0 || sliceIndex >= current.size())
        return std::make_shared<SliceBank> (current);

    auto bank = std::make_shared<SliceBank> (current);
    bank->mode = ChopMode::Manual;
    bank->revisionId = newRevisionId;

    const int minPos = (sliceIndex > 0) ? (bank->slices[static_cast<size_t> (sliceIndex - 1)].startSample + 64) : 0;
    const int maxPos = (sliceIndex + 1 < bank->size())
                     ? (bank->slices[static_cast<size_t> (sliceIndex + 1)].startSample - 64)
                     : std::max (minPos, sample.getNumSamples() - 64);

    const int clamped = std::clamp (newStartSample, minPos, std::max (minPos, maxPos));
    bank->slices[static_cast<size_t> (sliceIndex)].startSample = clamped;
    if (sliceIndex > 0)
        bank->slices[static_cast<size_t> (sliceIndex - 1)].endSample = clamped;

    analyzeSliceFeatures (sample, bank->slices[static_cast<size_t> (sliceIndex)]);
    if (sliceIndex > 0)
        analyzeSliceFeatures (sample, bank->slices[static_cast<size_t> (sliceIndex - 1)]);

    return bank;
}

SliceBankSnapshotPtr SliceManager::deleteMarker (const SampleData& sample,
                                                 const SliceBank& current,
                                                 int sliceIndex,
                                                 uint64_t newRevisionId) const
{
    if (current.size() <= 1 || sliceIndex < 0 || sliceIndex >= current.size())
        return std::make_shared<SliceBank> (current);

    std::vector<int> starts;
    for (int i = 0; i < current.size(); ++i)
    {
        if (i != sliceIndex)
            starts.push_back (current.slices[static_cast<size_t> (i)].startSample);
    }
    return buildBankFromStarts (sample, starts, ChopMode::Manual, current.gridDivision, newRevisionId, &current);
}

} // namespace flipdna
