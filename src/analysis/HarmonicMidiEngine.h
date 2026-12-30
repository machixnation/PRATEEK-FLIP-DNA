#pragma once

#include "../core/Types.h"
#include "../core/SampleData.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>
#include <vector>

namespace flipdna
{

enum class ChordQuality : int
{
    Major = 0,
    Minor = 1,
    Maj7 = 2,
    Min7 = 3,
    Dom7 = 4,
    Min9 = 5,
    Maj9 = 6,
    Sus2 = 7,
    Sus4 = 8,
    Dim7 = 9,
    HalfDim7 = 10
};

struct TranscribedMidiNote
{
    int midiNote = 60;          // 24..96
    double startBeat = 0.0;     // Quarter-note beats
    double durationBeats = 0.5;
    float velocity = 0.78f;     // [0..1]
    float confidence = 0.5f;    // [0..1]
    bool isBass = false;
};

struct ChordVoicing
{
    int rootPitchClass = 0;     // 0=C .. 11=B
    ChordQuality quality = ChordQuality::Minor;
    juce::String symbol { "Cm" };
    double startBeat = 0.0;
    double durationBeats = 4.0;
    float confidence = 0.0f;    // Populated for detected chords
    std::vector<int> midiNotes; // Smooth voice-led MIDI notes (bass + upper voicing)
};

struct SuggestedProgression
{
    juce::String name;
    juce::String moodTag;
    int keyRoot = 0;
    MusicalMode mode = MusicalMode::Minor;
    std::vector<ChordVoicing> chords;
};

struct HarmonicAnalysisOutput
{
    std::vector<TranscribedMidiNote> transcribedNotes;
    std::vector<ChordVoicing> detectedChords;
    std::vector<SuggestedProgression> suggestions;
    double bpmUsed = 90.0;
    int keyRootUsed = 0;
    MusicalMode modeUsed = MusicalMode::Minor;
    bool valid = false;
};

// Real DSP Audio-to-MIDI polyphonic transcription + per-bar chord recognition
// + smooth voice-led chord progression suggestions & SMF .mid export.
class HarmonicMidiEngine
{
public:
    HarmonicMidiEngine() = default;

    // Runs full audio-to-MIDI note transcription, per-bar chord recognition,
    // and generates 4 curated key-matched chord progressions.
    HarmonicAnalysisOutput analyze (const SampleData& sample,
                                    double bpm,
                                    int targetKeyRoot,
                                    MusicalMode targetMode,
                                    FlipStyle style,
                                    const std::atomic<bool>* cancelFlag = nullptr) const;

    // Regenerates 4 tailored chord progression suggestions when target key, mode, or style changes
    // (fast — no FFT re-scan required!).
    std::vector<SuggestedProgression> generateSuggestions (int keyRoot,
                                                           MusicalMode mode,
                                                           FlipStyle style,
                                                           const std::vector<ChordVoicing>& detectedChords,
                                                           double totalBeats = 16.0) const;

    // Standard MIDI File builders & disk exporters
    static juce::MidiFile buildTranscribedMidiFile (const std::vector<TranscribedMidiNote>& notes,
                                                    double bpm,
                                                    const juce::String& trackName = "Sample MIDI");

    static juce::MidiFile buildChordProgressionMidiFile (const SuggestedProgression& progression,
                                                         double bpm);

    static bool exportTranscribedMidi (const std::vector<TranscribedMidiNote>& notes,
                                       double bpm,
                                       const juce::File& targetFile,
                                       const juce::String& trackName = "Sample MIDI");

    static bool exportChordProgressionMidi (const SuggestedProgression& progression,
                                            double bpm,
                                            const juce::File& targetFile);

    static juce::String getChordSymbol (int rootPc, ChordQuality quality, bool useFlats = false);
    static std::vector<int> buildVoicing (int rootPc, ChordQuality quality, int prevTopNote = 67);
    static std::vector<ChordVoicing> transposeChords (const std::vector<ChordVoicing>& chords,
                                                      int semitoneShift,
                                                      bool useFlats);
    static std::vector<TranscribedMidiNote> transposeNotes (const std::vector<TranscribedMidiNote>& notes,
                                                            int semitoneShift);

private:
    std::vector<TranscribedMidiNote> transcribeAudio (const SampleData& sample,
                                                      double bpm,
                                                      const std::atomic<bool>* cancelFlag) const;

    std::vector<ChordVoicing> detectBarChords (const SampleData& sample,
                                               double bpm,
                                               const std::atomic<bool>* cancelFlag) const;
};

} // namespace flipdna
