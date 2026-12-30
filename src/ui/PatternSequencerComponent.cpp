#include "PatternSequencerComponent.h"
#include <algorithm>
#include <cmath>

namespace flipdna
{

DragOutPad::DragOutPad (MainProcessor& proc, Kind padKind)
    : processor (proc), kind (padKind)
{
    setTooltip (kind == Kind::Audio
                ? "Drag directly onto your DAW timeline to drop rendered WAV audio, or click to export WAV/Slices"
                : "Drag directly onto a DAW MIDI track to drop the Flip MIDI pattern, or click to save .mid");
}

void DragOutPad::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (hovered ? Palette::bgCard.brighter (0.06f) : Palette::bgInset);
    g.fillRoundedRectangle (b, 8.0f);

    // Subtle dashed glowing border matching Designer_(2).png
    const float dashLengths[2] = { 4.0f, 3.0f };
    juce::Path borderPath;
    borderPath.addRoundedRectangle (b.reduced (1.0f), 8.0f);
    juce::Path dashed;
    juce::PathStrokeType (hovered ? 1.5f : 1.1f).createDashedStroke (dashed, borderPath, dashLengths, 2);
    g.setColour (hovered ? Palette::amberCore : Palette::borderBright);
    g.fillPath (dashed);

    // Top title ("AUDIO" or "MIDI")
    g.setColour (Palette::textPrimary);
    g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
    g.drawText (kind == Kind::Audio ? "AUDIO" : "MIDI",
                b.removeFromTop (24.0f), juce::Justification::centred);

    // Bottom caption ("Drag Out")
    g.setColour (Palette::textSecondary);
    g.setFont (juce::FontOptions (10.5f));
    g.drawText (statusText.isNotEmpty() ? statusText : "Drag Out",
                b.removeFromBottom (22.0f), juce::Justification::centred);

    // Center glowing amber icon (waveform for AUDIO, mini keyboard for MIDI)
    auto iconRect = b.reduced (16.0f, 6.0f);
    if (kind == Kind::Audio)
    {
        const float bars[9] = { 0.25f, 0.55f, 0.90f, 0.45f, 1.0f, 0.65f, 0.85f, 0.40f, 0.22f };
        const float step = iconRect.getWidth() / 9.0f;
        const float cy = iconRect.getCentreY();
        for (int i = 0; i < 9; ++i)
        {
            const float h = iconRect.getHeight() * bars[i];
            const float x = iconRect.getX() + static_cast<float> (i) * step + step * 0.25f;
            g.setColour (i % 2 == 0 ? Palette::amberCore : Palette::amberBright);
            g.fillRoundedRectangle (x, cy - h * 0.5f, std::max (2.5f, step * 0.45f), h, 1.5f);
        }
    }
    else
    {
        auto kb = iconRect.withSizeKeepingCentre (std::min (iconRect.getWidth(), 44.0f), std::min (iconRect.getHeight(), 28.0f));
        g.setColour (Palette::amberCore);
        g.fillRoundedRectangle (kb, 3.0f);
        const float kw = kb.getWidth() / 5.0f;
        g.setColour (Palette::bgDark);
        for (int i = 1; i < 5; ++i)
            g.drawVerticalLine (static_cast<int> (kb.getX() + static_cast<float> (i) * kw), kb.getY(), kb.getBottom());
        for (int i : { 0, 1, 3 })
            g.fillRect (kb.getX() + (static_cast<float> (i) + 0.68f) * kw, kb.getY(), kw * 0.62f, kb.getHeight() * 0.58f);
    }
}

void DragOutPad::mouseDown (const juce::MouseEvent&)
{
    dragStarted = false;
}

void DragOutPad::mouseDrag (const juce::MouseEvent& e)
{
    if (dragStarted || e.getDistanceFromDragStart() < 6)
        return;

    dragStarted = true;
    statusText = "Rendering...";
    repaint();

    juce::File exported = (kind == Kind::Audio) ? processor.prepareAudioDragOut() : processor.prepareMidiDragOut();
    statusText.clear();
    repaint();

    if (exported.existsAsFile())
    {
        juce::StringArray files;
        files.add (exported.getFullPathName());
        juce::DragAndDropContainer::performExternalDragDropOfFiles (files, true, this);
    }
}

