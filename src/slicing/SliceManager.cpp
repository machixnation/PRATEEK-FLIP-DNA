#include "SliceManager.h"
#include "../analysis/TransientDetector.h"
#include <algorithm>
#include <cmath>
#include <set>

namespace flipdna
{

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

    // Per-slice dominant pitch class (for harmonic awareness in FlipEngine)
    slice.estimatedPitchClass = slice.isSilent ? -1 : keyDetector.estimateSlicePitchClass (sample.buffer, sample.sampleRate, slice.startSample, slice.endSample);

    // Usefulness score: favors non-silent, musically substantial slices with clean onset & sufficient length
    if (slice.isSilent)
    {
        slice.usefulnessScore = 0.02f;
    }
    else
    {
        const float durationSec = static_cast<float> (len) / static_cast<float> (std::max (1.0, sample.sampleRate));
        const float durScore = std::clamp (durationSec / 0.18f, 0.15f, 1.0f);
        const float energyScore = std::clamp (rms * 5.0f, 0.1f, 1.0f);
        const float onsetScore = 0.4f + 0.6f * slice.attackSharpness;
        slice.usefulnessScore = std::clamp (0.45f * energyScore + 0.30f * onsetScore + 0.25f * durScore, 0.05f, 1.0f);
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
        // SMART MODE (MPC / Serato Sample Beat-Locked Chopping):
        // Place chops strictly on musical beat/half-beat/bar boundaries anchored to Bar 1 Beat 1,
        // and magnetically snap ONLY within a tight ±25 ms window to the strongest acoustic attack
        // so every pad starts crisp AND stays dead-tight on the musical groove!
        const double stepBeats = std::max (0.5, getGridDivisionBeats (config.gridDivision));
        // Auto-adapt step size (0.5, 1.0, 2.0, 4.0 beats) so the musical region fills maxCount cleanly
        const double totalBeats = static_cast<double> (totalSamples) / std::max (1.0, samplesPerBeat);
        double effectiveBeats = stepBeats;
        while (totalBeats / effectiveBeats > static_cast<double> (maxCount) && effectiveBeats < 4.0)
            effectiveBeats *= 2.0;

        const double stepSamples = std::max (128.0, samplesPerBeat * effectiveBeats);
        // Tight <= 25 ms snap window prevents drifting off-beat (old 35% window could drift >200 ms!)
        const double snapWindow = std::min (stepSamples * 0.12, 0.025 * sample.sampleRate);
        const auto& transients = sample.analysis.transients;

        int anchor = sample.analysis.firstNonSilentSample;
        if (! sample.analysis.downbeatPositions.empty() && sample.analysis.downbeatPositions.front() < static_cast<int> (samplesPerBeat))
            anchor = sample.analysis.downbeatPositions.front();
        else if (! sample.analysis.beatPositions.empty() && sample.analysis.beatPositions.front() < static_cast<int> (samplesPerBeat * 0.5))
            anchor = sample.analysis.beatPositions.front();

        for (int i = 0; i < maxCount; ++i)
        {
            const double idealPos = static_cast<double> (anchor) + static_cast<double> (i) * stepSamples;
            if (idealPos >= static_cast<double> (totalSamples - 64))
                break;

            int chosen = static_cast<int> (std::round (idealPos));
            float bestScore = -1.0f;
            for (const auto& t : transients)
            {
                const double dist = std::abs (static_cast<double> (t.sampleIndex) - idealPos);
                if (dist <= snapWindow)
                {
                    const float proximity = 1.0f - static_cast<float> (dist / std::max (1.0, snapWindow));
                    const float score = t.strength * 0.65f + proximity * 0.35f;
                    if (score > bestScore)
                    {
                        bestScore = score;
                        chosen = t.sampleIndex;
                    }
                }
            }
            starts.push_back (config.snapToZeroCrossing ? findNearestZeroCrossing (sample, chosen, 64) : chosen);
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
