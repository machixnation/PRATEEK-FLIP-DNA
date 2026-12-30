#pragma once

#include "../plugin/MainProcessor.h"
#include "FlipLookAndFeel.h"
#include <array>

namespace flipdna
{

class LeftSidebarComponent : public juce::Component
{
public:
    explicit LeftSidebarComponent (MainProcessor& proc);
    ~LeftSidebarComponent() override = default;

    void refreshFromProcessor();
    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    void browseForSample();

    MainProcessor& processor;
    std::unique_ptr<juce::FileChooser> fileChooser;

    // Sample card
    juce::TextButton loadSampleBtn { "Load" };
    juce::Label sampleNameLabel;
    juce::Label sampleMetaLabel;

    // Analysis readouts
    float cachedKeyConfidence = 0.0f;
    double cachedDetectedBpm = 90.0;
    juce::String cachedKeyText { "Cmin" };
    juce::String cachedModeText { "Minor" };

    // Chop Mode buttons (5 modes)
    std::array<juce::TextButton, 5> chopModeBtns;
    juce::ComboBox gridDivBox;
    juce::Label gridLabel { {}, "Grid:" };
    juce::Slider sensKnob;
    juce::Label sensLabel { {}, "Sens" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> gridAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sensAtt;

    // Flip Style list (8 styles)
    std::array<juce::TextButton, kNumFlipStyles> styleBtns;

    juce::Rectangle<int> sampleCardBounds;
    juce::Rectangle<int> analysisCardBounds;
    juce::Rectangle<int> chopCardBounds;
    juce::Rectangle<int> styleCardBounds;
};

} // namespace flipdna
