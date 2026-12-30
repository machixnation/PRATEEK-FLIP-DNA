#pragma once

#include "../core/Pattern.h"
#include <juce_audio_basics/juce_audio_basics.h>

namespace flipdna
{

struct ScheduledBlockEvent
{
    int sampleOffset = 0;
    bool isNoteOn = true;
    PatternEvent event;
};

// Converts FlipPattern <-> Standard MIDI File (SMF) and drives sample-accurate
// real-time sequencer playback synchronized to host BPM or standalone clock.
class MidiPatternGenerator
{
public:
    static constexpr int kTicksPerQuarterNote = 960;

    MidiPatternGenerator() = default;

    // Builds a standard JUCE MidiFile faithfully representing the FlipPattern.
    // Note numbers strictly identify slices (36 + sliceIndex); pitch transformations
    // remain separate metadata (and optional track text annotations).
    static juce::MidiFile buildMidiFile (const FlipPattern& pattern, double overrideBpm = 0.0);

    // Writes the FlipPattern as a .mid file to disk.
    static bool exportMidiToFile (const FlipPattern& pattern,
                                  const juce::File& targetFile,
                                  double overrideBpm = 0.0);

    // Collects all note-on and note-off events falling within [blockStartBeat, blockEndBeat)
    // wrapping cleanly modulo pattern.getTotalBeats() for seamless looping.
    static void collectBlockEvents (const FlipPattern& pattern,
                                    double blockStartBeat,
                                    double blockEndBeat,
                                    int blockNumSamples,
                                    std::vector<ScheduledBlockEvent>& outEvents);
};

} // namespace flipdna
