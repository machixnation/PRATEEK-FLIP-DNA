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

    for (int i = 0; i < n; ++i)
    {
        const auto& s = bank.slices[static_cast<size_t> (i)];
        if (s.muted)
            continue;
        if (! s.isSilent && s.usefulnessScore >= 0.12f)
        {
            pools.usable.push_back (i);
            pools.usableWeights.push_back (std::max (0.1f, s.usefulnessScore));
            if (s.attackSharpness >= 0.45f || s.rmsEnergy >= 0.08f || i == 0)
                pools.anchors.push_back (i);
            if (s.percussiveness <= 0.65f || s.estimatedPitchClass >= 0)
                pools.melodic.push_back (i);
            if (s.attackSharpness >= 0.35f || s.getLengthSamples() < 44100)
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
            default:                      return pools.usable;
        }
    }();

    if (sourcePool.empty())
        return pools.usable.front();

    // Repeat previous slice on stutters (classic MPC / Trap chop stutter!)
    if (role == RhythmRole::Stutter && prevSliceIdx >= 0)
        return prevSliceIdx;

    // Coherent musical motion: sometimes step sequentially (prev + 1) to preserve natural phrasing
    if (prevSliceIdx >= 0 && role == RhythmRole::MainGroove && rng.chance (0.38 * (1.0 - variation * 0.55)))
    {
        const int nextSeq = (prevSliceIdx + 1) % bank.size();
        if (! bank.slices[static_cast<size_t> (nextSeq)].isSilent && ! bank.slices[static_cast<size_t> (nextSeq)].muted)
            return nextSeq;
    }

    // Weight candidates by usefulness, mild avoidance of monotonous repeats (except anchors),
    // and harmonic affinity with anchor slice
    std::vector<float> weights (sourcePool.size(), 1.0f);
    const int anchorPc = (anchorSliceIdx >= 0 && anchorSliceIdx < bank.size())
                       ? bank.slices[static_cast<size_t> (anchorSliceIdx)].estimatedPitchClass
                       : -1;

    for (size_t i = 0; i < sourcePool.size(); ++i)
    {
        const int idx = sourcePool[i];
        const auto& sl = bank.slices[static_cast<size_t> (idx)];
        float w = 0.35f + 0.65f * sl.usefulnessScore;

        // Discourage immediate mechanical repetition on melodic hits unless variation is very low
        if (idx == prevSliceIdx && role != RhythmRole::Anchor)
            w *= (0.20f + 0.30f * (1.0f - variation));

        // Mild harmonic boost when slice pitch class is consonant (unison, 4th, 5th, 3rd) with anchor
        if (anchorPc >= 0 && sl.estimatedPitchClass >= 0)
        {
            const int iv = ((sl.estimatedPitchClass - anchorPc) % 12 + 12) % 12;
            if (iv == 0 || iv == 5 || iv == 7 || iv == 3 || iv == 4)
                w *= 1.32f;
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
    // Anchor on Bar 1 stays grounded at 0 semitones to establish tonal center cleanly
    if (role == RhythmRole::Anchor && barIndex == 0)
        return 0.0f;

    const double prob = static_cast<double> (profile.pitchVariationProb * (0.35f + 0.85f * intensity));
    if (! rng.chance (prob) || profile.preferredPitchOffsets.empty())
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

    // STEP 1 & 2: Analyze & categorize musically useful slices
    const auto pools = categorizeSlices (slices);
    const auto profile = StyleEngine::getProfile (request.style);
    DeterministicRng rng (request.seed ^ (static_cast<uint64_t> (request.style) * 0x9E3779B97F4A7C15ULL));

    // STEP 3: Build rhythm skeleton (or preserve existing rhythm if LOCK RHYTHM is active)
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

    // Collect locked slice indices from SliceBank (LOCK CHOPS)
    std::vector<bool> sliceLocked (static_cast<size_t> (slices.size()), false);
    for (int i = 0; i < slices.size(); ++i)
        sliceLocked[static_cast<size_t> (i)] = slices.slices[static_cast<size_t> (i)].locked;

    // Choose primary tonal/rhythmic anchor slice for Bar 1 beat 1
    int primaryAnchor = pools.anchors[static_cast<size_t> (rng.nextInt (0, static_cast<int> (pools.anchors.size()) - 1))];

    // Choose a cohesive "core palette" of 3..6 slices for the arrangement so the flip sounds
    // like an intentional composition rather than random slicing across 16 unrelated regions.
    const int paletteSize = std::clamp (
        static_cast<int> (std::round (3.0f + pat.variationAmount * 5.0f)),
        2, std::max (2, static_cast<int> (pools.usable.size())));

    CategorizedSlices focusedPools = pools;
    if (static_cast<int> (pools.usable.size()) > paletteSize)
    {
        std::vector<int> chosenSet;
        chosenSet.push_back (primaryAnchor);
        // Include any locked slices in the palette automatically
        for (int i = 0; i < slices.size(); ++i)
            if (sliceLocked[static_cast<size_t> (i)] && std::find (chosenSet.begin(), chosenSet.end(), i) == chosenSet.end())
                chosenSet.push_back (i);

        for (int attempt = 0; attempt < 64 && static_cast<int> (chosenSet.size()) < paletteSize; ++attempt)
        {
            const int c = pools.usable[static_cast<size_t> (rng.weightedPick (pools.usableWeights))];
            if (std::find (chosenSet.begin(), chosenSet.end(), c) == chosenSet.end())
                chosenSet.push_back (c);
        }
        focusedPools.usable = chosenSet;
        focusedPools.melodic = chosenSet;
        focusedPools.fills = chosenSet;
    }

    // STEP 4, 5, 6, 7, 8: Populate events with phrase memory (Bar 1 motif echoed in Bar 3!)
    std::vector<int> bar1SliceMemory (16, -1);
    std::vector<float> bar1PitchMemory (16, 0.0f);
    int prevSliceIdx = -1;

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

        // Check if a locked event exists at a matching beat in referencePattern (LOCK CHOPS)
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
            // Bar 3 echoes Bar 1's motif cleanly for unmistakable musical structure!
            int chosenSlice = -1;
            float chosenPitch = 0.0f;

            if (sl.barIndex == 2 && sl.stepInBar >= 0 && sl.stepInBar < 16
                && bar1SliceMemory[static_cast<size_t> (sl.stepInBar)] >= 0
                && rng.chance (profile.repeatPhraseProb * (1.0 - pat.variationAmount * 0.25)))
            {
                chosenSlice = bar1SliceMemory[static_cast<size_t> (sl.stepInBar)];
                chosenPitch = bar1PitchMemory[static_cast<size_t> (sl.stepInBar)];
            }
            else if (sl.barIndex == 0 && sl.role == RhythmRole::Anchor)
            {
                chosenSlice = primaryAnchor;
                chosenPitch = 0.0f;
            }
            else
            {
                chosenSlice = pickMusicalSlice (focusedPools, slices, sl.role, prevSliceIdx, primaryAnchor, pat.variationAmount, rng);
                chosenPitch = pickMusicalPitchOffset (profile, request, sl.role, sl.barIndex, pat.intensityAmount, rng);
            }

            // LOCK MELODY: preserve pitch contour from reference pattern while refreshing rhythm & slices
            if (request.lockMelody && referencePattern != nullptr && ! referencePattern->events.empty())
            {
                const size_t refIdx = idx % referencePattern->events.size();
                chosenPitch = referencePattern->events[refIdx].pitchOffsetSemitones;
            }

            chosenSlice = std::clamp (chosenSlice, 0, slices.size() - 1);
            ev.sliceIndex = chosenSlice;
            // CRITICAL RULE (Section 9): Trigger MIDI note ALWAYS identifies the slice (36 + sliceIndex),
            // NEVER shifted by pitchOffsetSemitones!
            ev.triggerMidiNote = slices.slices[static_cast<size_t> (chosenSlice)].midiNote;
            ev.pitchOffsetSemitones = chosenPitch;

            // Controlled reverse chops (never on Bar 1 beat 1 anchor so groove stays grounded)
            if (! (sl.barIndex == 0 && sl.role == RhythmRole::Anchor) && ! sl.isStutter)
                ev.reverse = rng.chance (profile.reverseProb * pat.intensityAmount);

            // Expressive filter movement (e.g. House bar-4 filter opening, Lo-Fi warm ghost notes)
            float fMod = 1.0f;
            if (profile.style == FlipStyle::House && sl.barIndex == pat.lengthBars - 1)
            {
                const float ramp = static_cast<float> (sl.stepInBar) / 15.0f;
                fMod = 0.45f + 0.55f * ramp;
            }
            else if (sl.role == RhythmRole::Ghost)
            {
                fMod = 1.0f - profile.filterMotionAmount * 0.65f;
            }
            else if (rng.chance (0.35 * pat.intensityAmount))
            {
                fMod = 1.0f - rng.nextRange (0.0f, profile.filterMotionAmount);
            }
            ev.filterCutoffMod = std::clamp (fMod, 0.20f, 1.0f);

            // Stereo chop pan spread (anchors stay centered for solid low-end punch)
            if (sl.role != RhythmRole::Anchor && profile.panSpread > 0.01f)
                ev.panOffset = std::clamp (rng.nextRange (-profile.panSpread, profile.panSpread) * pat.intensityAmount, -0.75f, 0.75f);

            // Record Bar 1 motif memory
            if (sl.barIndex == 0 && sl.stepInBar >= 0 && sl.stepInBar < 16 && ! sl.isStutter)
            {
                bar1SliceMemory[static_cast<size_t> (sl.stepInBar)] = chosenSlice;
                bar1PitchMemory[static_cast<size_t> (sl.stepInBar)] = chosenPitch;
            }
        }

        prevSliceIdx = ev.sliceIndex;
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

    const float mutateRate = std::clamp (0.25f + 0.30f * request.intensity, 0.20f, 0.55f);

    for (size_t i = 0; i < mutated.events.size(); ++i)
    {
        auto& ev = mutated.events[i];
        if (ev.locked)
            continue;
        if (ev.sliceIndex >= 0 && ev.sliceIndex < slices.size() && slices.slices[static_cast<size_t> (ev.sliceIndex)].locked)
            continue;
        if (i == 0 && rng.chance (0.75)) // Keep beat 1 anchor most of the time for groove continuity
            continue;

        if (rng.chance (mutateRate))
        {
            const int action = rng.nextInt (0, 3);
            if (action == 0 || action == 1)
            {
                // Swap to a new musical slice
                const int newSlice = pools.usable[static_cast<size_t> (rng.weightedPick (pools.usableWeights))];
                ev.sliceIndex = std::clamp (newSlice, 0, slices.size() - 1);
                ev.triggerMidiNote = slices.slices[static_cast<size_t> (ev.sliceIndex)].midiNote;
            }
            else if (action == 2 && ! request.lockMelody)
            {
                // Musical pitch shift mutation
                ev.pitchOffsetSemitones = pickMusicalPitchOffset (profile, request, RhythmRole::Response,
                                                                  static_cast<int> (ev.startBeat / 4.0), request.intensity, rng);
            }
            else
            {
                // Subtle reverse or filter/velocity mutation
                if (rng.chance (0.45))
                    ev.reverse = ! ev.reverse;
                else
                    ev.filterCutoffMod = std::clamp (rng.nextRange (0.45f, 1.0f), 0.25f, 1.0f);
            }
        }
    }

    return mutated;
}

