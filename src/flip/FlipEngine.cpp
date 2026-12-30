#include "FlipEngine.h"
#include "../dsp/PitchShiftProcessor.h"
#include <algorithm>
#include <cmath>

namespace flipdna
{

namespace
{
// Scores how musically and harmonically Slice `fromIdx` resolves into Slice `toIdx`
// using their 12-bin Chroma DNA, root intervals (Circle of 5ths, Soul 3rds, stepwise cadences),
// and genre aesthetic (J Dilla / No I.D. warm harmony vs dark Trap Phrygian tension).
float scoreHarmonicTransition (const Slice& fromSlice, const Slice& toSlice, FlipStyle style) noexcept
{
    if (toSlice.isSilent || toSlice.muted)
        return -2.0f;

    float score = 0.30f + 0.30f * toSlice.usefulnessScore;

    // Reward fresh chord-change pads (the exact harmonic moments J Dilla & No I.D. target!)
    if (toSlice.isChordChange)
        score += 0.24f;
    score += 0.18f * toSlice.harmonicClarity;

    // Cosine similarity of 12-bin chroma profiles (shared chord tones = smooth voice leading!)
    float dot = 0.0f, normA = 0.0f, normB = 0.0f;
    for (int pc = 0; pc < 12; ++pc)
    {
        const float a = fromSlice.chroma[static_cast<size_t> (pc)];
        const float b = toSlice.chroma[static_cast<size_t> (pc)];
        dot += a * b;
        normA += a * a;
        normB += b * b;
    }
    const float cosSim = (normA > 1e-6f && normB > 1e-6f) ? (dot / std::sqrt (normA * normB)) : 0.5f;

    // Sweet spot: partial harmonic overlap (0.25..0.78) gives fresh chord movement with smooth voice-leading!
    if (cosSim >= 0.22f && cosSim <= 0.80f)
        score += 0.22f;
    else if (cosSim > 0.80f)
        score += 0.06f;

    // Root pitch-class interval music theory scoring
    if (fromSlice.estimatedPitchClass >= 0 && toSlice.estimatedPitchClass >= 0)
    {
        const int iv = ((toSlice.estimatedPitchClass - fromSlice.estimatedPitchClass) % 12 + 12) % 12;
        if (iv == 5 || iv == 7)       score += 0.45f; // Authentic 4th / 5th cadence (i->iv, V->i, I->V)
        else if (iv == 3 || iv == 4 || iv == 8 || iv == 9) score += 0.36f; // Soul/R&B 3rd/6th motion (i->VI, I->vi)
        else if (iv == 2 || iv == 10) score += 0.30f; // Gospel/Boom-Bap stepwise resolution (VI->VII->i)
        else if (iv == 0)             score += 0.16f; // Pedal/inversion continuity
        else if (iv == 1 || iv == 11)
        {
            // Half-step Phrygian tension works in Dark Trap / Experimental, clashes in Soul / No I.D. / Boom Bap!
            if (style == FlipStyle::Trap || style == FlipStyle::Experimental)
                score += 0.22f;
            else if (fromSlice.harmonicClarity > 0.30f && toSlice.harmonicClarity > 0.30f)
                score -= 0.45f;
        }
        else if (iv == 6)
        {
            // Tritone clash penalized in Soul / Boom Bap / R&B / Lo-Fi / House
            if (style != FlipStyle::Experimental && fromSlice.harmonicClarity > 0.30f && toSlice.harmonicClarity > 0.30f)
                score -= 0.40f;
        }
    }

    // Genre-specific tonal preference
    if (style == FlipStyle::Trap)
        score += 0.25f * toSlice.bassEnergy; // Dark heavy low-end foundation for Trap!
    else if (style == FlipStyle::SoulFlip || style == FlipStyle::RnB || style == FlipStyle::LoFi)
        score += 0.22f * toSlice.harmonicClarity; // Lush singing chords & vocals!

    return score;
}
} // namespace

FlipEngine::CategorizedSlices FlipEngine::categorizeSlices (const SliceBank& bank) const
{
    CategorizedSlices pools;
    const int n = bank.size();
    if (n <= 0)
        return pools;

    float maxRms = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const auto& s = bank.slices[static_cast<size_t> (i)];
        if (! s.muted && ! s.isSilent)
            maxRms = std::max (maxRms, s.rmsEnergy);
    }
    const float minMusicalRms = maxRms * 0.18f;

