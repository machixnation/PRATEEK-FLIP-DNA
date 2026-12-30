#include "LeftSidebarComponent.h"

namespace flipdna
{

LeftSidebarComponent::LeftSidebarComponent (MainProcessor& proc)
    : processor (proc)
{
    auto& apvts = processor.getAPVTS();

    sampleNameLabel.setFont (juce::FontOptions (12.5f, juce::Font::bold));
    sampleNameLabel.setColour (juce::Label::textColourId, Palette::textPrimary);
    addAndMakeVisible (sampleNameLabel);

    sampleMetaLabel.setFont (juce::FontOptions (10.5f));
    sampleMetaLabel.setColour (juce::Label::textColourId, Palette::textSecondary);
    addAndMakeVisible (sampleMetaLabel);

    loadSampleBtn.setTooltip ("Browse WAV, AIFF, FLAC, or MP3 audio sample");
    loadSampleBtn.onClick = [this] { browseForSample(); };
    addAndMakeVisible (loadSampleBtn);

    static constexpr const char* kChopLabels[5] = { "Transient", "Grid", "Smart", "Phrase", "Manual" };
    for (int i = 0; i < 5; ++i)
    {
        auto& btn = chopModeBtns[static_cast<size_t> (i)];
        btn.setButtonText (kChopLabels[i]);
        btn.onClick = [this, i] {
            if (auto* p = processor.getAPVTS().getParameter (ParamIDs::chopMode))
                p->setValueNotifyingHost (p->convertTo0to1 (static_cast<float> (i)));
            processor.reSliceCurrentSample();
            refreshFromProcessor();
        };
        addAndMakeVisible (btn);
    }

    gridLabel.setFont (juce::FontOptions (11.0f));
    gridLabel.setColour (juce::Label::textColourId, Palette::textSecondary);
    addAndMakeVisible (gridLabel);

    gridDivBox.addItemList ({ "1/4", "1/8", "1/16", "1/32", "1/8T", "1/16T" }, 1);
    gridDivBox.onChange = [this] {
        const auto curMode = static_cast<ChopMode> (static_cast<int> (processor.getAPVTS().getRawParameterValue (ParamIDs::chopMode)->load()));
        if (curMode == ChopMode::Grid || curMode == ChopMode::Smart)
            processor.reSliceCurrentSample();
    };
    addAndMakeVisible (gridDivBox);
    gridAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, ParamIDs::gridDivision, gridDivBox);

    sensKnob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    sensKnob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    sensKnob.setTooltip ("Transient Detection Sensitivity");
    sensKnob.onDragEnd = [this] { processor.reSliceCurrentSample(); };
    addAndMakeVisible (sensKnob);
    sensAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, ParamIDs::transientSens, sensKnob);

    sensLabel.setFont (juce::FontOptions (10.5f));
    sensLabel.setColour (juce::Label::textColourId, Palette::textSecondary);
    sensLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (sensLabel);

    for (int i = 0; i < kNumFlipStyles; ++i)
    {
        auto& btn = styleBtns[static_cast<size_t> (i)];
        btn.setButtonText (getStyleName (static_cast<FlipStyle> (i)));
        btn.onClick = [this, i] {
            if (auto* p = processor.getAPVTS().getParameter (ParamIDs::style))
                p->setValueNotifyingHost (p->convertTo0to1 (static_cast<float> (i)));
            // Also adopt the style's musical default swing for instant authentic feel!
            const auto prof = StyleEngine::getProfile (static_cast<FlipStyle> (i));
            if (auto* sp = processor.getAPVTS().getParameter (ParamIDs::swing))
                sp->setValueNotifyingHost (sp->convertTo0to1 (prof.defaultSwing));
            processor.triggerFlip (false);
            refreshFromProcessor();
        };
        addAndMakeVisible (btn);
    }

    refreshFromProcessor();
}

void LeftSidebarComponent::browseForSample()
{
    fileChooser = std::make_unique<juce::FileChooser> (
        "Select Audio Sample (WAV, AIFF, FLAC, MP3)",
        juce::File::getSpecialLocation (juce::File::userMusicDirectory),
        SampleLoader::getWildcardFilter());

    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc) {
        const auto f = fc.getResult();
        if (f.existsAsFile())
            processor.loadSampleFileAsync (f);
    });
}