FlipPattern FlipEngine::surpriseMe (const SliceBank& slices,
                                    const FlipRequest& request,
                                    uint64_t newRevisionId) const
{
    FlipRequest bold = request;
    bold.variation = std::clamp (request.variation + 0.22f, 0.55f, 1.0f);
    bold.complexity = std::clamp (request.complexity + 0.18f, 0.50f, 1.0f);
    bold.intensity = std::clamp (request.intensity + 0.20f, 0.65f, 1.0f);
    auto pat = generateFlip (slices, bold, newRevisionId);
    pat.name = "Surprise " + getStyleName (bold.style) + " #" + juce::String (static_cast<juce::int64> (bold.seed % 10000ULL));
    return pat;
}

void FlipEngine::pushHistory (const FlipPattern& pattern, const juce::String& label)
{
    // Truncate redo tail if branching from middle of history
    if (historyIndex >= 0 && historyIndex + 1 < static_cast<int> (history.size()))
        history.erase (history.begin() + (historyIndex + 1), history.end());

    FlipSnapshot snap;
    snap.pattern = pattern;
    snap.label = label.isNotEmpty() ? label : pattern.name;
    history.push_back (std::move (snap));

    if (history.size() > kMaxHistory)
        history.erase (history.begin());

    historyIndex = static_cast<int> (history.size()) - 1;

    // Keep current A/B slot synced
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
