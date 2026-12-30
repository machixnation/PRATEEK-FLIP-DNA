#include "PianoKeyboardBar.h"
#include <cmath>

namespace flipdna
{

VirtualPianoComponent::VirtualPianoComponent (MainProcessor& proc)
    : processor (proc)
{
}

bool VirtualPianoComponent::isBlackKey (int midiNote) noexcept
{
    const int pc = midiNote % 12;
    return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
}

void VirtualPianoComponent::updateActiveSlices()
{
    const uint64_t m = processor.getActiveSliceMask();
    const auto sl = processor.getSlicesSnapshot();
    const int cnt = sl != nullptr ? sl->size() : 0;
    if (m != activeMask || cnt != mappedSliceCount)
    {
        activeMask = m;
        mappedSliceCount = cnt;
        repaint();
    }
}

void VirtualPianoComponent::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (Palette::bgDark);
    g.fillRoundedRectangle (bounds, 4.0f);

    // Count white keys
    int whiteCount = 0;
    for (int n = kStartNote; n < kStartNote + kNumNotes; ++n)
        if (! isBlackKey (n))
            ++whiteCount;

    const float whiteW = bounds.getWidth() / static_cast<float> (std::max (1, whiteCount));
    const float whiteH = bounds.getHeight();
    const float blackW = whiteW * 0.62f;
    const float blackH = whiteH * 0.60f;

    // 1. Draw White Keys
    int wIdx = 0;
    for (int n = kStartNote; n < kStartNote + kNumNotes; ++n)
    {
        if (isBlackKey (n))
            continue;
        const int sliceIdx = n - kStartNote;
        const bool isActive = (n == mouseHeldNote)
                           || (sliceIdx >= 0 && sliceIdx < 64 && ((activeMask & (1ULL << static_cast<uint64_t> (sliceIdx))) != 0));
        const bool hasSlice = (sliceIdx >= 0 && sliceIdx < mappedSliceCount);

        juce::Rectangle<float> kr (bounds.getX() + static_cast<float> (wIdx) * whiteW, bounds.getY(), whiteW - 1.0f, whiteH);

        if (isActive)
        {
            juce::ColourGradient glow (Palette::amberBright, kr.getX(), kr.getY(),
                                       Palette::amberCore, kr.getX(), kr.getBottom(), false);
            g.setGradientFill (glow);
        }
        else
        {
            juce::ColourGradient ivory (juce::Colour (0xFFDCE1EA), kr.getX(), kr.getY(),
                                        juce::Colour (0xFFA9B2C0), kr.getX(), kr.getBottom(), false);
            g.setGradientFill (ivory);
        }
        g.fillRoundedRectangle (kr, 2.0f);

        // Subtle cyan dot on mapped slice keys
        if (hasSlice && ! isActive)
        {
            g.setColour (Palette::amberCore.withAlpha (0.75f));
            g.fillEllipse (kr.getCentreX() - 2.2f, kr.getBottom() - 8.5f, 4.4f, 4.4f);
        }

        ++wIdx;
    }

    // 2. Draw Black Keys
    wIdx = 0;
    for (int n = kStartNote; n < kStartNote + kNumNotes; ++n)
    {
        if (! isBlackKey (n))
        {
            ++wIdx;
            continue;
        }
        const int sliceIdx = n - kStartNote;
        const bool isActive = (n == mouseHeldNote)
                           || (sliceIdx >= 0 && sliceIdx < 64 && ((activeMask & (1ULL << static_cast<uint64_t> (sliceIdx))) != 0));
        const bool hasSlice = (sliceIdx >= 0 && sliceIdx < mappedSliceCount);

        const float bx = bounds.getX() + static_cast<float> (wIdx) * whiteW - blackW * 0.5f;
        juce::Rectangle<float> kr (bx, bounds.getY(), blackW, blackH);

        if (isActive)
        {
            g.setColour (Palette::amberCore);
        }
        else
        {
            juce::ColourGradient ebony (juce::Colour (0xFF282E3A), kr.getX(), kr.getY(),
                                        juce::Colour (0xFF0A0D12), kr.getX(), kr.getBottom(), false);
            g.setGradientFill (ebony);
        }
        g.fillRoundedRectangle (kr, 2.0f);
        g.setColour (Palette::bgDark);
        g.drawRoundedRectangle (kr, 2.0f, 0.8f);

        if (hasSlice && ! isActive)
        {
            g.setColour (Palette::amberCore.withAlpha (0.80f));
            g.fillEllipse (kr.getCentreX() - 1.8f, kr.getBottom() - 7.0f, 3.6f, 3.6f);
        }
    }
}

