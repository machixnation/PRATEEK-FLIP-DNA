#include "SliceEditPanel.h"
#include <cmath>

namespace flipdna
{

namespace
{
// Rich interactive popover for fine-tuning all Master FX parameters (Filter, Tape, Comp, Transient, Reverb, Delay, Width, Humanize)
class FxDetailPopover : public juce::Component
{
public:
    explicit FxDetailPopover (juce::AudioProcessorValueTreeState& state)
    {
        auto addRow = [&] (const juce::String& name, const char* paramId)
        {
            auto r = std::make_unique<Row>();
            r->label.setText (name, juce::dontSendNotification);
            r->label.setFont (juce::FontOptions (11.5f));
            r->label.setColour (juce::Label::textColourId, Palette::textSecondary);
            addAndMakeVisible (r->label);

            r->slider.setSliderStyle (juce::Slider::LinearHorizontal);
            r->slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 48, 18);
            addAndMakeVisible (r->slider);

            r->att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, r->slider);
            rows.push_back (std::move (r));
        };

        addRow ("Tape Saturation", ParamIDs::fxTapeSat);
        addRow ("Tape Wow",        ParamIDs::fxTapeWow);
        addRow ("Tape Flutter",    ParamIDs::fxTapeFlutter);
        addRow ("Tape Noise",      ParamIDs::fxTapeNoise);
        addRow ("Comp Threshold",  ParamIDs::fxCompThresh);
        addRow ("Comp Ratio",      ParamIDs::fxCompRatio);
        addRow ("Transient Atk",   ParamIDs::fxTransAttack);
        addRow ("Transient Sus",   ParamIDs::fxTransSustain);
        addRow ("Reverb Mix",      ParamIDs::fxReverbMix);
        addRow ("Reverb Size",     ParamIDs::fxReverbSize);
        addRow ("Delay Mix",       ParamIDs::fxDelayMix);
        addRow ("Delay Feedback",  ParamIDs::fxDelayFeedback);
        addRow ("Stereo Width",    ParamIDs::stereoWidth);
        addRow ("Humanize",        ParamIDs::humanize);
        addRow ("Output Gain dB",  ParamIDs::outputGainDb);

        setSize (310, static_cast<int> (rows.size()) * 25 + 24);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Palette::bgCard);
        g.setColour (Palette::amberCore);
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText ("MASTER FX & CHARACTER", 10, 4, getWidth() - 20, 18, juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (10, 4).withTrimmedTop (22);
        for (auto& r : rows)
        {
            auto row = b.removeFromTop (24);
            r->label.setBounds (row.removeFromLeft (108));
            r->slider.setBounds (row);
        }
    }

private:
    struct Row
    {
        juce::Label label;
        juce::Slider slider;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    };
    std::vector<std::unique_ptr<Row>> rows;
};
} // namespace