void DragOutPad::mouseUp (const juce::MouseEvent&)
{
    if (! dragStarted && onClickExportDialog)
        onClickExportDialog();
    dragStarted = false;
}

// =========================================================================

PatternSequencerComponent::PatternSequencerComponent (MainProcessor& proc)
    : processor (proc),
      audioDragPad (proc, DragOutPad::Kind::Audio),
      midiDragPad (proc, DragOutPad::Kind::Midi)
{
    playBtn.setTooltip ("Audition Current Flip Arrangement");
    playBtn.onClick = [this] {
        processor.setAuditionPlaying (! processor.isAuditionPlaying());
        refreshFromProcessor();
    };
    addAndMakeVisible (playBtn);

    stopBtn.setTooltip ("Stop Audition Playback");
    stopBtn.onClick = [this] {
        processor.setAuditionPlaying (false);
        refreshFromProcessor();
    };
    addAndMakeVisible (stopBtn);

    laneUpBtn.onClick = [this] { firstVisibleLane = std::max (0, firstVisibleLane - 1); repaint(); };
    laneDownBtn.onClick = [this] {
        const int maxFirst = cachedSlices != nullptr ? std::max (0, cachedSlices->size() - kVisibleLanes) : 0;
        firstVisibleLane = std::min (maxFirst, firstVisibleLane + 1);
        repaint();
    };
    addAndMakeVisible (laneUpBtn);
    addAndMakeVisible (laneDownBtn);

    audioDragPad.onClickExportDialog = [this] { if (onRequestAudioExportDialog) onRequestAudioExportDialog(); };
    midiDragPad.onClickExportDialog = [this] { if (onRequestMidiExportDialog) onRequestMidiExportDialog(); };
    addAndMakeVisible (audioDragPad);
    addAndMakeVisible (midiDragPad);

    refreshFromProcessor();
}

void PatternSequencerComponent::refreshFromProcessor()
{
    cachedSlices = processor.getSlicesSnapshot();
    cachedPattern = processor.getPatternSnapshot();
    playBtn.setToggleState (processor.isAuditionPlaying(), juce::dontSendNotification);
    repaint();
}

void PatternSequencerComponent::updatePlayhead()
{
    const double b = processor.getCurrentPlayheadBeat();
    if (std::abs (b - playheadBeat) > 0.005)
    {
        playheadBeat = b;
        repaint();
    }
}

juce::Rectangle<int> PatternSequencerComponent::getGridBounds() const
{
    auto area = getLocalBounds().reduced (8, 6);
    area.removeFromRight (188); // Reserve right drag-out pads
    area.removeFromTop (24);    // Transport & bar ruler
    area.removeFromLeft (86);   // Slice note name + S / M buttons
    return area;
}

void PatternSequencerComponent::resized()
{
    auto area = getLocalBounds().reduced (8, 6);

    auto dragArea = area.removeFromRight (180);
    area.removeFromRight (8);
    const int padW = (dragArea.getWidth() - 6) / 2;
    audioDragPad.setBounds (dragArea.removeFromLeft (padW));
    dragArea.removeFromLeft (6);
    midiDragPad.setBounds (dragArea);

    auto topBar = area.removeFromTop (22);
    playBtn.setBounds (topBar.removeFromLeft (38).reduced (1));
    stopBtn.setBounds (topBar.removeFromLeft (38).reduced (1));
    laneUpBtn.setBounds (topBar.removeFromLeft (20).reduced (1));
    laneDownBtn.setBounds (topBar.removeFromLeft (20).reduced (1));
}

