#include "ChordsMidiPanel.h"
#include <algorithm>
#include <cmath>

namespace flipdna
{

MidiDragChip::MidiDragChip (const juce::String& labelText,
                            std::function<juce::File()> prepareFileFn,
                            std::function<void()> onClickSaveFn)
    : text (labelText),
      prepareFile (std::move (prepareFileFn)),
      onClickSave (std::move (onClickSaveFn))
{
    setTooltip ("Drag directly onto a DAW MIDI track, or click to save .mid file");
}

void MidiDragChip::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (hovered ? Palette::amberCore.withAlpha (0.24f) : Palette::bgInset);
    g.fillRoundedRectangle (b, 5.0f);

    const float dashes[2] = { 3.0f, 2.5f };
    juce::Path p;
    p.addRoundedRectangle (b.reduced (0.5f), 5.0f);
    juce::Path dashed;
    juce::PathStrokeType (hovered ? 1.4f : 1.0f).createDashedStroke (dashed, p, dashes, 2);
    g.setColour (hovered ? Palette::amberBright : Palette::cyanAccent.withAlpha (0.85f));
    g.fillPath (dashed);

    g.setColour (hovered ? Palette::amberBright : Palette::textPrimary);
    g.setFont (juce::FontOptions (10.8f, juce::Font::bold));
    g.drawText (text, b, juce::Justification::centred);
}

void MidiDragChip::mouseDrag (const juce::MouseEvent& e)
{
    if (dragStarted || e.getDistanceFromDragStart() < 5 || ! prepareFile)
        return;
    dragStarted = true;
    const auto f = prepareFile();
    if (f.existsAsFile())
    {
        juce::StringArray arr;
        arr.add (f.getFullPathName());
        juce::DragAndDropContainer::performExternalDragDropOfFiles (arr, true, this);
    }
}

void MidiDragChip::mouseUp (const juce::MouseEvent&)
{
    if (! dragStarted && onClickSave)
        onClickSave();
    dragStarted = false;
}

// =========================================================================

void TranscribedPianoRoll::setNotes (const std::vector<TranscribedMidiNote>& newNotes)
{
    notes = newNotes;
    repaint();
}

void TranscribedPianoRoll::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (Palette::bgInset);
    g.fillRoundedRectangle (b, 6.0f);

    if (notes.empty())
    {
        g.setColour (Palette::textMuted);
        g.setFont (juce::FontOptions (11.5f));
        g.drawText ("No pitched notes detected (sample may be purely percussive or silent)", b, juce::Justification::centred);
        g.setColour (Palette::borderSubtle);
        g.drawRoundedRectangle (b.reduced (0.5f), 6.0f, 1.0f);
        return;
    }

    int minNote = 127, maxNote = 0;
    double maxBeat = 4.0;
    for (const auto& n : notes)
    {
        minNote = std::min (minNote, n.midiNote);
        maxNote = std::max (maxNote, n.midiNote);
        maxBeat = std::max (maxBeat, n.startBeat + n.durationBeats);
    }
    minNote = std::max (24, minNote - 2);
    maxNote = std::min (96, std::max (minNote + 12, maxNote + 2));
    const double spanBeats = std::max (4.0, std::ceil (maxBeat / 4.0) * 4.0);

    // Beat grid lines
    const int numBars = std::max (1, static_cast<int> (std::round (spanBeats / 4.0)));
    for (int bar = 1; bar < numBars; ++bar)
    {
        const float x = b.getX() + (b.getWidth() * static_cast<float> (bar)) / static_cast<float> (numBars);
        g.setColour (Palette::borderSubtle.withAlpha (0.45f));
        g.drawVerticalLine (static_cast<int> (x), b.getY(), b.getBottom());
    }

    // Draw extracted MIDI notes (cyan = bass fundamentals, warm amber = chords/melody)
    const float pitchSpan = static_cast<float> (std::max (1, maxNote - minNote));
    const float noteH = std::clamp (b.getHeight() / (pitchSpan * 0.85f), 3.0f, 7.5f);

    for (const auto& n : notes)
    {
        const float x0 = b.getX() + static_cast<float> ((n.startBeat / spanBeats) * b.getWidth());
        const float w = std::max (4.0f, static_cast<float> ((n.durationBeats / spanBeats) * b.getWidth()) - 1.0f);
        const float normY = 1.0f - static_cast<float> (n.midiNote - minNote) / pitchSpan;
        const float y0 = b.getY() + 4.0f + normY * (b.getHeight() - 8.0f - noteH);

        const auto col = n.isBass ? Palette::cyanAccent.withAlpha (0.85f)
                                  : Palette::amberCore.withAlpha (0.55f + 0.45f * n.velocity);
        g.setColour (col);
        g.fillRoundedRectangle (x0, y0, std::min (w, b.getRight() - x0 - 1.0f), noteH, 2.0f);
    }

    g.setColour (Palette::borderSubtle);
    g.drawRoundedRectangle (b.reduced (0.5f), 6.0f, 1.0f);
}

// =========================================================================