SliceEditPanel::SliceEditPanel (MainProcessor& proc)
    : processor (proc)
{
    auto& apvts = processor.getAPVTS();

    prevSliceBtn.onClick = [this] {
        const auto sl = processor.getSlicesSnapshot();
        if (sl != nullptr && ! sl->empty())
        {
            const int cur = processor.getSelectedSliceIndex();
            processor.setSelectedSliceIndex ((cur - 1 + sl->size()) % sl->size());
            refreshFromProcessor();
        }
    };
    nextSliceBtn.onClick = [this] {
        const auto sl = processor.getSlicesSnapshot();
        if (sl != nullptr && ! sl->empty())
        {
            const int cur = processor.getSelectedSliceIndex();
            processor.setSelectedSliceIndex ((cur + 1) % sl->size());
            refreshFromProcessor();
        }
    };
    sliceIndexLabel.setFont (juce::FontOptions (11.5f, juce::Font::bold));
    sliceIndexLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (prevSliceBtn);
    addAndMakeVisible (nextSliceBtn);
    addAndMakeVisible (sliceIndexLabel);

    lockSliceBtn.setClickingTogglesState (true);
    lockSliceBtn.setTooltip ("Lock This Slice Against Flip Randomization");
    lockSliceBtn.onClick = [this] { commitSliceEdit (false); };
    addAndMakeVisible (lockSliceBtn);

    auto setupRotary = [this] (juce::Slider& s, double minV, double maxV, double step, bool reStretchOnEnd)
    {
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s.setRange (minV, maxV, step);
        s.onValueChange = [this] { if (! updatingFromModel) commitSliceEdit (false); };
        if (reStretchOnEnd)
            s.onDragEnd = [this] { commitSliceEdit (true); };
        addAndMakeVisible (s);
    };

    setupRotary (pitchKnob, -24.0, 24.0, 1.0, true);
    setupRotary (gainKnob, -24.0, 12.0, 0.2, false);
    setupRotary (panKnob, -1.0, 1.0, 0.02, false);

    auto setupLabel = [this] (juce::Label& l, juce::Colour col, float sz)
    {
        l.setFont (juce::FontOptions (sz));
        l.setColour (juce::Label::textColourId, col);
        l.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (l);
    };

    setupLabel (pitchLbl, Palette::textSecondary, 10.5f);
    setupLabel (gainLbl,  Palette::textSecondary, 10.5f);
    setupLabel (panLbl,   Palette::textSecondary, 10.5f);
    setupLabel (pitchVal, Palette::textPrimary, 10.5f);
    setupLabel (gainVal,  Palette::textPrimary, 10.5f);
    setupLabel (panVal,   Palette::textPrimary, 10.5f);

    reverseBtn.setClickingTogglesState (true);
    reverseBtn.onClick = [this] { commitSliceEdit (false); };
    addAndMakeVisible (reverseBtn);

    loopBtn.setClickingTogglesState (true);
    loopBtn.onClick = [this] { commitSliceEdit (false); };
    addAndMakeVisible (loopBtn);

    stretchLbl.setFont (juce::FontOptions (10.5f));
    stretchLbl.setColour (juce::Label::textColourId, Palette::textSecondary);
    addAndMakeVisible (stretchLbl);

    stretchSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    stretchSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    stretchSlider.setRange (0.5, 2.0, 0.01);
    stretchSlider.setValue (1.0);
    stretchSlider.onValueChange = [this] { if (! updatingFromModel) commitSliceEdit (false); };
    stretchSlider.onDragEnd = [this] { commitSliceEdit (true); };
    addAndMakeVisible (stretchSlider);

    // Filter
    filterModeBox.addItemList ({ "LP", "HP", "BP" }, 1);
    filterModeBox.onChange = [this] { if (! updatingFromModel) commitSliceEdit (false); };
    addAndMakeVisible (filterModeBox);

    setupRotary (cutoffKnob, 60.0, 20000.0, 1.0, false);
    cutoffKnob.setSkewFactorFromMidPoint (1800.0);
    setupRotary (resoKnob, 0.5, 6.0, 0.02, false);
    setupLabel (cutoffLbl, Palette::textSecondary, 10.5f);
    setupLabel (resoLbl,   Palette::textSecondary, 10.5f);

    // Envelope (ADSR)
    setupRotary (attKnob, 1.0, 800.0, 1.0, false);
    attKnob.setSkewFactorFromMidPoint (50.0);
    setupRotary (decKnob, 10.0, 2000.0, 1.0, false);
    decKnob.setSkewFactorFromMidPoint (200.0);
    setupRotary (susKnob, 0.0, 1.0, 0.01, false);
    setupRotary (relKnob, 5.0, 2000.0, 1.0, false);
    relKnob.setSkewFactorFromMidPoint (150.0);

    setupLabel (attLbl, Palette::textSecondary, 10.5f);
    setupLabel (decLbl, Palette::textSecondary, 10.5f);
    setupLabel (susLbl, Palette::textSecondary, 10.5f);
    setupLabel (relLbl, Palette::textSecondary, 10.5f);

    // FX switches
    addAndMakeVisible (tapeToggle);
    addAndMakeVisible (compToggle);
    addAndMakeVisible (reverbToggle);
    addAndMakeVisible (delayToggle);
    fxDetailBtn.setTooltip ("Open Master FX, Tape, Dynamics, Space & Humanize Controls");
    fxDetailBtn.onClick = [this] { showFxDetailPopover(); };
    addAndMakeVisible (fxDetailBtn);

    tapeAtt   = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, ParamIDs::fxTapeEnable, tapeToggle);
    compAtt   = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, ParamIDs::fxCompEnable, compToggle);
    reverbAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, ParamIDs::fxReverbEnable, reverbToggle);
    delayAtt  = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, ParamIDs::fxDelayEnable, delayToggle);

    refreshFromProcessor();
}

void SliceEditPanel::showFxDetailPopover()
{
    auto pop = std::make_unique<FxDetailPopover> (processor.getAPVTS());
    juce::CallOutBox::launchAsynchronously (std::move (pop), fxDetailBtn.getScreenBounds(), nullptr);
}