    for (int i = 0; i < n; ++i)
    {
        const auto& s = bank.slices[static_cast<size_t> (i)];
        if (s.muted)
            continue;
        if (! s.isSilent && s.rmsEnergy >= minMusicalRms && s.usefulnessScore >= 0.15f)
        {
            pools.usable.push_back (i);
            float w = std::max (0.15f, s.usefulnessScore);
            if (s.isChordChange) w *= 1.45f; // Strongly favor clean chord-change entries!
            if (i % 4 == 0)      w *= 1.25f; // Bar downbeat weight
            pools.usableWeights.push_back (w);

            if (s.isChordChange || s.rmsEnergy >= maxRms * 0.38f || i == 0 || i % 4 == 0)
                pools.anchors.push_back (i);
            if (s.harmonicClarity >= 0.25f || s.percussiveness <= 0.72f || s.estimatedPitchClass >= 0)
                pools.melodic.push_back (i);
            if (s.attackSharpness >= 0.28f || s.rmsEnergy >= maxRms * 0.30f)
                pools.fills.push_back (i);
        }
    }

    if (pools.usable.empty())
    {
        for (int i = 0; i < n; ++i)
        {
            if (! bank.slices[static_cast<size_t> (i)].muted)
            {
                pools.usable.push_back (i);
                pools.usableWeights.push_back (1.0f);
            }
        }
    }
    if (pools.usable.empty())
    {
        pools.usable.push_back (0);
        pools.usableWeights.push_back (1.0f);
    }

    if (pools.anchors.empty()) pools.anchors = pools.usable;
    if (pools.melodic.empty()) pools.melodic = pools.usable;
    if (pools.fills.empty())   pools.fills = pools.usable;

    return pools;
}

int FlipEngine::pickMusicalSlice (const CategorizedSlices& pools,
                                  const SliceBank& bank,
                                  RhythmRole role,
                                  int prevSliceIdx,
                                  int anchorSliceIdx,
                                  float variation,
                                  DeterministicRng& rng) const
{
    const auto& sourcePool = [&]() -> const std::vector<int>& {
        switch (role)
        {
            case RhythmRole::Anchor:      return pools.anchors;
            case RhythmRole::Pickup:
            case RhythmRole::Stutter:     return pools.fills;
            case RhythmRole::Response:    return pools.melodic;
            case RhythmRole::MainGroove:
            case RhythmRole::Syncopation:
            case RhythmRole::Ghost:
            default:                      return pools.usable;
        }
    }();

    if (sourcePool.empty())
        return pools.usable.front();

    if (role == RhythmRole::Stutter && prevSliceIdx >= 0)
        return prevSliceIdx;

    if (prevSliceIdx >= 0 && role == RhythmRole::MainGroove && rng.chance (0.55 * (1.0 - variation * 0.40)))
    {
        const int nextSeq = (prevSliceIdx + 1) % bank.size();
        if (! bank.slices[static_cast<size_t> (nextSeq)].isSilent && ! bank.slices[static_cast<size_t> (nextSeq)].muted)
            return nextSeq;
    }

    std::vector<float> weights (sourcePool.size(), 1.0f);
    const int refIdx = (prevSliceIdx >= 0 && prevSliceIdx < bank.size()) ? prevSliceIdx : std::max (0, anchorSliceIdx);
    const auto& refSlice = bank.slices[static_cast<size_t> (std::clamp (refIdx, 0, bank.size() - 1))];

    for (size_t i = 0; i < sourcePool.size(); ++i)
    {
        const int idx = sourcePool[i];
        const auto& sl = bank.slices[static_cast<size_t> (idx)];
        const float hScore = scoreHarmonicTransition (refSlice, sl, FlipStyle::BoomBap);
        weights[i] = std::max (0.05f, hScore);
    }

    const int pick = rng.weightedPick (weights);
    return sourcePool[static_cast<size_t> (std::clamp (pick, 0, static_cast<int> (sourcePool.size()) - 1))];
}

