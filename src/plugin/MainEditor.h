#pragma once

#include "MainProcessor.h"
#include "../ui/FlipLookAndFeel.h"
#include "../ui/TopBarComponent.h"
#include "../ui/LeftSidebarComponent.h"
#include "../ui/WaveformDisplay.h"
#include "../ui/FlipControlPanel.h"
#include "../ui/PatternSequencerComponent.h"
#include "../ui/SliceEditPanel.h"
#include "../ui/PianoKeyboardBar.h"
#include "../ui/ChordsMidiPanel.h"

namespace flipdna
{

class MainEditor : public juce::AudioProcessorEditor,
                   public juce::DragAndDropContainer,
                   public juce::FileDragAndDropTarget,
                   private juce::Timer
{
public:
    explicit MainEditor (MainProcessor& processor);
    ~MainEditor() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

    // Global drag-and-drop sample loading anywhere on the plugin window
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

private:
    void timerCallback() override;
    void openAudioExportDialog();
    void openMidiExportDialog();
    void openChordsPanel();

    MainProcessor& processor;
    FlipLookAndFeel lookAndFeel;

    TopBarComponent topBar;
    LeftSidebarComponent leftSidebar;
    WaveformDisplay waveformDisplay;
    FlipControlPanel flipControlPanel;
    PatternSequencerComponent patternSequencer;
    SliceEditPanel sliceEditPanel;
    PianoKeyboardBar pianoKeyboardBar;

    uint64_t lastSeenUiVersion = 0;
    std::unique_ptr<juce::FileChooser> exportChooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainEditor)
};

} // namespace flipdna