void SliceEditPanel::refreshFromProcessor()
{
    const auto slices = processor.getSlicesSnapshot();
    if (slices == nullptr || slices->empty())
        return;

    const int idx = std::clamp (processor.getSelectedSliceIndex(), 0, slices->size() - 1);
    const auto& sl = slices->slices[static_cast<size_t> (idx)];

    updatingFromModel = true;
    sliceIndexLabel.setText ("Slice " + juce::String (idx + 1) + " of " + juce::String (slices->size()), juce::dontSendNotification);
    lockSliceBtn.setToggleState (sl.locked, juce::dontSendNotification);

    pitchKnob.setValue (sl.pitchSemitones, juce::dontSendNotification);
    gainKnob.setValue (sl.gainDb, juce::dontSendNotification);
    panKnob.setValue (sl.pan, juce::dontSendNotification);

    pitchVal.setText (juce::String (static_cast<int> (std::round (sl.pitchSemitones))) + " st", juce::dontSendNotification);
    gainVal.setText (juce::String (sl.gainDb, 1) + " dB", juce::dontSendNotification);
    panVal.setText (juce::String (static_cast<int> (std::round (sl.pan * 100.0f))) + " %", juce::dontSendNotification);

    reverseBtn.setToggleState (sl.reverse, juce::dontSendNotification);
    loopBtn.setToggleState (sl.loop, juce::dontSendNotification);
    stretchSlider.setValue (sl.timeStretchRatio, juce::dontSendNotification);

    filterModeBox.setSelectedId (static_cast<int> (sl.filterMode) + 1, juce::dontSendNotification);
    cutoffKnob.setValue (sl.filterCutoffHz, juce::dontSendNotification);
    resoKnob.setValue (sl.filterResonance, juce::dontSendNotification);

    attKnob.setValue (sl.attackMs, juce::dontSendNotification);
    decKnob.setValue (sl.decayMs, juce::dontSendNotification);
    susKnob.setValue (sl.sustain, juce::dontSendNotification);
    relKnob.setValue (sl.releaseMs, juce::dontSendNotification);

    updatingFromModel = false;
}

void SliceEditPanel::commitSliceEdit (bool reStretch)
{
    const auto slices = processor.getSlicesSnapshot();
    if (slices == nullptr || slices->empty())
        return;

    const int idx = std::clamp (processor.getSelectedSliceIndex(), 0, slices->size() - 1);
    Slice copy = slices->slices[static_cast<size_t> (idx)];

    copy.locked = lockSliceBtn.getToggleState();
    copy.pitchSemitones = static_cast<float> (pitchKnob.getValue());
    copy.gainDb = static_cast<float> (gainKnob.getValue());
    copy.pan = static_cast<float> (panKnob.getValue());
    copy.reverse = reverseBtn.getToggleState();
    copy.direction = copy.reverse ? PlaybackDirection::Reverse : PlaybackDirection::Forward;
    copy.loop = loopBtn.getToggleState();
    copy.timeStretchRatio = static_cast<float> (stretchSlider.getValue());
    copy.filterMode = static_cast<FilterMode> (std::max (0, filterModeBox.getSelectedItemIndex()));
    copy.filterCutoffHz = static_cast<float> (cutoffKnob.getValue());
    copy.filterResonance = static_cast<float> (resoKnob.getValue());
    copy.attackMs = static_cast<float> (attKnob.getValue());
    copy.decayMs = static_cast<float> (decKnob.getValue());
    copy.sustain = static_cast<float> (susKnob.getValue());
    copy.releaseMs = static_cast<float> (relKnob.getValue());

    processor.updateSlice (idx, copy, reStretch);
    refreshFromProcessor();
}

void SliceEditPanel::paint (juce::Graphics& g)
{
    auto drawHeader = [&] (const juce::Rectangle<int>& card, const juce::String& title)
    {
        FlipLookAndFeel::drawHardwareCard (g, card.toFloat(), 8.0f, false);
        g.setColour (Palette::amberCore);
        g.fillRoundedRectangle (static_cast<float> (card.getX()) + 9.0f,
                                static_cast<float> (card.getY()) + 9.0f, 3.0f, 11.0f, 1.5f);
        g.setColour (Palette::textSecondary);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (title, card.getX() + 17, card.getY() + 6, card.getWidth() - 24, 16, juce::Justification::centredLeft);
    };

    drawHeader (sliceCardBounds, "SLICE EDIT");
    drawHeader (filterCardBounds, "FILTER");
    drawHeader (envCardBounds, "ENVELOPE");
    drawHeader (fxCardBounds, "FX");
}

