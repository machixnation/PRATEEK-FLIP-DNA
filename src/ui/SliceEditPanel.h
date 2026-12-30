#pragma once

#include "../plugin/MainProcessor.h"
#include "FlipLookAndFeel.h"

namespace flipdna
{

class SliceEditPanel : public juce::Component
{
public:
    explicit SliceEditPanel (MainProcessor& proc);
    ~SliceEditPanel() override = default;

    void refreshFromProcessor();
    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    void commitSliceEdit (bool reStretch);
    void showFxDetailPopover();

    MainProcessor& processor;
    bool updatingFromModel = false;

    // Slice selector header
    juce::TextButton prevSliceBtn { "<" };
    juce::TextButton nextSliceBtn { ">" };
    juce::Label sliceIndexLabel { {}, "Slice 1 of 8" };
    juce::TextButton lockSliceBtn { "Lock" };

    // Slice Pitch / Gain / Pan
    juce::Slider pitchKnob, gainKnob, panKnob;
    juce::Label pitchLbl { {}, "Pitch" }, gainLbl { {}, "Gain" }, panLbl { {}, "Pan" };
    juce::Label pitchVal, gainVal, panVal;

    // Reverse, Loop, Stretch
    juce::TextButton reverseBtn { "Reverse" };
    juce::TextButton loopBtn { "Loop" };
    juce::Label stretchLbl { {}, "Stretch" };
    juce::Slider stretchSlider;

    // Slice Filter
    juce::ComboBox filterModeBox;
    juce::Slider cutoffKnob, resoKnob;
    juce::Label cutoffLbl { {}, "Cutoff" }, resoLbl { {}, "Reso" };

    // Slice Envelope (ADSR)
    juce::Slider attKnob, decKnob, susKnob, relKnob;
    juce::Label attLbl { {}, "A" }, decLbl { {}, "D" }, susLbl { {}, "S" }, relLbl { {}, "R" };

    // Master FX Toggles + Detail Gear
    juce::ToggleButton tapeToggle { "Tape" };
    juce::ToggleButton compToggle { "Compressor" };
    juce::ToggleButton reverbToggle { "Reverb" };
    juce::ToggleButton delayToggle { "Delay" };
    juce::TextButton fxDetailBtn { "FX..." };

    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> tapeAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> compAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> reverbAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> delayAtt;

    juce::Rectangle<int> sliceCardBounds;
    juce::Rectangle<int> filterCardBounds;
    juce::Rectangle<int> envCardBounds;
    juce::Rectangle<int> fxCardBounds;
};

} // namespace flipdna
