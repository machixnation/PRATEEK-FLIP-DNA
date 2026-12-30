#pragma once

#include "../plugin/MainProcessor.h"
#include "FlipLookAndFeel.h"

namespace flipdna
{

// Custom illuminated circular FLIP button with outer glowing amber halo rings,
// dark metallic glass core, bold italic "FLIP" label, and vector DNA helix motif.
class FlipHeroButton : public juce::Button
{
public:
    FlipHeroButton();
    void paintButton (juce::Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;
    void triggerPulse() noexcept { pulseAlpha = 1.0f; repaint(); }
    void decayPulse() noexcept { if (pulseAlpha > 0.01f) { pulseAlpha *= 0.84f; repaint(); } }

private:
    float pulseAlpha = 0.0f;
};

class FlipControlPanel : public juce::Component
{
public:
    explicit FlipControlPanel (MainProcessor& proc);
    ~FlipControlPanel() override = default;

    void refreshFromProcessor();
    void tickAnimation();

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    void showLockMenu();
    void showHistoryMenu();

    MainProcessor& processor;

    // Top row: Style dropdown + Seed editor + Random Dice button
    juce::Label styleCaption { {}, "STYLE:" };
    juce::ComboBox styleCombo;
    juce::Label seedCaption { {}, "Seed:" };
    juce::TextEditor seedEditor;
    juce::TextButton diceBtn { "Rnd" };

    // Hero stage: 4 glowing knobs + circular FLIP button
    FlipHeroButton heroFlipBtn;

    struct KnobSlot
    {
        juce::Slider slider;
        juce::Label title;
        juce::Label value;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    KnobSlot variationKnob;
    KnobSlot complexityKnob;
    KnobSlot swingKnob;
    KnobSlot intensityKnob;

    // Action bar buttons
    juce::TextButton autoFadeBtn { "Auto Fade" };
    juce::TextButton flipBtn { "FLIP" };
    juce::TextButton mutateBtn { "MUTATE" };
    juce::TextButton surpriseBtn { "SURPRISE" };
    juce::TextButton lockBtn { "LOCK" };
    juce::TextButton historyBtn { "HISTORY" };
    juce::TextButton favoriteBtn { "FAVORITE" };

    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> styleAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> autoFadeAtt;
};

} // namespace flipdna