void SliceEditPanel::resized()
{
    auto area = getLocalBounds().reduced (4, 2);
    const int totalH = area.getHeight();
    const int gap = 5;
    const int sliceH  = std::clamp (static_cast<int> (totalH * 0.34f), 178, 220);
    const int filterH = std::clamp (static_cast<int> (totalH * 0.175f), 88, 112);
    const int envH    = std::clamp (static_cast<int> (totalH * 0.155f), 78, 100);

    // 1. SLICE EDIT card
    sliceCardBounds = area.removeFromTop (sliceH);
    {
        auto inner = sliceCardBounds.reduced (8, 4).withTrimmedTop (18);
        auto selRow = inner.removeFromTop (22);
        prevSliceBtn.setBounds (selRow.removeFromLeft (24).reduced (1));
        lockSliceBtn.setBounds (selRow.removeFromRight (40).reduced (1));
        nextSliceBtn.setBounds (selRow.removeFromRight (24).reduced (1));
        sliceIndexLabel.setBounds (selRow);

        inner.removeFromTop (3);
        const int stretchH = 22;
        const int btnH = 24;
        auto stretchRow = inner.removeFromBottom (stretchH);
        inner.removeFromBottom (3);
        auto btnRow = inner.removeFromBottom (btnH);
        inner.removeFromBottom (3);

        auto knobRow = inner;
        const int kw = knobRow.getWidth() / 3;
        auto placeK = [] (juce::Rectangle<int> r, juce::Slider& s, juce::Label& t, juce::Label& v)
        {
            v.setBounds (r.removeFromBottom (13));
            t.setBounds (r.removeFromBottom (12));
            const int d = std::min (r.getWidth(), r.getHeight());
            s.setBounds (r.withSizeKeepingCentre (d, d));
        };
        placeK (knobRow.removeFromLeft (kw), pitchKnob, pitchLbl, pitchVal);
        placeK (knobRow.removeFromLeft (kw), gainKnob,  gainLbl,  gainVal);
        placeK (knobRow,                     panKnob,   panLbl,   panVal);

        const int bw = btnRow.getWidth() / 2;
        reverseBtn.setBounds (btnRow.removeFromLeft (bw).reduced (2));
        loopBtn.setBounds (btnRow.reduced (2));

        stretchLbl.setBounds (stretchRow.removeFromLeft (46));
        stretchSlider.setBounds (stretchRow);
    }

    area.removeFromTop (gap);

    // 2. FILTER card
    filterCardBounds = area.removeFromTop (filterH);
    {
        auto inner = filterCardBounds.reduced (8, 4).withTrimmedTop (18);
        auto topR = inner.removeFromTop (20);
        filterModeBox.setBounds (topR.removeFromRight (70));

        auto kRow = inner;
        const int hw = kRow.getWidth() / 2;
        auto k1 = kRow.removeFromLeft (hw);
        cutoffLbl.setBounds (k1.removeFromBottom (13));
        const int d1 = std::min (k1.getWidth(), k1.getHeight());
        cutoffKnob.setBounds (k1.withSizeKeepingCentre (d1, d1));

        resoLbl.setBounds (kRow.removeFromBottom (13));
        const int d2 = std::min (kRow.getWidth(), kRow.getHeight());
        resoKnob.setBounds (kRow.withSizeKeepingCentre (d2, d2));
    }

    area.removeFromTop (gap);

    // 3. ENVELOPE card
    envCardBounds = area.removeFromTop (envH);
    {
        auto inner = envCardBounds.reduced (8, 4).withTrimmedTop (18);
        const int ew = inner.getWidth() / 4;
        auto placeEnv = [] (juce::Rectangle<int> r, juce::Slider& s, juce::Label& l)
        {
            l.setBounds (r.removeFromBottom (14));
            const int d = std::min (r.getWidth(), r.getHeight());
            s.setBounds (r.withSizeKeepingCentre (d, d));
        };
        placeEnv (inner.removeFromLeft (ew), attKnob, attLbl);
        placeEnv (inner.removeFromLeft (ew), decKnob, decLbl);
        placeEnv (inner.removeFromLeft (ew), susKnob, susLbl);
        placeEnv (inner,                     relKnob, relLbl);
    }

    area.removeFromTop (gap);

    // 4. FX card
    fxCardBounds = area;
    {
        auto headerArea = fxCardBounds.reduced (8, 3).removeFromTop (19);
        fxDetailBtn.setBounds (headerArea.removeFromRight (44));

        auto inner = fxCardBounds.reduced (10, 4).withTrimmedTop (20);
        const float rh = static_cast<float> (inner.getHeight()) / 4.0f;
        juce::ToggleButton* toggles[4] = { &tapeToggle, &compToggle, &reverbToggle, &delayToggle };
        for (int i = 0; i < 4; ++i)
        {
            const int y0 = inner.getY() + static_cast<int> (std::round (static_cast<float> (i) * rh));
            const int y1 = inner.getY() + static_cast<int> (std::round (static_cast<float> (i + 1) * rh));
            toggles[i]->setBounds (inner.getX(), y0, inner.getWidth(), std::max (18, y1 - y0));
        }
    }
}

} // namespace flipdna