float FlipEngine::pickMusicalPitchOffset (const StyleProfile& profile,
                                          const FlipRequest& req,
                                          RhythmRole role,
                                          int barIndex,
                                          float intensity,
                                          DeterministicRng& rng) const
{
    if (role == RhythmRole::Anchor && barIndex == 0)
        return 0.0f;

    // REAL J DILLA / NO I.D. HARMONIC INTEGRITY RULE:
    // Boom Bap, Soul Flip, Lo-Fi, R&B, House, and Jazz stay 100% cohesive in the sample's key (0 st)
    // at normal intensity — NEVER random out-of-key pitch roulette!
    // Only Trap (dark octave) and Experimental (or high Intensity > 0.72 turnaround) introduce pitch lifts.
    const bool isTurnaround = (barIndex == 3) || (role == RhythmRole::Pickup);
    float effProb = profile.pitchVariationProb;
    if (profile.style != FlipStyle::Experimental && profile.style != FlipStyle::Trap)
    {
        if (intensity < 0.72f)
            return 0.0f;
        effProb *= (isTurnaround ? 1.0f : 0.35f) * std::max (0.0f, intensity - 0.50f);
    }
    else
    {
        effProb *= (0.30f + 0.70f * intensity);
    }

    if (! rng.chance (static_cast<double> (effProb)) || profile.preferredPitchOffsets.empty())
        return 0.0f;

    const int pickIdx = rng.nextInt (0, static_cast<int> (profile.preferredPitchOffsets.size()) - 1);
    const float raw = static_cast<float> (profile.preferredPitchOffsets[static_cast<size_t> (pickIdx)]);
    return PitchShiftProcessor::constrainPitch (raw, req.targetKeyRoot, req.targetMode, req.pitchScaleMode);
}

