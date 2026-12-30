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

    // Choose a producer-crafted human groove template matching complexity tier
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
        chosenTemplate = { { 0.0, 1.5, 2.0, 3.5 }, { 0.0, 1.0, 2.0, 3.5 }, { 0.0, 1.5, 2.0, 3.0, 3.5 }, 0.995f, 1, true, false, false };
    }

    // Authentic MPC 3000 / J Dilla Swing:
    // Applies ONLY to offbeat 8th (&) and 16th (e/a) subdivisions!
    // Beats 1, 2, 3, 4 (0.0, 1.0, 2.0, 3.0) stay DEAD-LOCKED to the DAW grid!
    auto computeSwingOffset = [&] (double beatInBar) -> double
    {
        const double swingDepth = static_cast<double> (swing - 0.50f); // 0.0 .. 0.24
        if (swingDepth <= 0.001)
            return 0.0;

        const double frac = beatInBar - std::floor (beatInBar);
        // Classic MPC 3000 8th-note pocket on the "&" (0.5, 1.5, 2.5, 3.5):
        // At 58% -> warm boom-bap bounce; at 61-63% -> Dilla "drunk" quintet pocket; at 66% -> true jazz triplet!
        if (std::abs (frac - 0.5) < 0.04)
            return swingDepth * 0.78;
        // 16th-note swing on "e" (0.25) and "a" (0.75)
        if (std::abs (frac - 0.25) < 0.04 || std::abs (frac - 0.75) < 0.04)
            return swingDepth * 0.40;
        return 0.0;
    };

    const double msToBeats = bpm / 60000.0;

    // Build genuine A - B - A - C (4-bar song structure!)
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

            // CRITICAL TIMING RULE:
            // Beat 1 (0.0) ALWAYS locks to exact 0.000 so the flip hits dead-on with the DAW's kick!
            // Subtle Dilla laid-back pocket applies ONLY to offbeats (max +-6 ms humanize).
            double microBeats = 0.0;
            if (! isDownbeat)
            {
                if (! isOnBeat)
                    microBeats += static_cast<double> (p.microTimingBiasMs) * msToBeats;
                if (humanize > 0.01f)
                {
                    const float tri = (rng.nextFloat() + rng.nextFloat() - 1.0f);
                    microBeats += static_cast<double> (tri * 6.0f * humanize) * msToBeats;
                }
            }

            // Detect J Dilla rapid pickup-tap pairs (e.g., 0.0->0.5->1.0 or 3.25->3.5)
            const double nextInBar = (idx + 1 < count) ? (*barBeats)[static_cast<size_t> (idx + 1)] : 4.0;
            const bool isDillaQuickTap = chosenTemplate.dillaPickupTap && ! isDownbeat && (nextInBar - beatInBar <= 0.55);

            RhythmRole role = RhythmRole::MainGroove;
            if (isDownbeat)
                role = RhythmRole::Anchor;
            else if (bar == numBars - 1 && idx == count - 1 && beatInBar >= 3.0)
                role = RhythmRole::Pickup;
            else if (isDillaQuickTap && beatInBar >= 3.0)
                role = RhythmRole::Ghost; // Rising-velocity Dilla pickup ghost tap!
            else if (bar % 2 == 1 && idx == count - 1)
                role = RhythmRole::Response;
            else if (! isOnBeat)
                role = RhythmRole::Syncopation;

            // Genre-authentic human MPC velocity contouring!
            float vel = 0.88f;
            if (chosenTemplate.houseSidechainContour)
            {
                // French-House / Kaytranada kick-ducked sidechain feel: blooms on the "&" offbeats!
                vel = isOnBeat ? 0.78f : 0.96f;
                if (isDownbeat) vel = 0.86f;
            }
            else if (role == RhythmRole::Anchor)
            {
                vel = 0.96f;
            }
            else if (role == RhythmRole::Ghost)
            {
                // Signature J Dilla rising pickup tap ("ch-CHOP!")
                vel = 0.72f;
            }
            else if (role == RhythmRole::MainGroove)
            {
                vel = 0.90f;
            }
            else if (role == RhythmRole::Pickup)
            {
                vel = 0.88f;
            }
            else if (role == RhythmRole::Syncopation)
            {
                vel = 0.82f;
            }

            if (! isDownbeat)
                vel += (rng.nextFloat() * 2.0f - 1.0f) * p.velocityDynamicRange * (0.25f + 0.75f * humanize);
            vel = std::clamp (vel, 0.58f, 1.0f);

            const double exactBeat = static_cast<double> (bar * 4) + beatInBar;

            // Intentional Bar-4 Turnaround Stutter / Trap Triplet Roll ONLY (never mid-bar garbage!)
            const bool isTurnaroundPickup = (bar == numBars - 1 && idx == count - 1 && beatInBar >= 3.0);
            const bool allowStutter = isTurnaroundPickup
                                   || (p.style == FlipStyle::Experimental && ! isDownbeat && beatInBar >= 2.5);

            if (allowStutter && rng.chance (static_cast<double> (p.stutterProb) * (0.45 + 0.85 * static_cast<double> (intensity))))
            {
                const int stutterCount = (p.preferTriplets && rng.chance (0.55)) ? 3 : 2;
                const double remainingToBarEnd = std::max (0.25, 4.0 - beatInBar);
                const double subDur = std::min (remainingToBarEnd / static_cast<double> (stutterCount),
                                                (stutterCount == 3) ? (0.5 / 3.0) : 0.25);
                for (int k = 0; k < stutterCount; ++k)
                {
                    RhythmSlot st;
                    st.startBeat = std::max (0.0, exactBeat + static_cast<double> (k) * subDur);
                    st.durationBeats = subDur * 0.96;
                    // Rising velocity into Beat 1 slam!
                    st.velocity = std::clamp (vel * (0.74f + 0.13f * static_cast<float> (k)), 0.55f, 1.0f);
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

    // Optional Double-Time compression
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

    // Compute seamless MPC legato choke durations + signature No I.D. Bar-4 breathing pull-back!
    for (size_t i = 0; i < slots.size(); ++i)
    {
        const double nextBeat = (i + 1 < slots.size()) ? slots[i + 1].startBeat : totalBeats;
        const double gap = std::max (0.08, nextBeat - slots[i].startBeat);
        if (slots[i].isStutter)
        {
            slots[i].durationBeats = std::min (gap * 0.96, slots[i].durationBeats);
        }
        else if (chosenTemplate.noIdBreathDrop && i == slots.size() - 1 && gap >= 0.75)
        {
            // Signature No I.D. Bar-4 Pull-Back: leaves a crisp, dramatic breath right before Bar 1 slams back in!
            slots[i].durationBeats = std::max (0.45, gap * 0.74);
        }
        else if (chosenTemplate.premierStabGate && gap <= 0.60)
        {
            // Signature DJ Premier / Dr. Dre crisp stab-and-space on short hits (creates rhythmic MPC 60 bounce!)
            slots[i].durationBeats = std::max (0.14, gap * 0.80);
        }
        else
        {
            slots[i].durationBeats = std::max (0.12, gap * static_cast<double> (chosenTemplate.gateRatio));
        }
    }

    return slots;
}

} // namespace flipdna
