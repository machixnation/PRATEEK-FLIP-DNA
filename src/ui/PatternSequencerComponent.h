#pragma once

#include "../plugin/MainProcessor.h"
#include "FlipLookAndFeel.h"

namespace flipdna
{

// Interactive Drag-Out Pad for AUDIO (WAV) or MIDI (.mid) with genuine JUCE
// external desktop file drag-and-drop into any DAW, plus click-to-save dialog!
class DragOutPad : public juce::Component,
                   public juce::SettableTooltipClient
{
public:
    enum class Kind { Audio, Midi };

    DragOutPad (MainProcessor& proc, Kind padKind);

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void mouseEnter (const juce::MouseEvent&) override { hovered = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hovered = false; repaint(); }

    std::function<void()> onClickExportDialog;

private:
    MainProcessor& processor;
    Kind kind;
    bool hovered = false;
    bool dragStarted = false;
    juce::String statusText;
};

// Interactive 4-bar Flip Pattern Sequencer with Play/Stop transport, slice lane Solo/Mute,
// clickable step toggles, live moving playhead, and AUDIO / MIDI drag-out pads.
class PatternSequencerComponent : public juce::Component
{
public:
    explicit PatternSequencerComponent (MainProcessor& proc);
    ~PatternSequencerComponent() override = default;

    void refreshFromProcessor();
    void updatePlayhead();

    void paint (juce::Graphics& g) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

    std::function<void()> onRequestAudioExportDialog;
    std::function<void()> onRequestMidiExportDialog;

private:
    juce::Rectangle<int> getGridBounds() const;
    static constexpr int kVisibleLanes = 4;

    MainProcessor& processor;
    SliceBankSnapshotPtr cachedSlices;
    FlipPatternSnapshotPtr cachedPattern;
    double playheadBeat = 0.0;
    int firstVisibleLane = 0;

    juce::TextButton playBtn { "Play" };
    juce::TextButton stopBtn { "Stop" };
    juce::TextButton laneUpBtn { "^" };
    juce::TextButton laneDownBtn { "v" };

    DragOutPad audioDragPad;
    DragOutPad midiDragPad;
};

} // namespace flipdna
