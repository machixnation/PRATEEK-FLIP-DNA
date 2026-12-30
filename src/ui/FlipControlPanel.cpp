#include "FlipControlPanel.h"
#include <cmath>

namespace flipdna
{

FlipHeroButton::FlipHeroButton()
    : juce::Button ("FLIP")
{
    setTooltip ("Generate a brand new musical sample flip arrangement (One-Click Flip)");
}

void FlipHeroButton::paintButton (juce::Graphics& g, bool isHighlighted, bool isDown)
{
    auto bounds = getLocalBounds().toFloat();
    const float d = std::min (bounds.getWidth(), bounds.getHeight()) - 10.0f;
    const float cx = bounds.getCentreX();
    const float cy = bounds.getCentreY();
    const float r = d * 0.5f;

    // Outer ambient warm amber aura
    const float glowStrength = (isDown ? 0.58f : (isHighlighted ? 0.44f : 0.30f)) + pulseAlpha * 0.35f;
    for (int ring = 3; ring >= 1; --ring)
    {
        const float expand = static_cast<float> (ring) * 4.5f;
        g.setColour (Palette::amberCore.withAlpha (glowStrength / static_cast<float> (ring + 1)));
        g.drawEllipse (cx - r - expand, cy - r - expand, (r + expand) * 2.0f, (r + expand) * 2.0f, 3.0f);
    }

    // Dark obsidian metallic disc interior
    juce::ColourGradient discGrad (juce::Colour (0xFF232833), cx - r * 0.35f, cy - r * 0.55f,
                                   juce::Colour (0xFF0A0D12), cx + r * 0.45f, cy + r * 0.65f, true);
    g.setGradientFill (discGrad);
    g.fillEllipse (cx - r, cy - r, d, d);

    // Inner subtle radial warm amber reflection
    juce::ColourGradient innerGlow (Palette::amberCore.withAlpha (isDown ? 0.28f : 0.14f + pulseAlpha * 0.20f),
                                    cx, cy + r * 0.25f,
                                    juce::Colours::transparentBlack, cx, cy - r * 0.8f, true);
    g.setGradientFill (innerGlow);
    g.fillEllipse (cx - r + 4.0f, cy - r + 4.0f, d - 8.0f, d - 8.0f);

    // Glowing primary double neon bezel ring
    juce::ColourGradient ringGrad (Palette::amberBright, cx, cy - r,
                                   Palette::amberDeep, cx, cy + r, false);
    g.setGradientFill (ringGrad);
    g.drawEllipse (cx - r, cy - r, d, d, isDown ? 3.8f : 3.2f);

    g.setColour (Palette::amberBright.withAlpha (0.55f));
    g.drawEllipse (cx - r + 4.5f, cy - r + 4.5f, d - 9.0f, d - 9.0f, 1.0f);

    // Bold italic "FLIP" centerpiece text
    g.setColour (isDown ? Palette::amberBright : Palette::textPrimary);
    g.setFont (juce::FontOptions (std::clamp (d * 0.27f, 22.0f, 40.0f), juce::Font::bold | juce::Font::italic));
    g.drawText ("FLIP",
                juce::Rectangle<float> (cx - r * 0.85f, cy - r * 0.46f, r * 1.7f, r * 0.56f),
                juce::Justification::centred);

    // Glowing vector DNA Double Helix beneath "FLIP" (signature visual from Designer_(2).png!)
    const float hx0 = cx - r * 0.44f;
    const float hx1 = cx + r * 0.44f;
    const float hy = cy + r * 0.30f;
    const float hAmp = r * 0.13f;

    juce::Path strandA, strandB;
    constexpr int kPts = 28;
    for (int i = 0; i <= kPts; ++i)
    {
        const float t = static_cast<float> (i) / static_cast<float> (kPts);
        const float px = hx0 + t * (hx1 - hx0);
        const float phase = t * juce::MathConstants<float>::twoPi * 1.35f;
        const float yA = hy + std::sin (phase) * hAmp;
        const float yB = hy - std::sin (phase) * hAmp;
        if (i == 0)
        {
            strandA.startNewSubPath (px, yA);
            strandB.startNewSubPath (px, yB);
        }
        else
        {
            strandA.lineTo (px, yA);
            strandB.lineTo (px, yB);
        }

        if (i > 1 && i < kPts - 1 && (i % 4 == 0))
        {
            g.setColour (Palette::amberCore.withAlpha (0.65f));
            g.drawLine (px, yA, px, yB, 1.2f);
        }
    }

    g.setColour (Palette::amberBright);
    g.strokePath (strandA, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (Palette::amberCore);
    g.strokePath (strandB, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

FlipControlPanel::FlipControlPanel (MainProcessor& proc)
    : processor (proc)
{
    auto& apvts = processor.getAPVTS();

    styleCaption.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    styleCaption.setColour (juce::Label::textColourId, Palette::amberCore);
    addAndMakeVisible (styleCaption);

    for (int i = 0; i < kNumFlipStyles; ++i)
        styleCombo.addItem (getStyleName (static_cast<FlipStyle> (i)), i + 1);
    styleCombo.onChange = [this] {
        const auto st = static_cast<FlipStyle> (std::max (0, styleCombo.getSelectedItemIndex()));
        const auto prof = StyleEngine::getProfile (st);
        if (auto* sp = processor.getAPVTS().getParameter (ParamIDs::swing))
            sp->setValueNotifyingHost (sp->convertTo0to1 (prof.defaultSwing));
        processor.triggerFlip (false);
    };
    addAndMakeVisible (styleCombo);
    styleAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, ParamIDs::style, styleCombo);

    seedCaption.setFont (juce::FontOptions (11.5f));
    seedCaption.setColour (juce::Label::textColourId, Palette::textSecondary);
    addAndMakeVisible (seedCaption);

    seedEditor.setJustification (juce::Justification::centred);
    seedEditor.setInputRestrictions (10, "0123456789");
    seedEditor.setFont (juce::FontOptions (12.5f, juce::Font::bold));
    seedEditor.onReturnKey = [this] {
        const uint64_t s = static_cast<uint64_t> (std::max<juce::int64> (1, seedEditor.getText().getLargeIntValue()));
        processor.setSeed (s);
        processor.triggerFlip (false);
        unfocusAllComponents();
    };
    addAndMakeVisible (seedEditor);

    diceBtn.setTooltip ("Generate New Deterministic Seed and Flip");
    diceBtn.onClick = [this] {
        heroFlipBtn.triggerPulse();
        processor.triggerFlip (true);
        refreshFromProcessor();
    };
    addAndMakeVisible (diceBtn);

    // Hero FLIP button
    heroFlipBtn.onClick = [this] {
        heroFlipBtn.triggerPulse();
        processor.triggerFlip (true);
        refreshFromProcessor();
    };
    addAndMakeVisible (heroFlipBtn);

    // Configure 4 macro knobs
    auto setupKnob = [&] (KnobSlot& slot, const juce::String& title, const char* paramId)
    {
        slot.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slot.slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slot.slider.onValueChange = [this] { refreshFromProcessor(); };
        addAndMakeVisible (slot.slider);

        slot.title.setText (title, juce::dontSendNotification);
        slot.title.setFont (juce::FontOptions (10.5f, juce::Font::bold));
        slot.title.setColour (juce::Label::textColourId, Palette::textSecondary);
        slot.title.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (slot.title);

        slot.value.setFont (juce::FontOptions (11.5f, juce::Font::bold));
        slot.value.setColour (juce::Label::textColourId, Palette::textPrimary);
        slot.value.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (slot.value);

        slot.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, paramId, slot.slider);
    };

    setupKnob (variationKnob,  "VARIATION",  ParamIDs::variation);
    setupKnob (complexityKnob, "COMPLEXITY", ParamIDs::complexity);
    setupKnob (swingKnob,      "SWING",      ParamIDs::swing);
    setupKnob (intensityKnob,  "INTENSITY",  ParamIDs::intensity);

    // Action bar buttons
    autoFadeBtn.setClickingTogglesState (true);
    autoFadeBtn.setTooltip ("Click-Free Auto-Fade at Slice Boundaries");
    addAndMakeVisible (autoFadeBtn);
    autoFadeAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, ParamIDs::autoFade, autoFadeBtn);

    flipBtn.onClick = [this] { heroFlipBtn.triggerPulse(); processor.triggerFlip (true); refreshFromProcessor(); };
    mutateBtn.onClick = [this] { heroFlipBtn.triggerPulse(); processor.triggerMutate(); refreshFromProcessor(); };
    surpriseBtn.onClick = [this] { heroFlipBtn.triggerPulse(); processor.triggerSurpriseMe(); refreshFromProcessor(); };
    lockBtn.onClick = [this] { showLockMenu(); };
    historyBtn.onClick = [this] { showHistoryMenu(); };
    favoriteBtn.onClick = [this] { processor.toggleFavoriteFlip(); refreshFromProcessor(); };

    for (auto* b : { &flipBtn, &mutateBtn, &surpriseBtn, &lockBtn, &historyBtn, &favoriteBtn })
        addAndMakeVisible (b);

    refreshFromProcessor();
}

void FlipControlPanel::tickAnimation()
{
    heroFlipBtn.decayPulse();
}

void FlipControlPanel::showLockMenu()
{
    const bool lockR = processor.getAPVTS().getRawParameterValue (ParamIDs::lockRhythm)->load() > 0.5f;
    const bool lockM = processor.getAPVTS().getRawParameterValue (ParamIDs::lockMelody)->load() > 0.5f;
    const auto slices = processor.getSlicesSnapshot();
    const int selIdx = processor.getSelectedSliceIndex();
    const bool selLocked = (slices != nullptr && selIdx >= 0 && selIdx < slices->size())
                         && slices->slices[static_cast<size_t> (selIdx)].locked;

    juce::PopupMenu m;
    m.addItem (1, "Lock Selected Slice (" + juce::String (selIdx + 1) + ")", slices != nullptr, selLocked);
    m.addItem (2, "Lock Rhythm (Keep Timing, Swap Chops)", true, lockR);
    m.addItem (3, "Lock Melody (Keep Pitch Contour, New Rhythm)", true, lockM);
    m.addSeparator();
    m.addItem (4, "Unlock All Slices");

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&lockBtn), [this, selIdx] (int id) {
        auto toggleBool = [this] (const char* pid) {
            if (auto* p = processor.getAPVTS().getParameter (pid))
                p->setValueNotifyingHost (p->getValue() > 0.5f ? 0.0f : 1.0f);
        };
        if (id == 1)
        {
            if (auto sl = processor.getSlicesSnapshot(); sl != nullptr && selIdx >= 0 && selIdx < sl->size())
            {
                auto copy = sl->slices[static_cast<size_t> (selIdx)];
                copy.locked = ! copy.locked;
                processor.updateSlice (selIdx, copy, false);
            }
        }
        else if (id == 2) toggleBool (ParamIDs::lockRhythm);
        else if (id == 3) toggleBool (ParamIDs::lockMelody);
        else if (id == 4)
        {
            if (auto sl = processor.getSlicesSnapshot(); sl != nullptr)
            {
                for (int i = 0; i < sl->size(); ++i)
                {
                    if (sl->slices[static_cast<size_t> (i)].locked)
                    {
                        auto copy = sl->slices[static_cast<size_t> (i)];
                        copy.locked = false;
                        processor.updateSlice (i, copy, false);
                    }
                }
            }
        }
        refreshFromProcessor();
    });
}