FlipPattern FlipEngine::generateFlip (const SliceBank& slices,
                                      const FlipRequest& request,
                                      uint64_t newRevisionId,
                                      const FlipPattern* referencePattern) const
{
    FlipPattern pat;
    pat.style = request.style;
    pat.seed = request.seed;
    pat.bpm = std::clamp (request.bpm, 40.0, 240.0);
    pat.lengthBars = std::clamp (request.lengthBars, 1, 8);
    pat.beatsPerBar = 4;
    pat.swingAmount = std::clamp (request.swing, 0.50f, 0.74f);
    pat.variationAmount = std::clamp (request.variation, 0.0f, 1.0f);
    pat.complexityAmount = std::clamp (request.complexity, 0.0f, 1.0f);
    pat.intensityAmount = std::clamp (request.intensity, 0.0f, 1.0f);
    pat.humanizeAmount = std::clamp (request.humanize, 0.0f, 1.0f);
    pat.halfTime = request.halfTime;
    pat.doubleTime = request.doubleTime;
    pat.revisionId = newRevisionId;
    pat.name = getStyleName (request.style) + " #" + juce::String (static_cast<juce::int64> (request.seed % 1000000ULL));

    if (slices.empty())
        return pat;

    const auto pools = categorizeSlices (slices);
    const auto profile = StyleEngine::getProfile (request.style);
    DeterministicRng rng (request.seed ^ (static_cast<uint64_t> (request.style) * static_cast<uint64_t> (0x9E3779B97F4A7C15ULL)));

    // Build beat-locked genre-authentic rhythm skeleton
    std::vector<RhythmSlot> slots;
    if (request.lockRhythm && referencePattern != nullptr && ! referencePattern->events.empty())
    {
        for (const auto& ev : referencePattern->events)
        {
            RhythmSlot sl;
            sl.startBeat = ev.startBeat;
            sl.durationBeats = ev.durationBeats;
            sl.velocity = ev.velocity;
            sl.microTimingBeats = ev.microTimingBeats;
            sl.barIndex = static_cast<int> (ev.startBeat / 4.0);
            sl.stepInBar = static_cast<int> (std::fmod (ev.startBeat, 4.0) * 4.0);
            sl.isStutter = ev.isStutter;
            sl.role = (sl.stepInBar == 0) ? RhythmRole::Anchor : (ev.isStutter ? RhythmRole::Stutter : RhythmRole::MainGroove);
            slots.push_back (sl);
        }
    }
    else
    {
        RhythmRequest rreq;
        rreq.profile = profile;
        rreq.lengthBars = pat.lengthBars;
        rreq.bpm = pat.bpm;
        rreq.complexity = pat.complexityAmount;
        rreq.swing = pat.swingAmount;
        rreq.humanize = pat.humanizeAmount;
        rreq.intensity = pat.intensityAmount;
        rreq.halfTime = pat.halfTime;
        rreq.doubleTime = pat.doubleTime;
        slots = rhythmGenerator.generate (rreq, rng);
    }

    std::vector<bool> sliceLocked (static_cast<size_t> (slices.size()), false);
    for (int i = 0; i < slices.size(); ++i)
        sliceLocked[static_cast<size_t> (i)] = slices.slices[static_cast<size_t> (i)].locked;

    // =========================================================================
    // J DILLA / NO I.D. HARMONIC PROGRESSION COMPOSER:
    // Compose a REAL 4-chord musical progression [A -> B -> C -> D -> Turn -> A]
    // directly out of the sample's own Chroma DNA & Chord-Change pads!
    // =========================================================================
    const int nSlices = slices.size();
    const auto isGoodSlice = [&] (int idx) -> bool {
        return idx >= 0 && idx < nSlices
            && ! slices.slices[static_cast<size_t> (idx)].muted
            && ! slices.slices[static_cast<size_t> (idx)].isSilent;
    };

    // 1. Pick primary Hook Anchor A weighted by harmonic clarity, chord-change alignment, and genre feel
    std::vector<float> anchorWeights (pools.anchors.size(), 1.0f);
    for (size_t i = 0; i < pools.anchors.size(); ++i)
    {
        const auto& s = slices.slices[static_cast<size_t> (pools.anchors[i])];
        float w = 0.35f + 0.65f * s.usefulnessScore;
        if (s.isChordChange) w *= 1.55f;
        if (profile.style == FlipStyle::Trap)
            w *= (0.7f + 0.8f * s.bassEnergy);
        else if (profile.style == FlipStyle::SoulFlip || profile.style == FlipStyle::LoFi || profile.style == FlipStyle::RnB)
            w *= (0.7f + 0.8f * s.harmonicClarity);
        // Bonus if slice matches the target/detected key tonic!
        if (s.estimatedPitchClass == request.targetKeyRoot)
            w *= 1.35f;
        anchorWeights[i] = std::max (0.05f, w);
    }
    const int sliceA = pools.anchors[static_cast<size_t> (rng.weightedPick (anchorWeights))];

    // Helper: pick the next chord-pad maximizing harmonic resolution from `fromIdx` (and optionally resolving back to `resolveToIdx`)
    auto pickHarmonicNext = [&] (int fromIdx, const std::vector<int>& avoid, int resolveToIdx = -1, bool preferDifferentChord = true) -> int
    {
        const auto& fromSlice = slices.slices[static_cast<size_t> (std::clamp (fromIdx, 0, nSlices - 1))];
        std::vector<int> candidates;
        std::vector<float> scores;

        for (int idx : pools.usable)
        {
            if (std::find (avoid.begin(), avoid.end(), idx) != avoid.end())
                continue;
            const auto& cand = slices.slices[static_cast<size_t> (idx)];
            float sc = scoreHarmonicTransition (fromSlice, cand, profile.style);

            // Bonus when this turnaround pad resolves smoothly back into Bar 1 Beat 1 (A)!
            if (resolveToIdx >= 0 && resolveToIdx < nSlices)
            {
                const auto& homeSlice = slices.slices[static_cast<size_t> (resolveToIdx)];
                sc += 0.65f * scoreHarmonicTransition (cand, homeSlice, profile.style);
            }

            // Reward genuine chord progression movement (different root from `fromIdx`) for B/C/D
            if (preferDifferentChord && fromSlice.estimatedPitchClass >= 0 && cand.estimatedPitchClass >= 0
                && cand.estimatedPitchClass != fromSlice.estimatedPitchClass)
            {
                sc += 0.25f;
            }

            // Natural sequential phrasing bonus for Soul Flip / No I.D. (keeps melodic phrases singing!)
            if ((profile.style == FlipStyle::SoulFlip || profile.style == FlipStyle::RnB)
                && idx == (fromIdx + 1) % nSlices)
            {
                sc += 0.28f;
            }

            candidates.push_back (idx);
            scores.push_back (std::max (0.04f, sc));
        }

        if (candidates.empty())
            return sliceA;

        // Softmax-style power sharpening (sharper at low Variation = top harmonic choices; broader at high Variation)
        const float sharpness = 2.6f - 1.2f * pat.variationAmount;
        float maxSc = *std::max_element (scores.begin(), scores.end());
        for (float& sc : scores)
            sc = std::exp ((sc - maxSc) * sharpness);

        return candidates[static_cast<size_t> (rng.weightedPick (scores))];
    };

    const int sliceB = pickHarmonicNext (sliceA, { sliceA }, -1, true);
    const int sliceC = pickHarmonicNext (sliceB, { sliceA, sliceB }, -1, true);
    const int sliceD = pickHarmonicNext (sliceC, { sliceA, sliceB, sliceC }, sliceA, true);
    // Turnaround pad specifically resolves harmonically back into Bar 1 Beat 1 (sliceA)!
    const int sliceTurn = pickHarmonicNext (sliceC, { sliceA }, sliceA, true);

    // =========================================================================
    // GENRE-SPECIFIC PRODUCER CHOREOGRAPHY ARCHETYPES:
    // 0 = J Dilla Stutter-Hook ("ch-ch-CHOP!": A, A, B, C | A, A, B, D | A, A, B, C | A, B, C, Turn)
    // 1 = No I.D. Story-Phrase (Long singing phrases A->A+1 | C->D | A->A+1 | C->Turn)
    // 2 = Call & Response (4-chord progression: A->B | C->D | A->B | C->Turn)
    // 3 = Hypnotic Anchor-Bounce (House / Trap / Boom Bap: A, B, A, C | A, B, A, D)
    // =========================================================================
    int archetype = rng.nextInt (0, 3);
    if (profile.style == FlipStyle::BoomBap)
        archetype = rng.chance (0.55) ? 0 : (rng.chance (0.5) ? 3 : 1); // J Dilla Hook-Repeat & MPC Bounce!
    else if (profile.style == FlipStyle::SoulFlip)
        archetype = rng.chance (0.60) ? 1 : 2; // No I.D. Story-Phrase & Soul Call-and-Response!
    else if (profile.style == FlipStyle::LoFi || profile.style == FlipStyle::RnB)
        archetype = rng.chance (0.65) ? 2 : 1; // Lush 4-chord nostalgic progression!
    else if (profile.style == FlipStyle::House || profile.style == FlipStyle::Trap)
        archetype = rng.chance (0.60) ? 3 : 0; // Hypnotic dancefloor / Trap hook!
    else if (profile.style == FlipStyle::JazzFlip)
        archetype = rng.chance (0.60) ? 2 : 1; // Circle-of-5ths walking progression!

    std::vector<std::vector<size_t>> barSlotIndices (static_cast<size_t> (pat.lengthBars));
    for (size_t i = 0; i < slots.size(); ++i)
    {
        const int b = std::clamp (slots[i].barIndex, 0, pat.lengthBars - 1);
        barSlotIndices[static_cast<size_t> (b)].push_back (i);
    }

    std::vector<int> assignedSlice (slots.size(), sliceA);
    for (int bar = 0; bar < pat.lengthBars; ++bar)
    {
        const auto& idxList = barSlotIndices[static_cast<size_t> (bar)];
        const int m = static_cast<int> (idxList.size());
        const bool isBar2 = (bar % 4 == 1);
        const bool isBar4 = (bar % 4 == 3);

        for (int k = 0; k < m; ++k)
        {
            const size_t slotIdx = idxList[static_cast<size_t> (k)];
            const auto& sl = slots[slotIdx];

            // Stutters ALWAYS repeat the previous chop cleanly!
            if (sl.isStutter && slotIdx > 0)
            {
                assignedSlice[slotIdx] = assignedSlice[slotIdx - 1];
                continue;
            }

            // J Dilla Ghost Pickup Tap repeats the upcoming / current hook pad cleanly ("ch-CHOP!")
            if (sl.role == RhythmRole::Ghost && k > 0 && profile.style == FlipStyle::BoomBap)
            {
                assignedSlice[slotIdx] = isBar4 ? sliceTurn : sliceA;
                continue;
            }

            int pick = sliceA;
            if (archetype == 0)
            {
                // J Dilla Stutter-Hook (A, A, B, C  /  A, A, B, D)
                if (k == 0) pick = sliceA;
                else if (k == 1 && m >= 3) pick = sliceA; // Signature double-tap hook!
                else if (k == m - 1 && isBar4) pick = sliceTurn;
                else if (k == m - 1 && isBar2) pick = sliceD;
                else if (k == m - 1) pick = sliceC;
                else pick = sliceB;
            }
            else if (archetype == 1)
            {
                // No I.D. Story-Phrase (lets consecutive singing beats flow, then resolves cleanly!)
                const int phraseStart = (isBar2 || isBar4) ? sliceC : sliceA;
                if (k == 0)
                    pick = phraseStart;
                else if (k == 1 && m >= 3 && isGoodSlice ((phraseStart + 1) % nSlices))
                    pick = (phraseStart + 1) % nSlices;
                else if (k == m - 1 && isBar4)
                    pick = sliceTurn;
                else if (k == m - 1 && isBar2)
                    pick = sliceD;
                else
                    pick = isBar2 ? sliceD : sliceB;
            }
            else if (archetype == 2)
            {
                // Lush 4-Chord Call & Response (Bar 1/3: A -> B, Bar 2: C -> D, Bar 4: C -> Turn -> A!)
                if (! isBar2 && ! isBar4)
                {
                    if (k == 0) pick = sliceA;
                    else if (k == m - 1) pick = sliceB;
                    else pick = (k == 1 && m >= 4) ? sliceA : sliceB;
                }
                else
                {
                    if (k == 0) pick = sliceC;
                    else if (k == m - 1) pick = isBar4 ? sliceTurn : sliceD;
                    else pick = isBar4 ? sliceC : sliceD;
                }
            }
            else
            {
                // Hypnotic Anchor-Bounce (A, B, A, C  /  A, B, A, D)
                if (k == 0 || (k == 2 && ! isBar4)) pick = sliceA;
                else if (k == 1) pick = sliceB;
                else if (k == m - 1 && isBar4) pick = sliceTurn;
                else pick = isBar2 ? sliceD : sliceC;
            }

            // High Variation (>0.75) adds tasteful harmonic spice on Bars 2 & 4
            if (pat.variationAmount > 0.75f && k > 0 && (isBar2 || isBar4) && rng.chance ((pat.variationAmount - 0.70f) * 0.65f))
                pick = pickHarmonicNext (assignedSlice[slotIdx > 0 ? slotIdx - 1 : 0], {}, sliceA, true);

            assignedSlice[slotIdx] = std::clamp (pick, 0, nSlices - 1);
        }
    }

    // Optional cohesive whole-bar dark octave drop on Bar 3 ONLY for Trap at medium-high intensity
    float bar3OctaveDrop = 0.0f;
    if (profile.style == FlipStyle::Trap && pat.intensityAmount >= 0.45f && rng.chance (0.45))
        bar3OctaveDrop = -12.0f;

    pat.events.reserve (slots.size());
    for (size_t idx = 0; idx < slots.size(); ++idx)
    {
        const auto& sl = slots[idx];
        PatternEvent ev;
        ev.startBeat = sl.startBeat;
        ev.durationBeats = sl.durationBeats;
        ev.velocity = sl.velocity;
        ev.microTimingBeats = sl.microTimingBeats;
        ev.isStutter = sl.isStutter;
        ev.midiChannel = 1;

        // Preserve locked events/slices (LOCK CHOPS)
        bool preservedLockedEvent = false;
        if (referencePattern != nullptr)
        {
            for (const auto& refEv : referencePattern->events)
            {
                if (std::abs (refEv.startBeat - sl.startBeat) < 0.08
                    && refEv.sliceIndex >= 0 && refEv.sliceIndex < slices.size()
                    && (refEv.locked || sliceLocked[static_cast<size_t> (refEv.sliceIndex)]))
                {
                    ev.sliceIndex = refEv.sliceIndex;
                    ev.triggerMidiNote = slices.slices[static_cast<size_t> (ev.sliceIndex)].midiNote;
                    ev.pitchOffsetSemitones = refEv.pitchOffsetSemitones;
                    ev.reverse = refEv.reverse;
                    ev.filterCutoffMod = refEv.filterCutoffMod;
                    ev.panOffset = refEv.panOffset;
                    ev.locked = true;
                    preservedLockedEvent = true;
                    break;
                }
            }
        }

        if (! preservedLockedEvent)
        {
            const int chosenSlice = std::clamp (assignedSlice[idx], 0, nSlices - 1);
            float chosenPitch = 0.0f;

            if (sl.barIndex == 2 && std::abs (bar3OctaveDrop) > 0.1f)
                chosenPitch = bar3OctaveDrop;
            else
                chosenPitch = pickMusicalPitchOffset (profile, request, sl.role, sl.barIndex, pat.intensityAmount, rng);

            if (request.lockMelody && referencePattern != nullptr && ! referencePattern->events.empty())
            {
                const size_t refIdx = idx % referencePattern->events.size();
                chosenPitch = referencePattern->events[refIdx].pitchOffsetSemitones;
            }

            ev.sliceIndex = chosenSlice;
            ev.triggerMidiNote = slices.slices[static_cast<size_t> (chosenSlice)].midiNote;
            ev.pitchOffsetSemitones = chosenPitch;

            // Tasteful Reverse Swell: ONLY on Bar 4 turnaround pickup (or Experimental style), NEVER Bar 1 Beat 1!
            const bool isBar4End = (sl.barIndex == pat.lengthBars - 1 && idx == slots.size() - 1);
            if (! sl.isStutter && ! (sl.barIndex == 0 && sl.role == RhythmRole::Anchor))
            {
                if (profile.style == FlipStyle::Experimental)
                    ev.reverse = rng.chance (static_cast<double> (profile.reverseProb) * (0.45 + 0.65 * pat.intensityAmount));
                else if (isBar4End)
                    ev.reverse = rng.chance (static_cast<double> (profile.reverseProb) * (1.5 + 2.0 * pat.intensityAmount));
            }

            // Expressive MPC / SP-303 / French-House filter phrasing
            float fMod = 1.0f;
            if (profile.style == FlipStyle::House && sl.barIndex == pat.lengthBars - 1)
            {
                const float ramp = static_cast<float> (sl.stepInBar) / 15.0f;
                fMod = 0.45f + 0.55f * ramp;
            }
            else if (sl.role == RhythmRole::Ghost)
            {
                // Warm SP-303 / MPC 3000 ghost-chop low-pass shading before full chop hits!
                fMod = 0.72f;
            }
            else if (profile.style == FlipStyle::LoFi || profile.style == FlipStyle::RnB)
            {
                fMod = 0.84f + 0.16f * (sl.role == RhythmRole::Anchor ? 1.0f : rng.nextFloat());
            }
            else if (sl.role == RhythmRole::Syncopation && rng.chance (0.25 * pat.intensityAmount))
            {
                fMod = 1.0f - rng.nextRange (0.0f, profile.filterMotionAmount);
            }
            ev.filterCutoffMod = std::clamp (fMod, 0.38f, 1.0f);

            if (sl.role != RhythmRole::Anchor && sl.role != RhythmRole::MainGroove && profile.panSpread > 0.01f)
                ev.panOffset = std::clamp (rng.nextRange (-profile.panSpread, profile.panSpread) * pat.intensityAmount, -0.45f, 0.45f);
        }

        pat.events.push_back (ev);
    }

    return pat;
}