ChordsMidiPanel::ChordsMidiPanel (MainProcessor& proc)
    : processor (proc),
      dragSampleMidiChip ("Drag Sample .mid",
                          [this] { return processor.prepareSampleMidiDragOut(); },
                          [this] { saveSampleMidi(); })
{
    titleLbl.setFont (juce::FontOptions (13.5f, juce::Font::bold));
    titleLbl.setColour (juce::Label::textColourId, Palette::amberCore);
    addAndMakeVisible (titleLbl);

    metaLbl.setFont (juce::FontOptions (11.5f));
    metaLbl.setColour (juce::Label::textColourId, Palette::cyanAccent);
    metaLbl.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (metaLbl);

    stopAuditionBtn.onClick = [this] { processor.stopChordAudition(); };
    addAndMakeVisible (stopAuditionBtn);

    sampleMidiInfoLbl.setFont (juce::FontOptions (11.5f));
    sampleMidiInfoLbl.setColour (juce::Label::textColourId, Palette::textSecondary);
    addAndMakeVisible (sampleMidiInfoLbl);

    addAndMakeVisible (pianoRoll);

    playSampleMidiBtn.onClick = [this] { processor.auditionSampleMidi(); };
    addAndMakeVisible (playSampleMidiBtn);
    addAndMakeVisible (dragSampleMidiChip);

    saveSampleMidiBtn.onClick = [this] { saveSampleMidi(); };
    addAndMakeVisible (saveSampleMidiBtn);

    setSize (680, 540);
    refresh();
}

ChordsMidiPanel::~ChordsMidiPanel()
{
    processor.stopChordAudition();
}

void ChordsMidiPanel::refresh()
{
    processor.refreshChordSuggestions();
    analysis = processor.getHarmonicAnalysis();

    detectedChordBtns.clear();
    progRows.clear();

    if (analysis == nullptr)
        return;

    metaLbl.setText ("Key: " + getKeyDisplayName (analysis->keyRootUsed, analysis->modeUsed)
                     + "  |  " + juce::String (analysis->bpmUsed, 1) + " BPM",
                     juce::dontSendNotification);

    sampleMidiInfoLbl.setText (juce::String (analysis->transcribedNotes.size())
                               + " polyphonic MIDI notes extracted from sample (Cyan = Bass, Amber = Chords/Melody)",
                               juce::dontSendNotification);
    pianoRoll.setNotes (analysis->transcribedNotes);

    // Detected chords row
    for (size_t i = 0; i < std::min<size_t> (8, analysis->detectedChords.size()); ++i)
    {
        const auto& ch = analysis->detectedChords[i];
        auto* btn = detectedChordBtns.add (new juce::TextButton ("Bar " + juce::String (static_cast<int> (i) + 1) + ": " + ch.symbol));
        const auto notesCopy = ch.midiNotes;
        btn->setTooltip ("Click to audition detected chord " + ch.symbol);
        btn->onClick = [this, notesCopy] { processor.auditionChord (notesCopy); };
        addAndMakeVisible (btn);
    }

    // 4 Suggested Chord Progressions
    for (int pIdx = 0; pIdx < static_cast<int> (analysis->suggestions.size()); ++pIdx)
    {
        const auto& prog = analysis->suggestions[static_cast<size_t> (pIdx)];
        auto* row = progRows.add (new ProgressionRow());

        row->nameLbl.setText (prog.name, juce::dontSendNotification);
        row->nameLbl.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        row->nameLbl.setColour (juce::Label::textColourId, Palette::textPrimary);
        addAndMakeVisible (row->nameLbl);

        row->moodLbl.setText (prog.moodTag, juce::dontSendNotification);
        row->moodLbl.setFont (juce::FontOptions (10.5f));
        row->moodLbl.setColour (juce::Label::textColourId, Palette::cyanSoft);
        addAndMakeVisible (row->moodLbl);

        for (size_t c = 0; c < std::min<size_t> (4, prog.chords.size()); ++c)
        {
            const auto& ch = prog.chords[c];
            auto* cb = row->chordBtns.add (new juce::TextButton (ch.symbol));
            const auto notesCopy = ch.midiNotes;
            cb->setTooltip ("Click to audition " + ch.symbol);
            cb->onClick = [this, notesCopy] { processor.auditionChord (notesCopy); };
            addAndMakeVisible (cb);
        }

        row->playBtn.onClick = [this, pIdx] { processor.auditionChordProgression (pIdx); };
        addAndMakeVisible (row->playBtn);

        row->dragChip = std::make_unique<MidiDragChip> (
            "Drag .mid",
            [this, pIdx] { return processor.prepareChordProgressionDragOut (pIdx); },
            [this, pIdx] { saveProgressionMidi (pIdx); });
        addAndMakeVisible (*row->dragChip);

        row->saveBtn.onClick = [this, pIdx] { saveProgressionMidi (pIdx); };
        addAndMakeVisible (row->saveBtn);
    }

    resized();
    repaint();
}