void FlipControlPanel::showHistoryMenu()
{
    const auto hist = processor.getFlipHistory();
    const int curIdx = processor.getFlipHistoryIndex();

    juce::PopupMenu m;
    m.addSectionHeader ("FLIP HISTORY (" + juce::String (hist.size()) + ")");
    for (int i = static_cast<int> (hist.size()) - 1; i >= 0; --i)
    {
        const auto& h = hist[static_cast<size_t> (i)];
        const juce::String tag = (h.isFavorite ? "[FAV] " : "") + h.label;
        m.addItem (1000 + i, tag, true, i == curIdx);
    }

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&historyBtn), [this] (int id) {
        if (id >= 1000)
            processor.jumpToHistoryIndex (id - 1000);
        refreshFromProcessor();
    });
}

void FlipControlPanel::refreshFromProcessor()
{
    if (! seedEditor.hasKeyboardFocus (true))
        seedEditor.setText (juce::String (static_cast<juce::int64> (processor.getSeed())), juce::dontSendNotification);

    variationKnob.value.setText (juce::String (static_cast<int> (std::round (variationKnob.slider.getValue() * 100.0))) + "%", juce::dontSendNotification);
    complexityKnob.value.setText (juce::String (static_cast<int> (std::round (complexityKnob.slider.getValue() * 100.0))) + "%", juce::dontSendNotification);
    swingKnob.value.setText (juce::String (static_cast<int> (std::round (swingKnob.slider.getValue() * 100.0))) + "%", juce::dontSendNotification);
    intensityKnob.value.setText (juce::String (static_cast<int> (std::round (intensityKnob.slider.getValue() * 100.0))) + "%", juce::dontSendNotification);

    const bool anyLock = processor.getAPVTS().getRawParameterValue (ParamIDs::lockRhythm)->load() > 0.5f
                      || processor.getAPVTS().getRawParameterValue (ParamIDs::lockMelody)->load() > 0.5f;
    lockBtn.setToggleState (anyLock, juce::dontSendNotification);
    favoriteBtn.setToggleState (processor.isCurrentFlipFavorite(), juce::dontSendNotification);
}