FlipPattern FlipEngine::mutateFlip (const SliceBank& slices,
                                    const FlipPattern& current,
                                    const FlipRequest& request,
                                    uint64_t newRevisionId) const
{
    if (current.events.empty() || slices.empty())
        return generateFlip (slices, request, newRevisionId, &current);

    FlipPattern mutated = current;
    mutated.seed = request.seed;
    mutated.revisionId = newRevisionId;
    mutated.name = getStyleName (request.style) + " Mut #" + juce::String (static_cast<juce::int64> (request.seed % 10000ULL));

    const auto pools = categorizeSlices (slices);
    const auto profile = StyleEngine::getProfile (request.style);
    DeterministicRng rng (request.seed ^ static_cast<uint64_t> (0xA5A55A5A12345678ULL));

    const int oldSliceToSwap = mutated.events[static_cast<size_t> (rng.nextInt (0, static_cast<int> (mutated.events.size()) - 1))].sliceIndex;
    const int anchorSlice = mutated.events.front().sliceIndex;
    const auto& anchorRef = slices.slices[static_cast<size_t> (std::clamp (anchorSlice, 0, slices.size() - 1))];

    // Pick a harmonically compatible replacement pad so Mutate stays 100% in-groove and in-harmony!
    std::vector<float> repWeights (pools.usable.size(), 1.0f);
    for (size_t i = 0; i < pools.usable.size(); ++i)
    {
        const int idx = pools.usable[i];
        repWeights[i] = std::max (0.05f, scoreHarmonicTransition (anchorRef, slices.slices[static_cast<size_t> (idx)], profile.style));
    }
    const int replacementSlice = pools.usable[static_cast<size_t> (rng.weightedPick (repWeights))];

    for (size_t i = 0; i < mutated.events.size(); ++i)
    {
        auto& ev = mutated.events[i];
        if (ev.locked)
            continue;
        if (ev.sliceIndex >= 0 && ev.sliceIndex < slices.size() && slices.slices[static_cast<size_t> (ev.sliceIndex)].locked)
            continue;
        if (i == 0 && rng.chance (0.75))
            continue;

        if (ev.sliceIndex == oldSliceToSwap)
        {
            ev.sliceIndex = std::clamp (replacementSlice, 0, slices.size() - 1);
            ev.triggerMidiNote = slices.slices[static_cast<size_t> (ev.sliceIndex)].midiNote;
        }
        else if (rng.chance (0.16 + 0.14 * request.intensity))
        {
            const int newSlice = pools.usable[static_cast<size_t> (rng.weightedPick (repWeights))];
            ev.sliceIndex = std::clamp (newSlice, 0, slices.size() - 1);
            ev.triggerMidiNote = slices.slices[static_cast<size_t> (ev.sliceIndex)].midiNote;
        }
    }

    if (! mutated.events.empty() && ! mutated.events.back().locked && rng.chance (0.25 * request.intensity))
    {
        if (! request.lockMelody && rng.chance (0.35))
            mutated.events.back().pitchOffsetSemitones = pickMusicalPitchOffset (profile, request, RhythmRole::Pickup, 3, request.intensity, rng);
        else
            mutated.events.back().reverse = ! mutated.events.back().reverse;
    }

    return mutated;
}