int VirtualPianoComponent::hitTestNote (juce::Point<float> pos) const
{
    auto bounds = getLocalBounds().toFloat().reduced (1.0f);
    if (! bounds.contains (pos))
        return -1;

    int whiteCount = 0;
    for (int n = kStartNote; n < kStartNote + kNumNotes; ++n)
        if (! isBlackKey (n))
            ++whiteCount;

    const float whiteW = bounds.getWidth() / static_cast<float> (std::max (1, whiteCount));
    const float blackW = whiteW * 0.62f;
    const float blackH = bounds.getHeight() * 0.60f;

    // Check black keys first (they sit on top)
    int wIdx = 0;
    for (int n = kStartNote; n < kStartNote + kNumNotes; ++n)
    {
        if (! isBlackKey (n))
        {
            ++wIdx;
            continue;
        }
        const float bx = bounds.getX() + static_cast<float> (wIdx) * whiteW - blackW * 0.5f;
        juce::Rectangle<float> kr (bx, bounds.getY(), blackW, blackH);
        if (kr.contains (pos))
            return n;
    }

    // Check white keys
    wIdx = 0;
    for (int n = kStartNote; n < kStartNote + kNumNotes; ++n)
    {
        if (isBlackKey (n))
            continue;
        juce::Rectangle<float> kr (bounds.getX() + static_cast<float> (wIdx) * whiteW, bounds.getY(), whiteW, bounds.getHeight());
        if (kr.contains (pos))
            return n;
        ++wIdx;
    }
    return -1;
}

void VirtualPianoComponent::mouseDown (const juce::MouseEvent& e)
{
    const int note = hitTestNote (e.position);
    if (note >= 0)
    {
        mouseHeldNote = note;
        const float vel = std::clamp (0.45f + 0.55f * (e.position.y / static_cast<float> (std::max (1, getHeight()))), 0.3f, 1.0f);
        processor.triggerUiNoteOn (note, vel);
        const int sliceIdx = note - kStartNote;
        if (auto sl = processor.getSlicesSnapshot(); sl != nullptr && sliceIdx >= 0 && sliceIdx < sl->size())
            processor.setSelectedSliceIndex (sliceIdx);
        repaint();
    }
}

void VirtualPianoComponent::mouseDrag (const juce::MouseEvent& e)
{
    const int note = hitTestNote (e.position);
    if (note != mouseHeldNote)
    {
        if (mouseHeldNote >= 0)
            processor.triggerUiNoteOff (mouseHeldNote);
        mouseHeldNote = note;
        if (mouseHeldNote >= 0)
            processor.triggerUiNoteOn (mouseHeldNote, 0.88f);
        repaint();
    }
}

void VirtualPianoComponent::mouseUp (const juce::MouseEvent&)
{
    if (mouseHeldNote >= 0)
    {
        processor.triggerUiNoteOff (mouseHeldNote);
        mouseHeldNote = -1;
        repaint();
    }
}

// =========================================================================

