#pragma once

#include "../plugin/MainProcessor.h"
#include "FlipLookAndFeel.h"

namespace flipdna
{

class TopBarComponent : public juce::Component
{
public:
    explicit TopBarComponent (MainProcessor& proc);
    ~TopBarComponent() override = default;

    void refreshFromProcessor();
    void paint (juce::Graphics& g) override;
    void resized() override;

    std::function<void()> onOpenExportDialog;
    std::function<void()> onOpenChordsPanel;

private:
    void showSettingsMenu();

    MainProcessor& processor;

    juce::TextButton origFlipBtn { "ORIG" };
    juce::TextButton halfTimeBtn { "1/2x" };
    juce::TextButton doubleTimeBtn { "2x" };

    juce::Label bpmCaption { {}, "BPM" };
    juce::TextEditor bpmEditor;

    juce::Label keyCaption { {}, "Key" };
    juce::ComboBox targetKeyBox;
    juce::Label modeCaption { {}, "Mode" };
    juce::ComboBox targetModeBox;
    juce::Label pitchDeltaBadge;
    juce::TextButton chordsBtn { "Chords / MIDI" };

    juce::TextButton slotABtn { "A" };
    juce::TextButton slotBBtn { "B" };
    juce::TextButton undoBtn { "Undo" };
    juce::TextButton redoBtn { "Redo" };
    juce::TextButton favBtn { "Fav" };
    juce::TextButton menuBtn { "Menu" };

    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> origAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> halfAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> doubleAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> keyAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> modeAtt;
};

} // namespace flipdna