FlipPattern FlipEngine::surpriseMe (const SliceBank& slices,
                                    const FlipRequest& request,
                                    uint64_t newRevisionId) const
{
    FlipRequest bold = request;
    bold.variation = std::clamp (request.variation + 0.25f, 0.55f, 0.90f);
    bold.complexity = std::clamp (request.complexity + 0.22f, 0.50f, 0.85f);
    bold.intensity = std::clamp (request.intensity + 0.25f, 0.65f, 0.92f);
    auto pat = generateFlip (slices, bold, newRevisionId);
    pat.name = "Surprise " + getStyleName (bold.style) + " #" + juce::String (static_cast<juce::int64> (bold.seed % 10000ULL));
    return pat;
}

void FlipEngine::pushHistory (const FlipPattern& pattern, const juce::String& label)
{
    if (historyIndex >= 0 && historyIndex + 1 < static_cast<int> (history.size()))
        history.erase (history.begin() + (historyIndex + 1), history.end());

    FlipSnapshot snap;
    snap.pattern = pattern;
    snap.label = label.isNotEmpty() ? label : pattern.name;
    history.push_back (std::move (snap));

    if (history.size() > kMaxHistory)
        history.erase (history.begin());

    historyIndex = static_cast<int> (history.size()) - 1;
    storeSlot (activeSlot, pattern);
}