void LeftSidebarComponent::refreshFromProcessor()
{
    const auto s = processor.getSampleSnapshot();
    if (s != nullptr && ! s->isEmpty())
    {
        sampleNameLabel.setText (s->displayName, juce::dontSendNotification);
        const double srK = s->sampleRate / 1000.0;
        const double dur = s->getDurationSeconds();
        const int mins = static_cast<int> (dur) / 60;
        const double secs = dur - static_cast<double> (mins * 60);
        sampleMetaLabel.setText (
            juce::String (srK, 1) + " kHz  |  " + juce::String (s->bitDepth) + " Bit  |  "
            + juce::String (mins) + ":" + juce::String (secs, 1).paddedLeft ('0', 4),
            juce::dontSendNotification);

        cachedDetectedBpm = s->analysis.detectedBpm;
        cachedKeyText = getKeyDisplayName (processor.getDetectedKeyRoot(), processor.getDetectedKeyMode());
        cachedModeText = (processor.getDetectedKeyMode() == MusicalMode::Minor) ? "Minor" : "Major";
        cachedKeyConfidence = processor.getDetectedKeyConfidence();
    }
    else
    {
        sampleNameLabel.setText ("Drop Sample Here", juce::dontSendNotification);
        sampleMetaLabel.setText ("WAV / AIFF / FLAC / MP3", juce::dontSendNotification);
        cachedKeyConfidence = 0.0f;
    }

    const int activeChop = static_cast<int> (processor.getAPVTS().getRawParameterValue (ParamIDs::chopMode)->load());
    for (int i = 0; i < 5; ++i)
        chopModeBtns[static_cast<size_t> (i)].setToggleState (i == activeChop, juce::dontSendNotification);

    const int activeStyle = static_cast<int> (processor.getAPVTS().getRawParameterValue (ParamIDs::style)->load());
    for (int i = 0; i < kNumFlipStyles; ++i)
        styleBtns[static_cast<size_t> (i)].setToggleState (i == activeStyle, juce::dontSendNotification);

    repaint();
}

