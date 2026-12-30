#pragma once

#include "StyleEngine.h"
#include "../core/DeterministicRng.h"
#include <vector>

namespace flipdna
{

enum class RhythmRole : int
{
    Anchor = 0,      // Bar downbeats / structural hits
    MainGroove = 1,  // Primary beat/offbeat pulse
    Response = 2,    // Call-and-response contrast (bars 2 & 4)
    Syncopation = 3, // Offbeat bounce
    Pickup = 4,      // Bar-end turnaround / lead-in
    Stutter = 5,     // Rapid 1/32 or triplet ratchet
    Ghost = 6        // Quiet dynamic punctuation
};

struct RhythmSlot
{
    double startBeat = 0.0;
    double durationBeats = 0.5;
    float velocity = 0.85f;
    float microTimingBeats = 0.0f;
    RhythmRole role = RhythmRole::MainGroove;
    int barIndex = 0;
    int stepInBar = 0; // 0..15 (16th grid index)
    bool isStutter = false;
};

struct RhythmRequest
{
    StyleProfile profile;
    int lengthBars = 4;
    double bpm = 90.0;
    float complexity = 0.70f;
    float swing = 0.58f;
    float humanize = 0.15f;
    float intensity = 0.80f;
    bool halfTime = false;
    bool doubleTime = false;
};

class RhythmGenerator
{
public:
    RhythmGenerator() = default;

    // Generates a musically coherent multi-bar rhythmic skeleton with swing,
    // call-and-response bar structure, stutters, rests, and non-overlapping durations.
    std::vector<RhythmSlot> generate (const RhythmRequest& req, DeterministicRng& rng) const;
};

} // namespace flipdna