PianoKeyboardBar::PianoKeyboardBar (MainProcessor& proc)
    : processor (proc), piano (proc)
{
    auto& apvts = processor.getAPVTS();

    globalPitchKnob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    globalPitchKnob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    globalPitchKnob.onValueChange = [this] {
        pitchVal.setText (juce::String (static_cast<int> (std::round (globalPitchKnob.getValue()))) + " st", juce::dontSendNotification);
    };
    globalPitchKnob.onDragEnd = [this] { processor.triggerStretchPreRenderAsync(); };
    addAndMakeVisible (globalPitchKnob);
    pitchAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, ParamIDs::globalPitch, globalPitchKnob);

    pitchLbl.setFont (juce::FontOptions (10.5f));
    pitchLbl.setColour (juce::Label::textColourId, Palette::textSecondary);
    pitchLbl.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (pitchLbl);

    pitchVal.setFont (juce::FontOptions (10.5f, juce::Font::bold));
    pitchVal.setColour (juce::Label::textColourId, Palette::textPrimary);
    pitchVal.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (pitchVal);

    modWheelSlider.setSliderStyle (juce::Slider::LinearVertical);
    modWheelSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    modWheelSlider.setRange (0.0, 1.0, 0.01);
    modWheelSlider.setValue (0.0);
    modWheelSlider.onValueChange = [this] { processor.setUiModWheel (static_cast<float> (modWheelSlider.getValue())); };
    addAndMakeVisible (modWheelSlider);

    modLbl.setFont (juce::FontOptions (10.5f));
    modLbl.setColour (juce::Label::textColourId, Palette::textSecondary);
    modLbl.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (modLbl);

    addAndMakeVisible (piano);

    voicesLbl.setFont (juce::FontOptions (10.5f));
    voicesLbl.setColour (juce::Label::textColourId, Palette::textSecondary);
    addAndMakeVisible (voicesLbl);

    for (int v : { 1, 2, 4, 8, 12, 16, 24, 32 })
        voicesBox.addItem (juce::String (v), v);
    voicesBox.setSelectedId (8, juce::dontSendNotification);
    voicesBox.onChange = [this] {
        if (auto* p = processor.getAPVTS().getParameter (ParamIDs::maxVoices))
            p->setValueNotifyingHost (p->convertTo0to1 (static_cast<float> (voicesBox.getSelectedId())));
    };
    addAndMakeVisible (voicesBox);

    polyBtn.setClickingTogglesState (true);
    polyBtn.onStateChange = [this] { polyBtn.setButtonText (polyBtn.getToggleState() ? "Poly" : "Mono"); };
    addAndMakeVisible (polyBtn);
    polyAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, ParamIDs::polyMode, polyBtn);

    exportBtn.onClick = [this] { if (onClickExport) onClickExport(); };
    addAndMakeVisible (exportBtn);

    refreshFromProcessor();
}

void PianoKeyboardBar::refreshFromProcessor()
{
    const int v = static_cast<int> (processor.getAPVTS().getRawParameterValue (ParamIDs::maxVoices)->load());
    if (voicesBox.indexOfItemId (v) >= 0)
        voicesBox.setSelectedId (v, juce::dontSendNotification);
    pitchVal.setText (juce::String (static_cast<int> (std::round (globalPitchKnob.getValue()))) + " st", juce::dontSendNotification);
    piano.updateActiveSlices();
}

void PianoKeyboardBar::updateActiveSlices()
{
    piano.updateActiveSlices();
}

void PianoKeyboardBar::paint (juce::Graphics& g)
{
    FlipLookAndFeel::drawHardwareCard (g, getLocalBounds().toFloat(), 8.0f, false);
}

void PianoKeyboardBar::resized()
{
    auto area = getLocalBounds().reduced (8, 6);

    auto leftCtrl = area.removeFromLeft (112);
    auto pArea = leftCtrl.removeFromLeft (60);
    pitchVal.setBounds (pArea.removeFromBottom (13));
    pitchLbl.setBounds (pArea.removeFromBottom (13));
    const int pd = std::min (pArea.getWidth(), pArea.getHeight());
    globalPitchKnob.setBounds (pArea.withSizeKeepingCentre (pd, pd));

    auto mArea = leftCtrl;
    modLbl.setBounds (mArea.removeFromBottom (14));
    modWheelSlider.setBounds (mArea);

    auto rightCtrl = area.removeFromRight (114);
    auto vRow = rightCtrl.removeFromTop (24);
    voicesLbl.setBounds (vRow.removeFromLeft (44));
    voicesBox.setBounds (vRow.reduced (1));
    rightCtrl.removeFromTop (4);
    polyBtn.setBounds (rightCtrl.removeFromTop (24).reduced (1));
    rightCtrl.removeFromTop (4);
    exportBtn.setBounds (rightCtrl.removeFromTop (24).reduced (1));

    piano.setBounds (area.reduced (8, 0));
}

} // namespace flipdna
