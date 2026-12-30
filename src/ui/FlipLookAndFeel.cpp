#include "FlipLookAndFeel.h"
#include <cmath>

namespace flipdna
{

FlipLookAndFeel::FlipLookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, Palette::bgDark);
    setColour (juce::Label::textColourId, Palette::textPrimary);
    setColour (juce::TextButton::buttonColourId, Palette::bgCard);
    setColour (juce::TextButton::buttonOnColourId, Palette::amberCore.withAlpha (0.22f));
    setColour (juce::TextButton::textColourOffId, Palette::textPrimary);
    setColour (juce::TextButton::textColourOnId, Palette::amberBright);
    setColour (juce::ComboBox::backgroundColourId, Palette::bgInset);
    setColour (juce::ComboBox::outlineColourId, Palette::borderSubtle);
    setColour (juce::ComboBox::textColourId, Palette::textPrimary);
    setColour (juce::ComboBox::arrowColourId, Palette::textSecondary);
    setColour (juce::PopupMenu::backgroundColourId, Palette::bgCard);
    setColour (juce::PopupMenu::textColourId, Palette::textPrimary);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, Palette::amberCore.withAlpha (0.28f));
    setColour (juce::PopupMenu::highlightedTextColourId, Palette::amberBright);
    setColour (juce::Slider::textBoxTextColourId, Palette::textSecondary);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::TextEditor::backgroundColourId, Palette::bgInset);
    setColour (juce::TextEditor::outlineColourId, Palette::borderSubtle);
    setColour (juce::TextEditor::focusedOutlineColourId, Palette::amberCore);
    setColour (juce::TextEditor::textColourId, Palette::textPrimary);
}

void FlipLookAndFeel::drawHardwareCard (juce::Graphics& g, juce::Rectangle<float> bounds,
                                        float cornerRadius, bool highlighted)
{
    juce::ColourGradient grad (Palette::bgCard.brighter (0.04f), bounds.getX(), bounds.getY(),
                               Palette::bgPanel.darker (0.12f), bounds.getX(), bounds.getBottom(), false);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (bounds, cornerRadius);

    // Subtle top metallic sheen
    g.setColour (juce::Colours::white.withAlpha (0.04f));
    g.drawHorizontalLine (static_cast<int> (bounds.getY()) + 1,
                          bounds.getX() + cornerRadius, bounds.getRight() - cornerRadius);

    g.setColour (highlighted ? Palette::amberCore.withAlpha (0.85f) : Palette::borderSubtle);
    g.drawRoundedRectangle (bounds.reduced (0.5f), cornerRadius, highlighted ? 1.4f : 1.0f);
}

