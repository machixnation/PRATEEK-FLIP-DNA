#include "MidiPatternGenerator.h"
#include <algorithm>
#include <cmath>

namespace flipdna
{

juce::MidiFile MidiPatternGenerator::buildMidiFile (const FlipPattern& pattern, double overrideBpm)
{
    juce::MidiFile midiFile;
    midiFile.setTicksPerQuarterNote (kTicksPerQuarterNote);

    juce::MidiMessageSequence track;
    const double bpm = std::clamp (overrideBpm > 20.0 ? overrideBpm : pattern.bpm, 40.0, 240.0);

    // Tempo & 4/4 Time Signature meta events at tick 0
    track.addEvent (juce::MidiMessage::tempoMetaEvent (static_cast<int> (std::round (60000000.0 / bpm))), 0.0);
    track.addEvent (juce::MidiMessage::timeSignatureMetaEvent (pattern.beatsPerBar, 4), 0.0);
    track.addEvent (juce::MidiMessage::textMetaEvent (3, "PRATEEK FLIP DNA - " + pattern.name), 0.0);

    const double totalBeats = pattern.getTotalBeats();
    const double tpq = static_cast<double> (kTicksPerQuarterNote);

    for (const auto& ev : pattern.events)
    {
        // Trigger note MUST strictly represent the slice identity (36 + sliceIndex), never pitch-transposed!
        const int note = std::clamp (ev.triggerMidiNote, 0, 127);
        const int channel = std::clamp (ev.midiChannel, 1, 16);
        const float vel = std::clamp (ev.velocity, 0.05f, 1.0f);

        const double startTick = std::max (0.0, ev.startBeat * tpq);
        const double endBeat = std::min (totalBeats, ev.startBeat + std::max (0.04, ev.durationBeats));
        const double endTick = std::max (startTick + 10.0, endBeat * tpq);

        track.addEvent (juce::MidiMessage::noteOn (channel, note, vel), startTick);
        track.addEvent (juce::MidiMessage::noteOff (channel, note, 0.0f), endTick);

        // Preserve non-zero pitch metadata cleanly as text meta-event without corrupting trigger note
        if (std::abs (ev.pitchOffsetSemitones) > 0.05f)
        {
            const juce::String meta = "FLIP_PITCH:" + juce::String (ev.sliceIndex) + ":" + juce::String (ev.pitchOffsetSemitones, 2);
            track.addEvent (juce::MidiMessage::textMetaEvent (1, meta), startTick);
        }
    }

    track.addEvent (juce::MidiMessage::endOfTrack(), totalBeats * tpq);
    track.updateMatchedPairs();
    midiFile.addTrack (track);
    return midiFile;
}

bool MidiPatternGenerator::exportMidiToFile (const FlipPattern& pattern,
                                             const juce::File& targetFile,
                                             double overrideBpm)
{
    const auto midiFile = buildMidiFile (pattern, overrideBpm);
    targetFile.getParentDirectory().createDirectory();
    if (targetFile.existsAsFile())
        targetFile.deleteFile();

    std::unique_ptr<juce::FileOutputStream> stream (targetFile.createOutputStream());
    if (stream == nullptr || ! stream->openedOk())
        return false;

    return midiFile.writeTo (*stream, 1);
}

void MidiPatternGenerator::collectBlockEvents (const FlipPattern& pattern,
                                               double blockStartBeat,
                                               double blockEndBeat,
                                               int blockNumSamples,
                                               std::vector<ScheduledBlockEvent>& outEvents)
{
    outEvents.clear();
    const double totalBeats = pattern.getTotalBeats();
    const double spanBeats = blockEndBeat - blockStartBeat;
    if (totalBeats <= 0.0 || spanBeats <= 0.0 || blockNumSamples <= 0 || pattern.events.empty())
        return;

    auto mapBeatToSample = [&] (double beatInLoop) -> int
    {
        // Check unwrapped position relative to blockStartBeat
        const double loopStart = std::floor (blockStartBeat / totalBeats) * totalBeats;
        for (int wrap = 0; wrap <= 1; ++wrap)
        {
            const double absBeat = loopStart + static_cast<double> (wrap) * totalBeats + beatInLoop;
            if (absBeat >= blockStartBeat - 1.0e-9 && absBeat < blockEndBeat - 1.0e-9)
            {
                const double norm = (absBeat - blockStartBeat) / spanBeats;
                return std::clamp (static_cast<int> (std::floor (norm * static_cast<double> (blockNumSamples))),
                                   0, blockNumSamples - 1);
            }
        }
        return -1;
    };

    for (const auto& ev : pattern.events)
    {
        const double onBeat = std::fmod (std::max (0.0, ev.startBeat), totalBeats);
        const int onSample = mapBeatToSample (onBeat);
        if (onSample >= 0)
        {
            ScheduledBlockEvent s;
            s.sampleOffset = onSample;
            s.isNoteOn = true;
            s.event = ev;
            outEvents.push_back (s);
        }

        const double rawOff = ev.startBeat + std::max (0.04, ev.durationBeats);
        const double offBeat = std::fmod (std::max (0.0, rawOff), totalBeats);
        const int offSample = mapBeatToSample (offBeat);
        if (offSample >= 0)
        {
            ScheduledBlockEvent s;
            s.sampleOffset = offSample;
            s.isNoteOn = false;
            s.event = ev;
            outEvents.push_back (s);
        }
    }

    // Sort by sampleOffset (note-offs before note-ons at the exact same sample)
    std::sort (outEvents.begin(), outEvents.end(), [] (const ScheduledBlockEvent& a, const ScheduledBlockEvent& b) {
        if (a.sampleOffset != b.sampleOffset)
            return a.sampleOffset < b.sampleOffset;
        return (! a.isNoteOn && b.isNoteOn);
    });
}

} // namespace flipdna