void ChordsMidiPanel::saveSampleMidi()
{
    fileChooser = std::make_unique<juce::FileChooser> (
        "Save Extracted Sample MIDI",
        juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("FlipDNA_Sample_MIDI.mid"),
        "*.mid");
    fileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc) {
        const auto f = fc.getResult();
        if (f != juce::File())
            processor.exportSampleMidiToFile (f);
    });
}

void ChordsMidiPanel::saveProgressionMidi (int progIndex)
{
    fileChooser = std::make_unique<juce::FileChooser> (
        "Save Suggested Chord Progression MIDI",
        juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("FlipDNA_Suggested_Chords.mid"),
        "*.mid");
    fileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                              [this, progIndex] (const juce::FileChooser& fc) {
        const auto f = fc.getResult();
        if (f != juce::File())
            processor.exportChordProgressionToFile (progIndex, f);
    });
}

void ChordsMidiPanel::paint (juce::Graphics& g)
{
    g.fillAll (Palette::bgDark);

    auto drawHeader = [&] (const juce::Rectangle<int>& card, const juce::String& title)
    {
        FlipLookAndFeel::drawHardwareCard (g, card.toFloat(), 8.0f, false);
        g.setColour (Palette::amberCore);
        g.fillRoundedRectangle (static_cast<float> (card.getX()) + 9.0f,
                                static_cast<float> (card.getY()) + 9.0f, 3.0f, 11.0f, 1.5f);
        g.setColour (Palette::textSecondary);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (title, card.getX() + 17, card.getY() + 6, card.getWidth() - 24, 16, juce::Justification::centredLeft);
    };

    drawHeader (sampleMidiCard, "1. SAMPLE AUDIO-TO-MIDI (EXTRACTED NOTES)");
    drawHeader (detectedCard, "2. DETECTED CHORDS IN SAMPLE (CLICK TO HEAR)");
    drawHeader (suggestionsCard, "3. SUGGESTED CHORD PROGRESSIONS (CLICK CHORDS TO AUDITION OR DRAG .MID TO DAW)");
}

void ChordsMidiPanel::resized()
{
    auto area = getLocalBounds().reduced (12, 10);

    // Header bar
    auto hdr = area.removeFromTop (28);
    titleLbl.setBounds (hdr.removeFromLeft (280));
    stopAuditionBtn.setBounds (hdr.removeFromRight (84).reduced (1));
    hdr.removeFromRight (8);
    metaLbl.setBounds (hdr);

    area.removeFromTop (6);

    // Section 1: Sample Audio-to-MIDI
    sampleMidiCard = area.removeFromTop (158);
    {
        auto inner = sampleMidiCard.reduced (10, 8).withTrimmedTop (20);
        auto topRow = inner.removeFromTop (18);
        sampleMidiInfoLbl.setBounds (topRow);
        inner.removeFromTop (4);
        auto btnRow = inner.removeFromBottom (28);
        inner.removeFromBottom (6);
        pianoRoll.setBounds (inner);

        playSampleMidiBtn.setBounds (btnRow.removeFromLeft (140).reduced (1));
        btnRow.removeFromLeft (8);
        dragSampleMidiChip.setBounds (btnRow.removeFromLeft (140).reduced (1));
        btnRow.removeFromLeft (8);
        saveSampleMidiBtn.setBounds (btnRow.removeFromLeft (90).reduced (1));
    }

    area.removeFromTop (8);

    // Section 2: Detected Chords
    detectedCard = area.removeFromTop (66);
    {
        auto inner = detectedCard.reduced (10, 6).withTrimmedTop (22);
        const int n = detectedChordBtns.size();
        if (n > 0)
        {
            const int bw = inner.getWidth() / n;
            for (int i = 0; i < n; ++i)
                detectedChordBtns[i]->setBounds (inner.removeFromLeft (bw).reduced (2));
        }
    }

    area.removeFromTop (8);

    // Section 3: Suggested Chord Progressions
    suggestionsCard = area;
    {
        auto inner = suggestionsCard.reduced (10, 8).withTrimmedTop (22);
        const int nRows = progRows.size();
        if (nRows > 0)
        {
            const int rh = inner.getHeight() / nRows;
            for (int i = 0; i < nRows; ++i)
            {
                auto r = inner.removeFromTop (rh).reduced (0, 3);
                auto* row = progRows[i];

                auto leftInfo = r.removeFromLeft (162);
                row->nameLbl.setBounds (leftInfo.removeFromTop (leftInfo.getHeight() / 2));
                row->moodLbl.setBounds (leftInfo);

                auto rightAct = r.removeFromRight (182);
                row->saveBtn.setBounds (rightAct.removeFromRight (46).reduced (1, 4));
                row->dragChip->setBounds (rightAct.removeFromRight (84).reduced (2, 4));
                row->playBtn.setBounds (rightAct.reduced (2, 4));

                const int nc = row->chordBtns.size();
                if (nc > 0)
                {
                    const int cw = r.getWidth() / nc;
                    for (int c = 0; c < nc; ++c)
                        row->chordBtns[c]->setBounds (r.removeFromLeft (cw).reduced (2, 4));
                }
            }
        }
    }
}

} // namespace flipdna