void FlipLookAndFeel::drawPillSwitch (juce::Graphics& g, juce::Rectangle<float> bounds, bool isOn, bool isHovered)
{
    const float r = bounds.getHeight() * 0.5f;
    if (isOn)
    {
        g.setColour (Palette::amberGlow);
        g.fillRoundedRectangle (bounds.expanded (1.5f), r + 1.5f);
        juce::ColourGradient grad (Palette::amberCore, bounds.getX(), bounds.getY(),
                                   Palette::amberDeep, bounds.getRight(), bounds.getBottom(), false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (bounds, r);
    }
    else
    {
        g.setColour (Palette::bgInset.brighter (isHovered ? 0.08f : 0.02f));
        g.fillRoundedRectangle (bounds, r);
        g.setColour (Palette::borderSubtle);
        g.drawRoundedRectangle (bounds.reduced (0.5f), r, 1.0f);
    }

    const float pad = 2.5f;
    const float thumbD = bounds.getHeight() - pad * 2.0f;
    const float thumbX = isOn ? (bounds.getRight() - thumbD - pad) : (bounds.getX() + pad);
    juce::Rectangle<float> thumb (thumbX, bounds.getY() + pad, thumbD, thumbD);
    g.setColour (isOn ? juce::Colours::white : Palette::textSecondary);
    g.fillEllipse (thumb);
}

void FlipLookAndFeel::drawRotarySlider (juce::Graphics& g,
                                        int x, int y, int width, int height,
                                        float sliderPosProportional,
                                        float rotaryStartAngle,
                                        float rotaryEndAngle,
                                        juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<float> (static_cast<float> (x), static_cast<float> (y),
                                                static_cast<float> (width), static_cast<float> (height)).reduced (3.0f);
    const float diameter = std::min (bounds.getWidth(), bounds.getHeight());
    const float radius = diameter * 0.5f;
    const float cx = bounds.getCentreX();
    const float cy = bounds.getCentreY();
    const float angle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);

    // Outer track ring
    const float arcRadius = radius - 2.5f;
    const float strokeW = std::clamp (diameter * 0.095f, 2.2f, 4.2f);

    juce::Path bgArc;
    bgArc.addCentredArc (cx, cy, arcRadius, arcRadius, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
    g.setColour (Palette::bgInset.brighter (0.06f));
    g.strokePath (bgArc, juce::PathStrokeType (strokeW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Active glowing amber value arc
    if (sliderPosProportional > 0.002f)
    {
        juce::Path valArc;
        valArc.addCentredArc (cx, cy, arcRadius, arcRadius, 0.0f, rotaryStartAngle, angle, true);
        g.setColour (Palette::amberGlow.withAlpha (0.45f));
        g.strokePath (valArc, juce::PathStrokeType (strokeW + 3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const auto arcCol = slider.isEnabled() ? Palette::amberCore : Palette::textMuted;
        juce::ColourGradient arcGrad (Palette::amberBright, cx - arcRadius, cy - arcRadius,
                                      arcCol, cx + arcRadius, cy + arcRadius, false);
        g.setGradientFill (arcGrad);
        g.strokePath (valArc, juce::PathStrokeType (strokeW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Dark brushed hardware knob cap
    const float capR = radius - strokeW - 3.0f;
    if (capR > 3.0f)
    {
        juce::ColourGradient capGrad (juce::Colour (0xFF28303E), cx - capR * 0.4f, cy - capR * 0.6f,
                                      juce::Colour (0xFF0E121A), cx + capR * 0.5f, cy + capR * 0.7f, true);
        g.setGradientFill (capGrad);
        g.fillEllipse (cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);

        g.setColour (Palette::borderBright.withAlpha (0.7f));
        g.drawEllipse (cx - capR, cy - capR, capR * 2.0f, capR * 2.0f, 1.0f);

        // Bright white/amber pointer notch
        const float ptrLen = capR * 0.55f;
        const float x0 = cx + std::sin (angle) * (capR * 0.25f);
        const float y0 = cy - std::cos (angle) * (capR * 0.25f);
        const float x1 = cx + std::sin (angle) * (capR - 2.0f);
        const float y1 = cy - std::cos (angle) * (capR - 2.0f);
        juce::ignoreUnused (ptrLen);
        g.setColour (Palette::textPrimary);
        g.drawLine (x0, y0, x1, y1, std::clamp (diameter * 0.055f, 1.6f, 2.6f));
    }
}

void FlipLookAndFeel::drawLinearSlider (juce::Graphics& g,
                                        int x, int y, int width, int height,
                                        float sliderPos, float, float,
                                        juce::Slider::SliderStyle style,
                                        juce::Slider&)
{
    const bool isVert = (style == juce::Slider::LinearVertical || style == juce::Slider::LinearBarVertical);
    if (isVert)
    {
        const float trackW = 6.0f;
        const float cx = static_cast<float> (x) + static_cast<float> (width) * 0.5f;
        juce::Rectangle<float> track (cx - trackW * 0.5f, static_cast<float> (y) + 4.0f,
                                      trackW, static_cast<float> (height) - 8.0f);
        g.setColour (Palette::bgInset);
        g.fillRoundedRectangle (track, 3.0f);
        g.setColour (Palette::borderSubtle);
        g.drawRoundedRectangle (track, 3.0f, 1.0f);

        juce::Rectangle<float> fill (track.getX(), sliderPos, trackW, track.getBottom() - sliderPos);
        g.setColour (Palette::amberCore);
        g.fillRoundedRectangle (fill, 3.0f);

        g.setColour (Palette::textPrimary);
        g.fillRoundedRectangle (cx - 7.0f, sliderPos - 3.5f, 14.0f, 7.0f, 2.5f);
    }
    else
    {
        const float trackH = 4.0f;
        const float cy = static_cast<float> (y) + static_cast<float> (height) * 0.5f;
        juce::Rectangle<float> track (static_cast<float> (x) + 4.0f, cy - trackH * 0.5f,
                                      static_cast<float> (width) - 8.0f, trackH);
        g.setColour (Palette::bgInset);
        g.fillRoundedRectangle (track, 2.0f);

        juce::Rectangle<float> fill (track.getX(), track.getY(),
                                     std::max (0.0f, sliderPos - track.getX()), trackH);
        g.setColour (Palette::amberCore);
        g.fillRoundedRectangle (fill, 2.0f);

        g.setColour (Palette::amberBright);
        g.fillEllipse (sliderPos - 5.5f, cy - 5.5f, 11.0f, 11.0f);
        g.setColour (Palette::bgDark);
        g.drawEllipse (sliderPos - 5.5f, cy - 5.5f, 11.0f, 11.0f, 1.2f);
    }
}

void FlipLookAndFeel::drawButtonBackground (juce::Graphics& g,
                                            juce::Button& button,
                                            const juce::Colour& backgroundColour,
                                            bool shouldDrawButtonAsHighlighted,
                                            bool shouldDrawButtonAsDown)
{
    auto bounds = button.getLocalBounds().toFloat().reduced (0.75f);
    const bool isOn = button.getToggleState();
    const float radius = 5.5f;

    if (isOn)
    {
        g.setColour (Palette::amberGlow.withAlpha (0.28f));
        g.fillRoundedRectangle (bounds.expanded (1.0f), radius + 1.0f);
        juce::ColourGradient grad (Palette::amberCore.withAlpha (0.28f), bounds.getX(), bounds.getY(),
                                   Palette::amberDeep.withAlpha (0.20f), bounds.getX(), bounds.getBottom(), false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (bounds, radius);
        g.setColour (Palette::amberCore);
        g.drawRoundedRectangle (bounds, radius, 1.3f);
    }
    else
    {
        auto col = backgroundColour;
        if (shouldDrawButtonAsDown) col = col.brighter (0.12f);
        else if (shouldDrawButtonAsHighlighted) col = col.brighter (0.07f);
        g.setColour (col);
        g.fillRoundedRectangle (bounds, radius);
        g.setColour (shouldDrawButtonAsHighlighted ? Palette::borderBright : Palette::borderSubtle);
        g.drawRoundedRectangle (bounds, radius, 1.0f);
    }
}

void FlipLookAndFeel::drawToggleButton (juce::Graphics& g,
                                        juce::ToggleButton& button,
                                        bool shouldDrawButtonAsHighlighted,
                                        bool)
{
    auto bounds = button.getLocalBounds().toFloat();
    const float switchW = 34.0f;
    const float switchH = 18.0f;
    auto switchRect = juce::Rectangle<float> (bounds.getRight() - switchW - 2.0f,
                                              bounds.getCentreY() - switchH * 0.5f,
                                              switchW, switchH);
    drawPillSwitch (g, switchRect, button.getToggleState(), shouldDrawButtonAsHighlighted);

    g.setColour (button.getToggleState() ? Palette::textPrimary : Palette::textSecondary);
    g.setFont (juce::FontOptions (12.5f));
    g.drawText (button.getButtonText(),
                bounds.withRight (switchRect.getX() - 6.0f),
                juce::Justification::centredLeft, true);
}

void FlipLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool,
                                    int, int, int, int, juce::ComboBox& box)
{
    auto bounds = juce::Rectangle<float> (0.0f, 0.0f, static_cast<float> (width), static_cast<float> (height)).reduced (0.5f);
    g.setColour (Palette::bgInset);
    g.fillRoundedRectangle (bounds, 5.0f);
    g.setColour (box.isPopupActive() ? Palette::amberCore : Palette::borderSubtle);
    g.drawRoundedRectangle (bounds, 5.0f, 1.0f);

    // Subtle chevron arrow
    const float cx = static_cast<float> (width) - 12.0f;
    const float cy = static_cast<float> (height) * 0.5f;
    juce::Path p;
    p.startNewSubPath (cx - 4.0f, cy - 2.0f);
    p.lineTo (cx, cy + 2.5f);
    p.lineTo (cx + 4.0f, cy - 2.0f);
    g.setColour (Palette::textSecondary);
    g.strokePath (p, juce::PathStrokeType (1.5f));
}

void FlipLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    g.fillAll (Palette::bgCard);
    g.setColour (Palette::borderBright);
    g.drawRect (0, 0, width, height, 1);
}

juce::Font FlipLookAndFeel::getTextButtonFont (juce::TextButton&, int buttonHeight)
{
    return juce::Font (juce::FontOptions (std::clamp (static_cast<float> (buttonHeight) * 0.46f, 10.5f, 12.2f), juce::Font::bold));
}

} // namespace flipdna
