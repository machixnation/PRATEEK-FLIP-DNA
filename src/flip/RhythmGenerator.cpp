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

    const float complexity = std::clamp (req.complexity, 0.0f, 1.0f);
    const float intensity = std::clamp (req.intensity, 0.0f, 1.0f);
    const float swing = std::clamp (req.swing, 0.50f, 0.74f);
    const float humanize = std::clamp (req.humanize, 0.0f, 1.0f);
    const double bpm = std::clamp (req.bpm, 40.0, 240.0);

    // Choose a producer-crafted human groove template matching complexity tier!
    // Low complexity (<0.32) -> Tier 0 spacious; Mid (0.32..0.72) -> Tier 1 classic MPC; High (>0.72) -> Tier 2 active
    const int desiredTier = (req.halfTime) ? 0
                          : (complexity < 0.32f ? 0 : (complexity > 0.72f ? 2 : 1));

    std::vector<size_t> candidateTemplates;
    for (size_t i = 0; i < p.grooveTemplates.size(); ++i)
    {
        if (p.grooveTemplates[i].complexityTier == desiredTier)
            candidateTemplates.push_back (i);
    }
    if (candidateTemplates.empty())
    {
        for (size_t i = 0; i < p.grooveTemplates.size(); ++i)
            candidateTemplates.push_back (i);
    }

    HumanGrooveTemplate chosenTemplate;
    if (! candidateTemplates.empty())
    {
        const size_t pick = candidateTemplates[static_cast<size_t> (rng.nextInt (0, static_cast<int> (candidateTemplates.size()) - 1))];
        chosenTemplate = p.grooveTemplates[pick];
    }
    else
    {
        chosenTemplate = { { 0.0, 1.5, 2.0, 3.5 }, { 0.0, 1.0, 2.0, 3.5 }, { 0.0, 1.5, 2.0, 3.0, 3.5 }, 0.995f, 1 };
    }

    // Helper: authentic MPC swing ONLY on offbeat 8th (&) and 16th (e/a) subdivisions!
    // Beats 1, 2, 3, 4 (0.0, 1.0, 2.0, 3.0) stay DEAD-LOCKED to the DAW grid!
    auto computeSwingOffset = [&] (double beatInBar) -> double
    {
        const double swingDepth = static_cast<double> (swing - 0.50f); // 0.0 .. 0.24
        if (swingDepth <= 0.001)
            return 0.0;

        const double frac = beatInBar - std::floor (beatInBar);
        // Classic MPC 8th-note pocket on the "&" (0.5, 1.5, 2.5, 3.5): shifts up to +0.167 beats (triplet feel at 66%!)
        if (std::abs (frac - 0.5) < 0.04)
            return swingDepth * 0.72;
        // 16th-note swing on "e" (0.25) and "a" (0.75)
        if (std::abs (frac - 0.25) < 0.04 || std::abs (frac - 0.75) < 0.04)
            return swingDepth * 0.35;
        return 0.0;
    };

    const double msToBeats = bpm / 60000.0;

    // Build genuine A - B - A - C (4-bar musical song structure!)
    for (int bar = 0; bar < numBars; ++bar)
    {
        const std::vector<double>* barBeats = &chosenTemplate.barABeats;
        if (bar % 4 == 1)
            barBeats = &chosenTemplate.barBBeats;
        else if (bar % 4 == 2)
            barBeats = &chosenTemplate.barABeats; // Bar 3 reinforces Bar 1 hook!
        else if (bar % 4 == 3)
            barBeats = ! chosenTemplate.turnaroundBeats.empty() ? &chosenTemplate.turnaroundBeats : &chosenTemplate.barBBeats;

        const int count = static_cast<int> (barBeats->size());
        for (int idx = 0; idx < count; ++idx)
        {
            const double beatInBar = std::clamp ((*barBeats)[static_cast<size_t> (idx)], 0.0, 3.875);
            const int stepInBar = std::clamp (static_cast<int> (std::round (beatInBar * 4.0)), 0, 15);
            const bool isDownbeat = (beatInBar < 0.01);
            const bool isOnBeat = (std::abs (beatInBar - std::round (beatInBar)) < 0.02);

            const double swingShift = computeSwingOffset (beatInBar);

            // CRITICAL TIMING RULE: Beat 1 ALWAYS lands at exact 0.000!
            // Subtle human pocket applies ONLY to offbeats (max +-5 ms), never dragging the downbeat!
            double microBeats = 0.0;
            if (! isDownbeat)
            {
                if (! isOnBeat)
                    microBeats += static_cast<double> (p.microTimingBiasMs) * msToBeats;
                if (humanize > 0.01f)
                {
                    const float tri = (rng.nextFloat() + rng.nextFloat() - 1.0f);
                    microBeats += static_cast<double> (tri * 5.0f * humanize) * msToBeats;
                }
            }

            RhythmRole role = RhythmRole::MainGroove;
            if (isDownbeat)
                role = RhythmRole::Anchor;
            else if (bar == numBars - 1 && idx == count - 1 && beatInBar >= 3.0)
                role = RhythmRole::Pickup;
            else if (bar % 2 == 1 && idx == count - 1)
                role = RhythmRole::Response;
            else if (! isOnBeat)
                role = RhythmRole::Syncopation;

            // Natural human MPC pad velocity dynamics (warm, consistent, punchy)
            float vel = 0.88f;
            if (role == RhythmRole::Anchor)
                vel = 0.96f;
            else if (role == RhythmRole::MainGroove)
                vel = 0.90f;
            else if (role == RhythmRole::Pickup)
                vel = 0.86f;
            else if (role == RhythmRole::Syncopation)
                vel = 0.82f;

            if (! isDownbeat)
                vel += (rng.nextFloat() * 2.0f - 1.0f) * p.velocityDynamicRange * (0.25f + 0.75f * humanize);
            vel = std::clamp (vel, 0.58f, 1.0f);

            const double exactBeat = static_cast<double> (bar * 4) + beatInBar;

            // Intentional Bar-4 Turnaround Stutter / Double-Tap Pickup ONLY (never chaotic mid-bar glitches!)
            const bool isTurnaroundPickup = (bar == numBars - 1 && idx == count - 1 && beatInBar >= 3.0);
            const bool allowStutter = isTurnaroundPickup
                                   || (p.style == FlipStyle::Experimental && ! isDownbeat && beatInBar >= 2.5);

            if (allowStutter && rng.chance (static_cast<double> (p.stutterProb) * (0.45 + 0.85 * static_cast<double> (intensity))))
            {
                const int stutterCount = (p.preferTriplets && rng.chance (0.5)) ? 3 : 2;
                const double remainingToBarEnd = std::max (0.25, 4.0 - beatInBar);
                const double subDur = std::min (remainingToBarEnd / static_cast<double> (stutterCount),
                                                (stutterCount == 3) ? (0.5 / 3.0) : 0.25);
                for (int k = 0; k < stutterCount; ++k)
                {
                    RhythmSlot st;
                    st.startBeat = std::max (0.0, exactBeat + static_cast<double> (k) * subDur);
                    st.durationBeats = subDur * 0.96;
                    st.velocity = std::clamp (vel * (0.78f + 0.11f * static_cast<float> (k)), 0.55f, 1.0f);
                    st.microTimingBeats = 0.0f;
                    st.role = RhythmRole::Stutter;
                    st.barIndex = bar;
                    st.stepInBar = stepInBar;
                    st.isStutter = true;
                    slots.push_back (st);
                }
            }
            else
            {
                RhythmSlot slot;
                slot.startBeat = std::max (0.0, exactBeat + swingShift + microBeats);
                slot.durationBeats = 1.0; // Computed cleanly below against next chop!
                slot.velocity = vel;
                slot.microTimingBeats = static_cast<float> (microBeats);
                slot.role = role;
                slot.barIndex = bar;
                slot.stepInBar = stepInBar;
                slot.isStutter = false;
                slots.push_back (slot);
            }
        }
    }

    // Optional Double-Time compression (doubles groove energy cleanly)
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

    std::sort (slots.begin(), slots.end(), [] (const RhythmSlot& a, const RhythmSlot& b) {
        return a.startBeat < b.startBeat;
    });

    // Compute seamless MPC legato durations so EVERY chop flows right into the next chop's choke!
    for (size_t i = 0; i < slots.size(); ++i)
    {
        const double nextBeat = (i + 1 < slots.size()) ? slots[i + 1].startBeat : totalBeats;
        const double gap = std::max (0.08, nextBeat - slots[i].startBeat);
        if (slots[i].isStutter)
        {
            slots[i].durationBeats = std::min (gap * 0.96, slots[i].durationBeats);
        }
        else
        {
            slots[i].durationBeats = std::max (0.12, gap * static_cast<double> (chosenTemplate.gateRatio));
        }
    }

    return slots;
}

} // namespace flipdna
