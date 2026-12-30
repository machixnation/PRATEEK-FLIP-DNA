#include "RhythmGenerator.h"
#include <algorithm>
#include <cmath>

namespace flipdna
{

std::vector<RhythmSlot> RhythmGenerator::generate (const RhythmRequest& req, DeterministicRng& rng) const
{
    std::vector<RhythmSlot> slots;
    const int numBars = std::clamp (req.lengthBars, 1, 8);
    const auto& p = req.profile;

    const float complexity = std::clamp (req.complexity, 0.05f, 1.0f);
    const float intensity = std::clamp (req.intensity, 0.05f, 1.0f);
    const float swing = std::clamp (req.swing, 0.50f, 0.74f);
    const float humanize = std::clamp (req.humanize, 0.0f, 1.0f);
    const double bpm = std::clamp (req.bpm, 40.0, 240.0);

    // Step density target per bar
    const int targetSteps = std::clamp (
        static_cast<int> (std::round (p.minStepsPerBar + complexity * static_cast<float> (p.maxStepsPerBar - p.minStepsPerBar))),
        2, 14);

    // Pre-generate Bar 1 (Call motif) step mask so Bar 3 can repeat it coherently
    std::array<bool, 16> bar1Mask {};
    std::array<bool, 16> bar2Mask {};

    auto generateBarMask = [&] (const std::array<float, 16>& weights, int stepsTarget, bool isTurnaround)
    {
        std::array<bool, 16> mask {};
        mask[0] = true; // Bar downbeat anchor (almost always grounded)

        int placed = 1;
        // Sample candidate steps by weight without clustering excessively
        for (int attempt = 0; attempt < 48 && placed < stepsTarget; ++attempt)
        {
            std::vector<float> candidateWeights (16, 0.0f);
            for (int s = 1; s < 16; ++s)
            {
                if (mask[static_cast<size_t> (s)])
                    continue;
                float w = weights[static_cast<size_t> (s)];
                // Reduce adjacent 16th-note crowding for long-phrase styles
                if (p.preferLongPhrases && (mask[static_cast<size_t> (s - 1)] || (s < 15 && mask[static_cast<size_t> (s + 1)])))
                    w *= 0.22f;
                // Encourage bar-end pickups on turnaround bars
                if (isTurnaround && s >= 12)
                    w *= 1.45f;
                // Half-time styles emphasize beats 1 and 3 (steps 0 and 8) and space elsewhere
                if ((req.halfTime || p.preferHalfTime) && (s % 4 == 1 || s % 4 == 3))
                    w *= 0.65f;
                candidateWeights[static_cast<size_t> (s)] = w;
            }
            const int chosen = rng.weightedPick (candidateWeights);
            if (chosen > 0 && chosen < 16 && ! mask[static_cast<size_t> (chosen)])
            {
                // Apply rest probability to preserve musical breathing room
                if (! rng.chance (p.restProbability * (1.0f - complexity * 0.45f)))
                {
                    mask[static_cast<size_t> (chosen)] = true;
                    ++placed;
                }
            }
        }
        return mask;
    };

    bar1Mask = generateBarMask (p.barAWeights, targetSteps, false);
    bar2Mask = generateBarMask (p.barBWeights, targetSteps, false);

    // Helper: swing offset in beats for odd 16th / 8th subdivisions
    auto computeSwingOffset = [&] (int stepInBar) -> double
    {
        const double swingDepth = static_cast<double> (swing - 0.50f); // 0 .. 0.24
        if (stepInBar % 2 == 1)
            return swingDepth * 0.25; // Swings odd 16th notes
        if (p.preferTriplets && (stepInBar % 4 == 2))
            return swingDepth * 0.30; // Subtle 8th-note jazz/boom-bap pocket
        return 0.0;
    };

    const double msToBeats = bpm / 60000.0;

    for (int bar = 0; bar < numBars; ++bar)
    {
        std::array<bool, 16> mask {};
        if (bar == 0)
        {
            mask = bar1Mask;
        }
        else if (bar == 1)
        {
            mask = bar2Mask;
        }
        else if (bar == 2)
        {
            // Bar 3: reinforce Bar 1 motif (A - B - A' - C musical form!)
            if (rng.chance (p.repeatPhraseProb))
            {
                mask = bar1Mask;
                // Slight tasteful 1-step variation in Bar 3
                if (rng.chance (0.45 * intensity))
                {
                    const int modStep = rng.nextInt (6, 15);
                    mask[static_cast<size_t> (modStep)] = ! mask[static_cast<size_t> (modStep)];
                }
            }
            else
            {
                mask = generateBarMask (p.barAWeights, targetSteps, false);
            }
        }
        else
        {
            // Bar 4 (Turnaround): start like Bar 2, build expressive turnaround fill in beats 3-4
            mask = bar2Mask;
            if (rng.chance (0.70))
            {
                auto turn = generateBarMask (p.barBWeights, std::min (13, targetSteps + 1), true);
                for (int s = 8; s < 16; ++s)
                    mask[static_cast<size_t> (s)] = turn[static_cast<size_t> (s)];
            }
        }

        // Convert active 16th steps into RhythmSlots
        for (int s = 0; s < 16; ++s)
        {
            if (! mask[static_cast<size_t> (s)])
                continue;

            const double baseBeat = static_cast<double> (bar * 4) + static_cast<double> (s) * 0.25;
            const double swingShift = computeSwingOffset (s);

            // Microtiming: style pocket + deterministic humanize jitter
            double microBeats = static_cast<double> (p.microTimingBiasMs) * msToBeats;
            if (s > 0 && humanize > 0.01f)
            {
                // Approximate triangular Gaussian jitter in [-12ms .. +12ms] * humanize
                const float tri = (rng.nextFloat() + rng.nextFloat() - 1.0f);
                microBeats += static_cast<double> (tri * 12.0f * humanize) * msToBeats;
            }

            RhythmRole role = RhythmRole::MainGroove;
            if (s == 0)
                role = RhythmRole::Anchor;
            else if (s == 8 && (bar % 2 == 0))
                role = RhythmRole::MainGroove;
            else if (bar % 2 == 1 && s >= 12)
                role = RhythmRole::Pickup;
            else if (bar % 2 == 1)
                role = RhythmRole::Response;
            else if (s % 2 == 1)
                role = (rng.chance (0.35)) ? RhythmRole::Ghost : RhythmRole::Syncopation;

            // Dynamic musical velocity contouring
            float vel = 0.84f;
            if (role == RhythmRole::Anchor)
                vel = 0.96f;
            else if (role == RhythmRole::MainGroove)
                vel = 0.86f;
            else if (role == RhythmRole::Pickup)
                vel = 0.82f;
            else if (role == RhythmRole::Ghost)
                vel = 0.56f;
            else if (role == RhythmRole::Syncopation)
                vel = 0.76f;

            vel += (rng.nextFloat() * 2.0f - 1.0f) * p.velocityDynamicRange * (0.35f + 0.65f * humanize);
            vel = std::clamp (vel, 0.35f, 1.0f);

            // Stutter / Ratchet injection (e.g. Trap 1/32 or triplet rolls, House disco repeats, Experimental glitches)
            const bool allowStutterHere = (s >= 10 || p.style == FlipStyle::Experimental || p.style == FlipStyle::House);
            if (allowStutterHere && role != RhythmRole::Anchor
                && rng.chance (p.stutterProb * intensity * (bar == numBars - 1 ? 1.5 : 0.85)))
            {
                const int stutterCount = (p.preferTriplets && rng.chance (0.55)) ? 3 : 2;
                const double subDur = (stutterCount == 3) ? (0.25 / 3.0) : 0.125;
                for (int k = 0; k < stutterCount; ++k)
                {
                    RhythmSlot st;
                    st.startBeat = std::max (0.0, baseBeat + swingShift + static_cast<double> (k) * subDur);
                    st.durationBeats = subDur * 0.95;
                    st.velocity = std::clamp (vel * (0.72f + 0.14f * static_cast<float> (k)), 0.40f, 1.0f);
                    st.microTimingBeats = static_cast<float> (microBeats * 0.25);
                    st.role = RhythmRole::Stutter;
                    st.barIndex = bar;
                    st.stepInBar = s;
                    st.isStutter = true;
                    slots.push_back (st);
                }
            }
            else
            {
                RhythmSlot slot;
                slot.startBeat = std::max (0.0, baseBeat + swingShift + microBeats);
                slot.durationBeats = 0.5; // Computed precisely below against next event
                slot.velocity = vel;
                slot.microTimingBeats = static_cast<float> (microBeats);
                slot.role = role;
                slot.barIndex = bar;
                slot.stepInBar = s;
                slot.isStutter = false;
                slots.push_back (slot);
            }
        }
    }

    // Optional Double-Time compression (adds energized 2nd half groove) or Half-Time spaciousness
    const double totalBeats = static_cast<double> (numBars * 4);
    if (req.doubleTime && slots.size() > 2)
    {
        std::vector<RhythmSlot> doubled;
        for (const auto& sl : slots)
        {
            if (sl.startBeat < totalBeats * 0.5)
            {
                auto a = sl;
                a.startBeat *= 0.5;
                doubled.push_back (a);
                auto b = a;
                b.startBeat += totalBeats * 0.5;
                b.barIndex = static_cast<int> (b.startBeat / 4.0);
                doubled.push_back (b);
            }
        }
        if (! doubled.empty())
            slots = std::move (doubled);
    }

    // Sort chronologically & compute musical durations so slices breathe cleanly without ugly overlaps
    std::sort (slots.begin(), slots.end(), [] (const RhythmSlot& a, const RhythmSlot& b) {
        return a.startBeat < b.startBeat;
    });

    for (size_t i = 0; i < slots.size(); ++i)
    {
        const double nextBeat = (i + 1 < slots.size()) ? slots[i + 1].startBeat : totalBeats;
        const double gap = std::max (0.0625, nextBeat - slots[i].startBeat);
        if (slots[i].isStutter)
        {
            slots[i].durationBeats = std::min (gap * 0.96, slots[i].durationBeats);
        }
        else if (p.preferLongPhrases)
        {
            slots[i].durationBeats = gap * 0.98;
        }
        else if (p.fourOnFloorSyncopation)
        {
            // Punchy house gate length with subtle breath
            slots[i].durationBeats = std::min (gap * 0.88, 0.75);
        }
        else
        {
            // Musical legato-with-pocket gate (85%..96% of inter-onset interval)
            const double gate = rng.chance (p.restProbability * 0.5) ? 0.65 : 0.94;
            slots[i].durationBeats = std::max (0.09, gap * gate);
        }
    }

    return slots;
}

} // namespace flipdna