void PatternSequencerComponent::paint (juce::Graphics& g)
{
    FlipLookAndFeel::drawHardwareCard (g, getLocalBounds().toFloat(), 9.0f, false);

    const auto grid = getGridBounds();
    if (grid.getWidth() < 20 || grid.getHeight() < 20)
        return;

    const int numBars = cachedPattern != nullptr ? std::max (1, cachedPattern->lengthBars) : 4;
    const double totalBeats = static_cast<double> (numBars * 4);
    const int totalSteps = numBars * 16;

    // Bar numbers across top of grid
    g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
    for (int bar = 0; bar < numBars; ++bar)
    {
        const float bx = static_cast<float> (grid.getX()) + (static_cast<float> (grid.getWidth()) * static_cast<float> (bar)) / static_cast<float> (numBars);
        g.setColour (Palette::textSecondary);
        g.drawText (juce::String (bar + 1), static_cast<int> (bx) + 3, grid.getY() - 18, 22, 16, juce::Justification::centredLeft);
    }

    // Dark inset sequencer grid background
    g.setColour (Palette::bgInset);
    g.fillRoundedRectangle (grid.toFloat(), 5.0f);

    const float laneH = static_cast<float> (grid.getHeight()) / static_cast<float> (kVisibleLanes);

    // Draw lane headers (Note name + S / M mini buttons) & horizontal lane lines
    for (int lane = 0; lane < kVisibleLanes; ++lane)
    {
        const int sliceIdx = firstVisibleLane + lane;
        const float ly = static_cast<float> (grid.getY()) + static_cast<float> (lane) * laneH;

        if (lane > 0)
        {
            g.setColour (Palette::borderSubtle.withAlpha (0.45f));
            g.drawHorizontalLine (static_cast<int> (ly), static_cast<float> (grid.getX()), static_cast<float> (grid.getRight()));
        }

        // Lane label on left (MIDI 36 = C1 per Yamaha/Ableton/MPC convention)
        const int midiNote = kBaseMidiNote + sliceIdx;
        const int octave = (midiNote / 12) - 2;
        const juce::String noteStr = getNoteName (midiNote % 12) + juce::String (octave);

        const bool validSlice = (cachedSlices != nullptr && sliceIdx < cachedSlices->size());
        const bool isSolo = validSlice && cachedSlices->slices[static_cast<size_t> (sliceIdx)].solo;
        const bool isMuted = validSlice && cachedSlices->slices[static_cast<size_t> (sliceIdx)].muted;

        g.setColour (validSlice ? Palette::textPrimary : Palette::textMuted);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (noteStr, grid.getX() - 84, static_cast<int> (ly), 32, static_cast<int> (laneH), juce::Justification::centredLeft);

        // Mini S & M pill badges
        auto sRect = juce::Rectangle<float> (static_cast<float> (grid.getX() - 48), ly + laneH * 0.5f - 8.5f, 19.0f, 17.0f);
        auto mRect = juce::Rectangle<float> (static_cast<float> (grid.getX() - 25), ly + laneH * 0.5f - 8.5f, 19.0f, 17.0f);

        g.setColour (isSolo ? Palette::amberCore : Palette::bgCard);
        g.fillRoundedRectangle (sRect, 3.0f);
        g.setColour (isSolo ? Palette::bgDark : Palette::textSecondary);
        g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
        g.drawText ("S", sRect, juce::Justification::centred);

        g.setColour (isMuted ? Palette::dangerRed : Palette::bgCard);
        g.fillRoundedRectangle (mRect, 3.0f);
        g.setColour (isMuted ? Palette::textPrimary : Palette::textSecondary);
        g.drawText ("M", mRect, juce::Justification::centred);
    }

    // Draw vertical beat/bar lines
    for (int step = 1; step < totalSteps; ++step)
    {
        if (step % 4 != 0)
            continue;
        const float sx = static_cast<float> (grid.getX()) + (static_cast<float> (grid.getWidth()) * static_cast<float> (step)) / static_cast<float> (totalSteps);
        const bool isBar = (step % 16 == 0);
        g.setColour (isBar ? Palette::borderBright.withAlpha (0.8f) : Palette::borderSubtle.withAlpha (0.35f));
        g.drawVerticalLine (static_cast<int> (sx), static_cast<float> (grid.getY()), static_cast<float> (grid.getBottom()));
    }

    // Draw glowing amber PatternEvent blocks!
    if (cachedPattern != nullptr)
    {
        for (const auto& ev : cachedPattern->events)
        {
            const int lane = ev.sliceIndex - firstVisibleLane;
            if (lane < 0 || lane >= kVisibleLanes)
                continue;

            const float x0 = static_cast<float> (grid.getX()) + static_cast<float> ((ev.startBeat / totalBeats) * grid.getWidth());
            const float w = std::max (6.0f, static_cast<float> ((ev.durationBeats / totalBeats) * grid.getWidth()) - 1.5f);
            const float y0 = static_cast<float> (grid.getY()) + static_cast<float> (lane) * laneH + 3.0f;
            const float h = std::max (6.0f, laneH - 6.0f);

            juce::Rectangle<float> noteRect (x0, y0, std::min (w, static_cast<float> (grid.getRight()) - x0), h);
            const float alpha = 0.55f + 0.45f * std::clamp (ev.velocity, 0.2f, 1.0f);
            const auto fillCol = ev.reverse ? Palette::cyanAccent.withAlpha (alpha * 0.85f)
                                            : Palette::amberCore.withAlpha (alpha);

            g.setColour (fillCol);
            g.fillRoundedRectangle (noteRect, 3.0f);

            // Cyan border if pitch-shifted so producer can see harmonic pitch motion at a glance!
            if (std::abs (ev.pitchOffsetSemitones) > 0.1f)
            {
                g.setColour (Palette::cyanAccent);
                g.drawRoundedRectangle (noteRect, 3.0f, 1.2f);
            }
            else
            {
                g.setColour (Palette::amberBright.withAlpha (0.65f));
                g.drawRoundedRectangle (noteRect, 3.0f, 0.8f);
            }
        }
    }

    // Live moving playhead line
    if (processor.isAuditionPlaying() || playheadBeat > 0.001)
    {
        const float px = static_cast<float> (grid.getX()) + static_cast<float> ((std::fmod (playheadBeat, totalBeats) / totalBeats) * grid.getWidth());
        g.setColour (Palette::cyanAccent);
        g.drawVerticalLine (static_cast<int> (px), static_cast<float> (grid.getY()), static_cast<float> (grid.getBottom()));
    }

    g.setColour (Palette::borderSubtle);
    g.drawRoundedRectangle (grid.toFloat(), 5.0f, 1.0f);
}