void FlipControlPanel::paint (juce::Graphics& g)
{
    FlipLookAndFeel::drawHardwareCard (g, getLocalBounds().toFloat(), 9.0f, false);

    // Subtle radial warmth behind hero FLIP button
    const auto c = heroFlipBtn.getBounds().toFloat().getCentre();
    juce::ColourGradient aura (Palette::amberCore.withAlpha (0.09f), c.x, c.y,
                               juce::Colours::transparentBlack, c.x, c.y - 120.0f, true);
    g.setGradientFill (aura);
    g.fillEllipse (c.x - 135.0f, c.y - 100.0f, 270.0f, 200.0f);
}

void FlipControlPanel::resized()
{
    auto area = getLocalBounds().reduced (10, 8);

    // Top row: Style dropdown on left, Seed box + Dice on right
    auto topRow = area.removeFromTop (28);
    styleCaption.setBounds (topRow.removeFromLeft (48));
    styleCombo.setBounds (topRow.removeFromLeft (152).reduced (1));

    diceBtn.setBounds (topRow.removeFromRight (44).reduced (1));
    seedEditor.setBounds (topRow.removeFromRight (82).reduced (1));
    seedCaption.setBounds (topRow.removeFromRight (40));

    // Bottom action button strip
    auto btnRow = area.removeFromBottom (32);
    area.removeFromBottom (4);
    const int btnCount = 7;
    const int bw = btnRow.getWidth() / btnCount;
    autoFadeBtn.setBounds (btnRow.removeFromLeft (bw).reduced (2));
    flipBtn.setBounds (btnRow.removeFromLeft (bw).reduced (2));
    mutateBtn.setBounds (btnRow.removeFromLeft (bw).reduced (2));
    surpriseBtn.setBounds (btnRow.removeFromLeft (bw).reduced (2));
    lockBtn.setBounds (btnRow.removeFromLeft (bw).reduced (2));
    historyBtn.setBounds (btnRow.removeFromLeft (bw).reduced (2));
    favoriteBtn.setBounds (btnRow.reduced (2));

    // Center hero stage: 2 knobs left | big circular FLIP button | 2 knobs right
    const int heroSize = std::clamp (std::min (area.getHeight(), area.getWidth() / 3), 118, 178);
    auto centerRect = area.withSizeKeepingCentre (heroSize, heroSize);
    heroFlipBtn.setBounds (centerRect);

    auto leftArea = area.withRight (centerRect.getX() - 8);
    auto rightArea = area.withLeft (centerRect.getRight() + 8);

    auto layoutKnobPair = [] (juce::Rectangle<int> region, KnobSlot& k1, KnobSlot& k2)
    {
        const int halfW = region.getWidth() / 2;
        auto layoutOne = [] (juce::Rectangle<int> r, KnobSlot& k)
        {
            auto box = r.reduced (4, 14);
            k.title.setBounds (box.removeFromTop (18));
            k.value.setBounds (box.removeFromBottom (18));
            const int kd = std::min (86, std::min (box.getWidth(), box.getHeight()));
            k.slider.setBounds (box.withSizeKeepingCentre (kd, kd));
        };
        layoutOne (region.removeFromLeft (halfW), k1);
        layoutOne (region, k2);
    };

    layoutKnobPair (leftArea, variationKnob, complexityKnob);
    layoutKnobPair (rightArea, swingKnob, intensityKnob);
}

} // namespace flipdna
