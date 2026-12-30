#include "FlipEngine.h"
#include "../dsp/PitchShiftProcessor.h"
#include <algorithm>
#include <cmath>

namespace flipdna
{

FlipEngine::CategorizedSlices FlipEngine::categorizeSlices (const SliceBank& bank) const
{
    CategorizedSlices pools;
    const int n = bank.size();
    if (n <= 0)
        return pools;

    // Find max RMS energy so we only select strong, musically rich slices (skip weak noise tails!)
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
            // Weight strongly toward rich, clean musical slices (especially beat-aligned downbeat slices)
            float w = std::max (0.15f, s.usefulnessScore);
            if (i % 4 == 0) w *= 1.35f; // Natural bar/downbeat bias
            pools.usableWeights.push_back (w);

            if (s.rmsEnergy >= maxRms * 0.35f || i == 0 || i % 4 == 0)
                pools.anchors.push_back (i);
            if (s.percussiveness <= 0.75f || s.estimatedPitchClass >= 0)
                pools.melodic.push_back (i);
            if (s.attackSharpness >= 0.30f || s.rmsEnergy >= maxRms * 0.30f)
                pools.fills.push_back (i);
        }
    }

    // Fallback if every slice looked quiet (e.g. very soft sample)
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

    // Repeat previous slice on stutters (classic MPC / Trap chop stutter!)
    if (role == RhythmRole::Stutter && prevSliceIdx >= 0)
        return prevSliceIdx;

    // Sequential musical phrasing: strongly favor stepping (prev + 1) so natural melodies & chords flow!
    if (prevSliceIdx >= 0 && role == RhythmRole::MainGroove && rng.chance (0.55 * (1.0 - variation * 0.40)))
    {
        const int nextSeq = (prevSliceIdx + 1) % bank.size();
        if (! bank.slices[static_cast<size_t> (nextSeq)].isSilent && ! bank.slices[static_cast<size_t> (nextSeq)].muted)
            return nextSeq;
    }

    std::vector<float> weights (sourcePool.size(), 1.0f);
    const int anchorPc = (anchorSliceIdx >= 0 && anchorSliceIdx < bank.size())
                       ? bank.slices[static_cast<size_t> (anchorSliceIdx)].estimatedPitchClass
                       : -1;

    for (size_t i = 0; i < sourcePool.size(); ++i)
    {
        const int idx = sourcePool[i];
        const auto& sl = bank.slices[static_cast<size_t> (idx)];
        float w = 0.35f + 0.65f * sl.usefulnessScore;

        if (anchorPc >= 0 && sl.estimatedPitchClass >= 0)
        {
            const int iv = ((sl.estimatedPitchClass - anchorPc) % 12 + 12) % 12;
            if (iv == 0 || iv == 5 || iv == 7 || iv == 3 || iv == 4)
                w *= 1.40f;
        }
        weights[i] = std::max (0.05f, w);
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
    // Anchor on Bar 1 ALWAYS stays grounded at 0 semitones to lock the key cleanly
    if (role == RhythmRole::Anchor && barIndex == 0)
        return 0.0f;

    // REAL HUMAN SAMPLING RULE:
    // Never randomly jump pitches mid-bar on Boom Bap / Lo-Fi / Soul / R&B / House at normal intensity!
    // Pitch changes only happen coherently on Bar 4 turnarounds, high intensity (>0.65),
    // or signature Trap (-12 dark drop) / Experimental styles.
    const bool isTurnaround = (barIndex == 3) || (role == RhythmRole::Pickup);
    float effProb = profile.pitchVariationProb;
    if (profile.style != FlipStyle::Experimental && profile.style != FlipStyle::Trap)
    {
        if (intensity < 0.62f && ! isTurnaround)
            return 0.0f;
        effProb *= (isTurnaround ? 1.0f : 0.45f) * std::max (0.0f, intensity - 0.35f);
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

    // Build beat-locked human rhythm skeleton (or preserve existing rhythm if LOCK RHYTHM is active)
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

    // Collect locked slices from SliceBank (LOCK CHOPS)
    std::vector<bool> sliceLocked (static_cast<size_t> (slices.size()), false);
    for (int i = 0; i < slices.size(); ++i)
        sliceLocked[static_cast<size_t> (i)] = slices.slices[static_cast<size_t> (i)].locked;

    // =========================================================================
    // HUMAN PRODUCER CHOP CHOREOGRAPHY:
    // Build a cohesive 4-slice motif palette [A, B, C, D] and choose one of 4
    // iconic real-world MPC flip archetypes so EVERY flip sounds intentional,
    // catchy, and genuinely human!
    // =========================================================================
    const int nSlices = slices.size();
    const auto isGoodSlice = [&] (int idx) -> bool {
        return idx >= 0 && idx < nSlices
            && ! slices.slices[static_cast<size_t> (idx)].muted
            && ! slices.slices[static_cast<size_t> (idx)].isSilent;
    };

    // Pick strong primary Hook slice A (usually from anchors)
    int sliceA = pools.anchors[static_cast<size_t> (rng.nextInt (0, static_cast<int> (pools.anchors.size()) - 1))];

    // Pick B, C, D to form a musical progression across the sample (not random noise!)
    auto pickContrasting = [&] (const std::vector<int>& avoid, int preferredOffset) -> int
    {
        // First try a clean musical phrase jump (e.g., +1 next beat, +2 half-bar, +4 next bar)
        const int cand = (sliceA + preferredOffset) % nSlices;
        if (isGoodSlice (cand) && std::find (avoid.begin(), avoid.end(), cand) == avoid.end()
            && rng.chance (0.68 - 0.30 * pat.variationAmount))
        {
            return cand;
        }
        // Otherwise pick weighted from usable slices avoiding already-chosen ones
        for (int tries = 0; tries < 24; ++tries)
        {
            const int c = pools.usable[static_cast<size_t> (rng.weightedPick (pools.usableWeights))];
            if (std::find (avoid.begin(), avoid.end(), c) == avoid.end())
                return c;
        }
        return pools.usable[static_cast<size_t> (rng.nextInt (0, static_cast<int> (pools.usable.size()) - 1))];
    };

    const int sliceB = pickContrasting ({ sliceA }, rng.chance (0.6) ? 1 : 2);
    const int sliceC = pickContrasting ({ sliceA, sliceB }, rng.chance (0.6) ? 4 : 2);
    const int sliceD = pickContrasting ({ sliceA, sliceB, sliceC }, rng.chance (0.6) ? 5 : 3);
    const int sliceTurn = pickContrasting ({ sliceA }, nSlices > 4 ? (nSlices - 1) : 1);

    // 4 Authentic Human MPC Flip Archetypes:
    // 0 = Hook-Repeat (Kanye / Dilla: A, A, B, C | A, A, B, D | A, A, B, C | A, B, C, Turn)
    // 1 = Phrase Re-Order (Alchemist / 9th Wonder: A, A+1, B, C | C, C+1, A, D | ...)
    // 2 = Call & Response (Soul / R&B / Lo-Fi: A, B | C, D | A, B | C, Turn)
    // 3 = Anchor Bounce (House / Boom Bap / Trap: A, B, A, C | A, B, A, D | ...)
    int archetype = rng.nextInt (0, 3);
    if (profile.style == FlipStyle::SoulFlip || profile.style == FlipStyle::RnB || profile.style == FlipStyle::LoFi)
        archetype = rng.chance (0.60) ? 2 : 0; // Emphasize Call & Response and Hook-Repeat!
    else if (profile.style == FlipStyle::House || profile.style == FlipStyle::Trap)
        archetype = rng.chance (0.60) ? 3 : 0; // Hypnotic Anchor-Bounce & Hook-Repeat!

    // Group slot indices by bar so each bar plays a coherent musical phrase!
    std::vector<std::vector<size_t>> barSlotIndices (static_cast<size_t> (pat.lengthBars));
    for (size_t i = 0; i < slots.size(); ++i)
    {
        const int b = std::clamp (slots[i].barIndex, 0, pat.lengthBars - 1);
        barSlotIndices[static_cast<size_t> (b)].push_back (i);
    }

    // Pre-assign coherent human slice sequence for every slot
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

            int pick = sliceA;
            if (archetype == 0)
            {
                // Hook-Repeat (A, A, B, C  /  A, A, B, D)
                if (k == 0) pick = sliceA;
                else if (k == 1 && m >= 3) pick = sliceA;
                else if (k == m - 1 && isBar4) pick = sliceTurn;
                else if (k == m - 1 && isBar2) pick = sliceD;
                else if (k == m - 1) pick = sliceC;
                else pick = sliceB;
            }
            else if (archetype == 1)
            {
                // Sequential Phrase Re-Order (lets 2 consecutive beats sing, then jumps cleanly!)
                const int phraseStart = (isBar2 || isBar4) ? sliceC : sliceA;
                if (k == 0)
                    pick = phraseStart;
                else if (k == 1 && isGoodSlice ((phraseStart + 1) % nSlices))
                    pick = (phraseStart + 1) % nSlices;
                else if (k == m - 1 && isBar4)
                    pick = sliceTurn;
                else if (k == 2)
                    pick = isBar2 ? sliceD : sliceB;
                else
                    pick = (isGoodSlice ((sliceB + 1) % nSlices) && k == 3) ? ((sliceB + 1) % nSlices) : sliceC;
            }
            else if (archetype == 2)
            {
                // Call & Response (Bar 1/3: A -> B, Bar 2: C -> D, Bar 4: C -> Turn)
                if (! isBar2 && ! isBar4)
                {
                    if (k == 0) pick = sliceA;
                    else if (k == m - 1) pick = sliceB;
                    else pick = isGoodSlice ((sliceA + 1) % nSlices) ? ((sliceA + 1) % nSlices) : sliceB;
                }
                else
                {
                    if (k == 0) pick = sliceC;
                    else if (k == m - 1) pick = isBar4 ? sliceTurn : sliceD;
                    else pick = isGoodSlice ((sliceC + 1) % nSlices) ? ((sliceC + 1) % nSlices) : sliceD;
                }
            }
            else
            {
                // Anchor-Bounce (A, B, A, C  /  A, B, A, D)
                if (k == 0 || (k == 2 && ! isBar4)) pick = sliceA;
                else if (k == 1) pick = sliceB;
                else if (k == m - 1 && isBar4) pick = sliceTurn;
                else pick = isBar2 ? sliceD : sliceC;
            }

            // High Variation (>0.70) adds occasional tasteful spice on non-anchor beats in Bars 2 & 4
            if (pat.variationAmount > 0.70f && k > 0 && (isBar2 || isBar4) && rng.chance ((pat.variationAmount - 0.65f) * 0.65f))
                pick = pools.usable[static_cast<size_t> (rng.weightedPick (pools.usableWeights))];

            assignedSlice[slotIdx] = std::clamp (pick, 0, nSlices - 1);
        }
    }

    // Optional coherent whole-bar octave shift on Bar 3/4 ONLY for Trap/Experimental at medium-high intensity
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

            // LOCK MELODY: preserve pitch contour from reference pattern
            if (request.lockMelody && referencePattern != nullptr && ! referencePattern->events.empty())
            {
                const size_t refIdx = idx % referencePattern->events.size();
                chosenPitch = referencePattern->events[refIdx].pitchOffsetSemitones;
            }

            ev.sliceIndex = chosenSlice;
            // CRITICAL RULE (Section 9): Trigger MIDI note ALWAYS identifies the slice (36 + sliceIndex),
            // NEVER shifted by pitchOffsetSemitones!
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

            // Expressive filter movement (House Bar-4 iconic filter rise; subtle warm shading elsewhere)
            float fMod = 1.0f;
            if (profile.style == FlipStyle::House && sl.barIndex == pat.lengthBars - 1)
            {
                const float ramp = static_cast<float> (sl.stepInBar) / 15.0f;
                fMod = 0.52f + 0.48f * ramp;
            }
            else if (sl.role == RhythmRole::Syncopation && rng.chance (0.25 * pat.intensityAmount))
            {
                fMod = 1.0f - rng.nextRange (0.0f, profile.filterMotionAmount);
            }
            ev.filterCutoffMod = std::clamp (fMod, 0.35f, 1.0f);

            // Keep stereo pan centered on main beats; gentle width on offbeat fills
            if (sl.role != RhythmRole::Anchor && sl.role != RhythmRole::MainGroove && profile.panSpread > 0.01f)
                ev.panOffset = std::clamp (rng.nextRange (-profile.panSpread, profile.panSpread) * pat.intensityAmount, -0.50f, 0.50f);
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
    DeterministicRng rng (request.seed ^ 0xA5A55A5A12345678ULL);

    // Musical mutation: swap 1 or 2 chop identities across the whole phrase (preserving A-B-A-C coherence!)
    const int oldSliceToSwap = mutated.events[static_cast<size_t> (rng.nextInt (0, static_cast<int> (mutated.events.size()) - 1))].sliceIndex;
    const int replacementSlice = pools.usable[static_cast<size_t> (rng.weightedPick (pools.usableWeights))];

    for (size_t i = 0; i < mutated.events.size(); ++i)
    {
        auto& ev = mutated.events[i];
        if (ev.locked)
            continue;
        if (ev.sliceIndex >= 0 && ev.sliceIndex < slices.size() && slices.slices[static_cast<size_t> (ev.sliceIndex)].locked)
            continue;
        if (i == 0 && rng.chance (0.75)) // Keep beat 1 hook grounded most of the time
            continue;

        if (ev.sliceIndex == oldSliceToSwap)
        {
            ev.sliceIndex = std::clamp (replacementSlice, 0, slices.size() - 1);
            ev.triggerMidiNote = slices.slices[static_cast<size_t> (ev.sliceIndex)].midiNote;
        }
        else if (rng.chance (0.18 + 0.15 * request.intensity))
        {
            const int newSlice = pools.usable[static_cast<size_t> (rng.weightedPick (pools.usableWeights))];
            ev.sliceIndex = std::clamp (newSlice, 0, slices.size() - 1);
            ev.triggerMidiNote = slices.slices[static_cast<size_t> (ev.sliceIndex)].midiNote;
        }
    }

    // Optional turnaround flavor on final event
    if (! mutated.events.empty() && ! mutated.events.back().locked && rng.chance (0.30 * request.intensity))
    {
        if (! request.lockMelody && rng.chance (0.4))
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