void PatternSequencerComponent::mouseDown (const juce::MouseEvent& e)
{
    const auto grid = getGridBounds();
    const float laneH = static_cast<float> (grid.getHeight()) / static_cast<float> (kVisibleLanes);

    // Check clicks on lane Solo (S) or Mute (M) buttons
    if (e.x >= grid.getX() - 52 && e.x < grid.getX() && e.y >= grid.getY() && e.y < grid.getBottom() && cachedSlices != nullptr)
    {
        const int lane = std::clamp (static_cast<int> ((static_cast<float> (e.y - grid.getY())) / laneH), 0, kVisibleLanes - 1);
        const int sliceIdx = firstVisibleLane + lane;
        if (sliceIdx >= 0 && sliceIdx < cachedSlices->size())
        {
            auto copy = cachedSlices->slices[static_cast<size_t> (sliceIdx)];
            if (e.x < grid.getX() - 26)
                copy.solo = ! copy.solo;
            else
                copy.muted = ! copy.muted;
            processor.updateSlice (sliceIdx, copy, false);
            refreshFromProcessor();
        }
        return;
    }

    // Click inside sequencer grid to toggle a 16th-note step directly!
    if (grid.contains (e.getPosition()) && cachedPattern != nullptr)
    {
        const int lane = std::clamp (static_cast<int> ((static_cast<float> (e.y - grid.getY())) / laneH), 0, kVisibleLanes - 1);
        const int sliceIdx = firstVisibleLane + lane;
        const double totalBeats = std::max (1.0, cachedPattern->getTotalBeats());
        const double rawBeat = (static_cast<double> (e.x - grid.getX()) / static_cast<double> (grid.getWidth())) * totalBeats;
        const double quantBeat = std::floor (rawBeat * 4.0) * 0.25; // Quantize click to 16th grid
        processor.togglePatternStep (sliceIdx, quantBeat, 0.25);
        refreshFromProcessor();
    }
}

void PatternSequencerComponent::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    const int maxFirst = cachedSlices != nullptr ? std::max (0, cachedSlices->size() - kVisibleLanes) : 0;
    if (wheel.deltaY > 0.0f)
        firstVisibleLane = std::max (0, firstVisibleLane - 1);
    else if (wheel.deltaY < 0.0f)
        firstVisibleLane = std::min (maxFirst, firstVisibleLane + 1);
    repaint();
}

} // namespace flipdna
