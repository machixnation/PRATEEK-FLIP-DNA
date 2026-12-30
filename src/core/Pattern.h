#pragma once

#include "Types.h"
#include <juce_core/juce_core.h>
#include <memory>
#include <vector>

namespace flipdna
{

// Represents a single triggered slice event in a generated or edited Flip arrangement.
// IMPORTANT: triggerMidiNote identifies the slice (36 + sliceIndex) and is NEVER altered
// simply because pitchOffsetSemitones is non-zero. Pitch transformation is separate metadata.
struct PatternEvent
{
    int sliceIndex = 0;
    int triggerMidiNote = kBaseMidiNote; // 36 + sliceIndex
    int midiChannel = 1;                 // 1..16

    double startBeat = 0.0;              // Quarter-note beats from bar 1 beat 1 (0-based)
    double durationBeats = 0.5;          // Quarter-note duration
    float velocity = 0.85f;              // [0..1]

    // Musical per-event transformations (independent from triggerMidiNote!)
    float pitchOffsetSemitones = 0.0f;   // Scale-aware or chromatic pitch offset
    float filterCutoffMod = 1.0f;        // Multiplier [0.1..1.0]
    float panOffset = 0.0f;              // [-1..+1]
    float microTimingBeats = 0.0f;       // Humanization / swing offset (applied in startBeat too or tracked)
    bool reverse = false;
    bool isStutter = false;
    bool locked = false;
};

struct FlipPattern
{
    juce::String name { "Init Flip" };
    FlipStyle style = FlipStyle::BoomBap;
    uint64_t seed = 429187ULL;
    double bpm = 90.0;
    int lengthBars = 4;
    int beatsPerBar = 4;
    float swingAmount = 0.58f;       // 0.5 = straight, 0.5..0.75 = swing
    float variationAmount = 0.65f;
    float complexityAmount = 0.70f;
    float intensityAmount = 0.80f;
    float humanizeAmount = 0.15f;
    bool halfTime = false;
    bool doubleTime = false;

    std::vector<PatternEvent> events;
    uint64_t revisionId = 0;

    double getTotalBeats() const noexcept { return static_cast<double> (lengthBars * beatsPerBar); }
};

using FlipPatternSnapshotPtr = std::shared_ptr<const FlipPattern>;

struct FlipSnapshot
{
    FlipPattern pattern;
    std::vector<int> lockedSliceIndices;
    bool isFavorite = false;
    juce::String label;
};

} // namespace flipdna