const FlipPattern* FlipEngine::undo()
{
    if (! canUndo())
        return nullptr;
    --historyIndex;
    storeSlot (activeSlot, history[static_cast<size_t> (historyIndex)].pattern);
    return &history[static_cast<size_t> (historyIndex)].pattern;
}

const FlipPattern* FlipEngine::redo()
{
    if (! canRedo())
        return nullptr;
    ++historyIndex;
    storeSlot (activeSlot, history[static_cast<size_t> (historyIndex)].pattern);
    return &history[static_cast<size_t> (historyIndex)].pattern;
}

const FlipPattern* FlipEngine::jumpToHistory (int index)
{
    if (index < 0 || index >= static_cast<int> (history.size()))
        return nullptr;
    historyIndex = index;
    storeSlot (activeSlot, history[static_cast<size_t> (historyIndex)].pattern);
    return &history[static_cast<size_t> (historyIndex)].pattern;
}

void FlipEngine::toggleFavoriteCurrent()
{
    if (historyIndex >= 0 && historyIndex < static_cast<int> (history.size()))
        history[static_cast<size_t> (historyIndex)].isFavorite = ! history[static_cast<size_t> (historyIndex)].isFavorite;
}

bool FlipEngine::isCurrentFavorite() const noexcept
{
    if (historyIndex >= 0 && historyIndex < static_cast<int> (history.size()))
        return history[static_cast<size_t> (historyIndex)].isFavorite;
    return false;
}

std::vector<FlipSnapshot> FlipEngine::getFavorites() const
{
    std::vector<FlipSnapshot> favs;
    for (const auto& h : history)
        if (h.isFavorite)
            favs.push_back (h);
    return favs;
}

void FlipEngine::storeSlot (int slotIndex, const FlipPattern& pattern)
{
    if (slotIndex == 1)
    {
        slotB = pattern;
        hasSlotB = true;
    }
    else
    {
        slotA = pattern;
        hasSlotA = true;
    }
}

const FlipPattern* FlipEngine::getSlot (int slotIndex) const noexcept
{
    if (slotIndex == 1)
        return hasSlotB ? &slotB : nullptr;
    return hasSlotA ? &slotA : nullptr;
}

} // namespace flipdna
