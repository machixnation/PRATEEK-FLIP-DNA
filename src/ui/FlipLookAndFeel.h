#pragma once

#include <juce_gui_extra/juce_gui_extra.h>

namespace flipdna
{

namespace Palette
{
    inline const juce::Colour bgDark        { 0xFF0A0D12 };
    inline const juce::Colour bgPanel       { 0xFF131822 };
    inline const juce::Colour bgCard        { 0xFF171D29 };
    inline const juce::Colour bgInset       { 0xFF0D1118 };
    inline const juce::Colour borderSubtle  { 0xFF263042 };
    inline const juce::Colour borderBright  { 0xFF394760 };

    inline const juce::Colour amberCore     { 0xFFFF8C26 };
    inline const juce::Colour amberBright   { 0xFFFFBA63 };
    inline const juce::Colour amberDeep     { 0xFFC84E08 };
    inline const juce::Colour amberGlow     { 0x66FF8524 };

    inline const juce::Colour cyanAccent    { 0xFF2CE6FF };
    inline const juce::Colour cyanSoft      { 0xFF4EC2D6 };
    inline const juce::Colour cyanGlow      { 0x442CE6FF };

    inline const juce::Colour textPrimary   { 0xFFEDF1F7 };
    inline const juce::Colour textSecondary { 0xFF93A0B4 };
    inline const juce::Colour textMuted     { 0xFF606D82 };

    inline const juce::Colour dangerRed     { 0xFFFF4D5E };
    inline const juce::Colour successGreen  { 0xFF3AD892 };
}

class FlipLookAndFeel : public juce::LookAndFeel_V4
{
public:
    FlipLookAndFeel();

    void drawRotarySlider (juce::Graphics& g,
                           int x, int y, int width, int height,
                           float sliderPosProportional,
                           float rotaryStartAngle,
                           float rotaryEndAngle,
                           juce::Slider& slider) override;

    void drawLinearSlider (juce::Graphics& g,
                           int x, int y, int width, int height,
                           float sliderPos, float minSliderPos, float maxSliderPos,
                           juce::Slider::SliderStyle style,
                           juce::Slider& slider) override;

    void drawButtonBackground (juce::Graphics& g,
                               juce::Button& button,
                               const juce::Colour& backgroundColour,
                               bool shouldDrawButtonAsHighlighted,
                               bool shouldDrawButtonAsDown) override;

    void drawToggleButton (juce::Graphics& g,
                           juce::ToggleButton& button,
                           bool shouldDrawButtonAsHighlighted,
                           bool shouldDrawButtonAsDown) override;

    void drawComboBox (juce::Graphics& g, int width, int height, bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH,
                       juce::ComboBox& box) override;

    void drawPopupMenuBackground (juce::Graphics& g, int width, int height) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;

    // Helper for drawing brushed dark hardware card frames
    static void drawHardwareCard (juce::Graphics& g, juce::Rectangle<float> bounds,
                                  float cornerRadius = 8.0f, bool highlighted = false);

    // Helper for drawing sleek pill switches (matching Tape/Comp/Reverb/Delay switches)
    static void drawPillSwitch (juce::Graphics& g, juce::Rectangle<float> bounds, bool isOn, bool isHovered);
};

} // namespace flipdna