void LeftSidebarComponent::paint (juce::Graphics& g)
{
    auto drawSectionHeader = [&] (const juce::Rectangle<int>& card, const juce::String& title)
    {
        FlipLookAndFeel::drawHardwareCard (g, card.toFloat(), 8.0f, false);
        g.setColour (Palette::amberCore);
        g.fillRoundedRectangle (static_cast<float> (card.getX()) + 9.0f,
                                static_cast<float> (card.getY()) + 10.0f, 3.0f, 11.0f, 1.5f);
        g.setColour (Palette::textSecondary);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (title, card.getX() + 17, card.getY() + 7, card.getWidth() - 24, 16, juce::Justification::centredLeft);
    };

    drawSectionHeader (sampleCardBounds, "SAMPLE");
    drawSectionHeader (analysisCardBounds, "ANALYSIS");
    drawSectionHeader (chopCardBounds, "CHOP MODE");
    drawSectionHeader (styleCardBounds, "FLIP STYLE");

    // Draw ANALYSIS metrics + Cyan Confidence Ring (matching Designer_(2).png!)
    if (! analysisCardBounds.isEmpty())
    {
        auto inner = analysisCardBounds.reduced (12, 8).withTrimmedTop (20);
        g.setFont (juce::FontOptions (11.5f));
        g.setColour (Palette::textMuted);
        g.drawText ("BPM", inner.getX(), inner.getY() + 2, 34, 16, juce::Justification::centredLeft);
        g.drawText ("Key", inner.getX(), inner.getY() + 24, 34, 16, juce::Justification::centredLeft);

        g.setColour (Palette::textPrimary);
        g.setFont (juce::FontOptions (12.5f, juce::Font::bold));
        g.drawText (juce::String (cachedDetectedBpm, 1), inner.getX() + 36, inner.getY() + 2, 54, 16, juce::Justification::centredLeft);
        g.drawText (cachedKeyText, inner.getX() + 36, inner.getY() + 24, 54, 16, juce::Justification::centredLeft);

        g.setFont (juce::FontOptions (11.0f));
        g.setColour (Palette::textMuted);
        g.drawText ("Mode", inner.getX() + 92, inner.getY() + 2, 42, 16, juce::Justification::centredLeft);
        g.setColour (Palette::textSecondary);
        g.drawText (cachedModeText, inner.getX() + 92, inner.getY() + 20, 48, 16, juce::Justification::centredLeft);

        // Confidence circular gauge on right
        const float ringD = 30.0f;
        const float cx = static_cast<float> (inner.getRight()) - ringD * 0.5f - 4.0f;
        const float cy = static_cast<float> (inner.getY()) + 16.0f;
        g.setColour (Palette::bgInset);
        g.drawEllipse (cx - ringD * 0.5f, cy - ringD * 0.5f, ringD, ringD, 2.5f);

        juce::Path arc;
        const float startA = -juce::MathConstants<float>::halfPi;
        const float endA = startA + juce::MathConstants<float>::twoPi * std::clamp (cachedKeyConfidence, 0.05f, 1.0f);
        arc.addCentredArc (cx, cy, ringD * 0.5f, ringD * 0.5f, 0.0f, startA, endA, true);
        g.setColour (Palette::cyanAccent);
        g.strokePath (arc, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
        g.setColour (Palette::textPrimary);
        const int pct = static_cast<int> (std::round (cachedKeyConfidence * 100.0f));
        g.drawText (juce::String (pct) + "%", static_cast<int> (cx - 16), static_cast<int> (cy - 7), 32, 14, juce::Justification::centred);

        g.setFont (juce::FontOptions (9.5f));
        g.setColour (Palette::textMuted);
        g.drawText ("Confidence", inner.getRight() - 62, inner.getBottom() - 14, 62, 14, juce::Justification::centredRight);
    }
}

void LeftSidebarComponent::resized()
{
    auto area = getLocalBounds().reduced (4, 2);
    const int totalH = area.getHeight();
    const int gap = 5;
    const int sampleH = std::clamp (static_cast<int> (totalH * 0.115f), 62, 76);
    const int analysisH = std::clamp (static_cast<int> (totalH * 0.125f), 68, 84);
    const int chopH = std::clamp (static_cast<int> (totalH * 0.235f), 124, 156);

    sampleCardBounds = area.removeFromTop (sampleH);
    {
        auto inner = sampleCardBounds.reduced (10, 4).withTrimmedTop (18);
        auto topRow = inner.removeFromTop (22);
        loadSampleBtn.setBounds (topRow.removeFromRight (46).reduced (1));
        sampleNameLabel.setBounds (topRow);
        sampleMetaLabel.setBounds (inner);
    }

    area.removeFromTop (gap);
    analysisCardBounds = area.removeFromTop (analysisH);

    area.removeFromTop (gap);
    chopCardBounds = area.removeFromTop (chopH);
    {
        auto inner = chopCardBounds.reduced (8, 4).withTrimmedTop (18);
        const int r1H = std::max (26, static_cast<int> (inner.getHeight() * 0.30f));
        const int r2H = std::max (24, static_cast<int> (inner.getHeight() * 0.28f));

        auto row1 = inner.removeFromTop (r1H);
        const int w3 = row1.getWidth() / 3;
        chopModeBtns[0].setBounds (row1.removeFromLeft (w3).reduced (1));
        chopModeBtns[1].setBounds (row1.removeFromLeft (w3).reduced (1));
        chopModeBtns[2].setBounds (row1.reduced (1));

        auto row2 = inner.removeFromTop (r2H);
        const int w2 = row2.getWidth() / 2;
        chopModeBtns[3].setBounds (row2.removeFromLeft (w2).reduced (1));
        chopModeBtns[4].setBounds (row2.reduced (1));

        inner.removeFromTop (2);
        auto row3 = inner;
        auto sensArea = row3.removeFromRight (46);
        sensLabel.setBounds (sensArea.removeFromBottom (12));
        sensKnob.setBounds (sensArea);

        gridLabel.setBounds (row3.removeFromLeft (34));
        const int comboPad = std::max (2, (row3.getHeight() - 22) / 2);
        gridDivBox.setBounds (row3.reduced (2, comboPad));
    }

    area.removeFromTop (gap);
    styleCardBounds = area;
    {
        auto inner = styleCardBounds.reduced (8, 4).withTrimmedTop (18);
        const float rowH = static_cast<float> (inner.getHeight()) / static_cast<float> (kNumFlipStyles);
        for (int i = 0; i < kNumFlipStyles; ++i)
        {
            const int y0 = inner.getY() + static_cast<int> (std::round (static_cast<float> (i) * rowH));
            const int y1 = inner.getY() + static_cast<int> (std::round (static_cast<float> (i + 1) * rowH));
            styleBtns[static_cast<size_t> (i)].setBounds (inner.getX() + 1, y0 + 1, inner.getWidth() - 2, std::max (16, y1 - y0 - 2));
        }
    }
}

} // namespace flipdna
