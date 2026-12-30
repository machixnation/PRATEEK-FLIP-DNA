#pragma once

#include "../plugin/MainProcessor.h"
#include "FlipLookAndFeel.h"

namespace flipdna
{

// Sleek miniature external-drag MIDI chip (for dragging Sample MIDI or any Suggested Chord Progression into a DAW)
class MidiDragChip : public juce::Component,
                     public juce::SettableTooltipClient
{
public:
    MidiDragChip (const juce::String& labelText,
                  std::function<juce::File()> prepareFileFn,
                  std::function<void()> onClickSaveFn);

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent&) override { dragStarted = false; }
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { hovered = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hovered = false; repaint(); }

private:
    juce::String text;
    std::function<juce::File()> prepareFile;
    std::function<void()> onClickSave;
    bool hovered = false;
    bool dragStarted = false;
};

// Interactive piano-roll preview of the sample's transcribed Audio-to-MIDI notes
class TranscribedPianoRoll : public juce::Component
{
public:
    void setNotes (const std::vector<TranscribedMidiNote>& newNotes);
    void paint (juce::Graphics& g) override;

private:
    std::vector<TranscribedMidiNote> notes;
};

// Full Sample Audio-to-MIDI & Chord Progression Suggestions Panel
class ChordsMidiPanel : public juce::Component
{
public:
    explicit ChordsMidiPanel (MainProcessor& proc);
    ~ChordsMidiPanel() override;

    void refresh();
    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    void saveSampleMidi();
    void saveProgressionMidi (int progIndex);

    MainProcessor& processor;
    std::shared_ptr<const HarmonicAnalysisOutput> analysis;
    std::unique_ptr<juce::FileChooser> fileChooser;

    // Header controls
    juce::Label titleLbl { {}, "SAMPLE MIDI & CHORD SUGGESTIONS" };
    juce::Label metaLbl;
    juce::TextButton stopAuditionBtn { "Stop Audio" };

    // Section 1: Sample Audio-to-MIDI
    juce::Label sampleMidiInfoLbl;
    TranscribedPianoRoll pianoRoll;
    juce::TextButton playSampleMidiBtn { "Play Sample MIDI" };
    MidiDragChip dragSampleMidiChip;
    juce::TextButton saveSampleMidiBtn { "Save .mid" };

    // Section 2: Detected Sample Chords (clickable pills)
    juce::OwnedArray<juce::TextButton> detectedChordBtns;

    // Section 3: Suggested Chord Progressions (4 rows)
    struct ProgressionRow
    {
        juce::Label nameLbl;
        juce::Label moodLbl;
        juce::OwnedArray<juce::TextButton> chordBtns;
        juce::TextButton playBtn { "Play" };
        std::unique_ptr<MidiDragChip> dragChip;
        juce::TextButton saveBtn { "Save" };
    };
    juce::OwnedArray<ProgressionRow> progRows;

    juce::Rectangle<int> sampleMidiCard;
    juce::Rectangle<int> detectedCard;
    juce::Rectangle<int> suggestionsCard;
};

} // namespace flipdna
