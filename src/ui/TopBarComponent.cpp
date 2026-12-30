#include "TopBarComponent.h"

namespace flipdna
{

TopBarComponent::TopBarComponent (MainProcessor& proc)
    : processor (proc)
{
    auto& apvts = processor.getAPVTS();

    origFlipBtn.setClickingTogglesState (true);
    origFlipBtn.setTooltip ("Compare Original Sample vs Flipped Arrangement");
    addAndMakeVisible (origFlipBtn);
    origAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, ParamIDs::originalAudition, origFlipBtn);

    halfTimeBtn.setClickingTogglesState (true);
    halfTimeBtn.setTooltip ("Half-Time Groove");
    addAndMakeVisible (halfTimeBtn);
    halfAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, ParamIDs::halfTime, halfTimeBtn);

    doubleTimeBtn.setClickingTogglesState (true);
    doubleTimeBtn.setTooltip ("Double-Time Groove");
    addAndMakeVisible (doubleTimeBtn);
    doubleAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, ParamIDs::doubleTime, doubleTimeBtn);

    bpmCaption.setFont (juce::FontOptions (11.5f));
    bpmCaption.setColour (juce::Label::textColourId, Palette::textSecondary);
    addAndMakeVisible (bpmCaption);

    bpmEditor.setJustification (juce::Justification::centred);
    bpmEditor.setInputRestrictions (6, "0123456789.");
    bpmEditor.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    bpmEditor.onReturnKey = [this] {
        const double val = bpmEditor.getText().getDoubleValue();
        if (val >= 40.0 && val <= 240.0)
            processor.setBpmOverride (val);
        unfocusAllComponents();
    };
    bpmEditor.onFocusLost = [this] {
        const double val = bpmEditor.getText().getDoubleValue();
        if (val >= 40.0 && val <= 240.0 && std::abs (val - processor.getEffectiveBpm()) > 0.05)
            processor.setBpmOverride (val);
    };
    addAndMakeVisible (bpmEditor);

    keyCaption.setFont (juce::FontOptions (11.5f));
    keyCaption.setColour (juce::Label::textColourId, Palette::textSecondary);
    addAndMakeVisible (keyCaption);

    for (int i = 0; i < 12; ++i)
        targetKeyBox.addItem (getNoteName (i), i + 1);
    targetKeyBox.onChange = [this] {
        processor.triggerStretchPreRenderAsync();
        processor.refreshChordSuggestions();
        refreshFromProcessor();
    };
    addAndMakeVisible (targetKeyBox);
    keyAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, ParamIDs::targetKey, targetKeyBox);

    modeCaption.setFont (juce::FontOptions (11.5f));
    modeCaption.setColour (juce::Label::textColourId, Palette::textSecondary);
    addAndMakeVisible (modeCaption);

    targetModeBox.addItem ("Major", 1);
    targetModeBox.addItem ("Minor", 2);
    targetModeBox.onChange = [this] {
        processor.refreshChordSuggestions();
        refreshFromProcessor();
    };
    addAndMakeVisible (targetModeBox);
    modeAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, ParamIDs::targetMode, targetModeBox);

    pitchDeltaBadge.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    pitchDeltaBadge.setColour (juce::Label::textColourId, Palette::cyanAccent);
    pitchDeltaBadge.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (pitchDeltaBadge);

    chordsBtn.setTooltip ("Extract Sample MIDI & Audition/Export Key-Matched Chord Progressions");
    chordsBtn.setColour (juce::TextButton::textColourOffId, Palette::cyanAccent);
    chordsBtn.onClick = [this] { if (onOpenChordsPanel) onOpenChordsPanel(); };
    addAndMakeVisible (chordsBtn);

    slotABtn.setClickingTogglesState (false);
    slotABtn.onClick = [this] { processor.switchABSlot (0); refreshFromProcessor(); };
    addAndMakeVisible (slotABtn);

    slotBBtn.setClickingTogglesState (false);
    slotBBtn.onClick = [this] { processor.switchABSlot (1); refreshFromProcessor(); };
    addAndMakeVisible (slotBBtn);

    undoBtn.onClick = [this] { processor.undoFlip(); refreshFromProcessor(); };
    redoBtn.onClick = [this] { processor.redoFlip(); refreshFromProcessor(); };
    favBtn.onClick = [this] { processor.toggleFavoriteFlip(); refreshFromProcessor(); };
    menuBtn.onClick = [this] { showSettingsMenu(); };

    addAndMakeVisible (undoBtn);
    addAndMakeVisible (redoBtn);
    addAndMakeVisible (favBtn);
    addAndMakeVisible (menuBtn);

    refreshFromProcessor();
}

void TopBarComponent::refreshFromProcessor()
{
    if (! bpmEditor.hasKeyboardFocus (true))
        bpmEditor.setText (juce::String (processor.getEffectiveBpm(), 2), juce::dontSendNotification);

    const int detRoot = processor.getDetectedKeyRoot();
    const int tgtRoot = static_cast<int> (processor.getAPVTS().getRawParameterValue (ParamIDs::targetKey)->load());
    const int shift = PitchShiftProcessor::computeKeyShiftSemitones (detRoot, tgtRoot);
    pitchDeltaBadge.setText ((shift >= 0 ? "+" : "") + juce::String (shift) + " st", juce::dontSendNotification);

    const int activeSlot = processor.getActiveABSlot();
    slotABtn.setToggleState (activeSlot == 0, juce::dontSendNotification);
    slotBBtn.setToggleState (activeSlot == 1, juce::dontSendNotification);
    undoBtn.setEnabled (processor.canUndoFlip());
    redoBtn.setEnabled (processor.canRedoFlip());
    favBtn.setToggleState (processor.isCurrentFlipFavorite(), juce::dontSendNotification);
    repaint();
}

void TopBarComponent::showSettingsMenu()
{
    juce::PopupMenu menu;
    juce::PopupMenu presetsMenu;
    const auto& presets = processor.getPresetManager().getFactoryPresets();
    for (int i = 0; i < static_cast<int> (presets.size()); ++i)
        presetsMenu.addItem (100 + i, presets[static_cast<size_t> (i)].name);
    menu.addSubMenu ("Factory Presets", presetsMenu);

    menu.addSeparator();

    const bool formants = processor.getAPVTS().getRawParameterValue (ParamIDs::formantPreserve)->load() > 0.5f;
    const bool chromatic = static_cast<int> (processor.getAPVTS().getRawParameterValue (ParamIDs::pitchScaleMode)->load()) == 1;
    const bool hqStretch = static_cast<int> (processor.getAPVTS().getRawParameterValue (ParamIDs::stretchQuality)->load()) == 1;
    const int syncIdx = static_cast<int> (processor.getAPVTS().getRawParameterValue (ParamIDs::tempoSyncMode)->load());

    menu.addItem (200, "Preserve Formants", true, formants);
    menu.addItem (201, "Chromatic Pitch Mode (Unconstrained)", true, chromatic);
    menu.addItem (202, "High-Quality Phase Vocoder Mode", true, hqStretch);

    juce::PopupMenu syncMenu;
    syncMenu.addItem (210, "Host BPM Sync", true, syncIdx == 0);
    syncMenu.addItem (211, "Original Sample Tempo", true, syncIdx == 1);
    syncMenu.addItem (212, "Half-Time Stretch (2x)", true, syncIdx == 2);
    syncMenu.addItem (213, "Double-Time Stretch (0.5x)", true, syncIdx == 3);
    menu.addSubMenu ("Time-Stretch Tempo Mode", syncMenu);

    menu.addSeparator();
    menu.addItem (300, "Reset Manual BPM Override", processor.hasBpmOverride());
    menu.addItem (301, "Load Built-In Demo Soul Sample");
    menu.addItem (302, "Audio & Slice Export Settings...");
    menu.addSeparator();
    menu.addItem (400, "MIDI Learn: Variation Knob");
    menu.addItem (401, "MIDI Learn: Master Filter Cutoff");
    menu.addItem (402, "MIDI Learn: Intensity Knob");
    if (processor.getMidiLearnTarget().isNotEmpty())
        menu.addItem (403, "Cancel MIDI Learn (" + processor.getMidiLearnTarget() + ")");

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&menuBtn), [this] (int id) {
        auto setBool = [this] (const char* pid, bool v) {
            if (auto* p = processor.getAPVTS().getParameter (pid))
                p->setValueNotifyingHost (v ? 1.0f : 0.0f);
        };
        auto setChoice = [this] (const char* pid, int idx) {
            if (auto* p = processor.getAPVTS().getParameter (pid))
                p->setValueNotifyingHost (p->convertTo0to1 (static_cast<float> (idx)));
        };

        if (id >= 100 && id < 150)
            processor.setCurrentProgram (id - 100);
        else if (id == 200)
        {
            const bool cur = processor.getAPVTS().getRawParameterValue (ParamIDs::formantPreserve)->load() > 0.5f;
            setBool (ParamIDs::formantPreserve, ! cur);
            processor.triggerStretchPreRenderAsync();
        }
        else if (id == 201)
        {
            const int cur = static_cast<int> (processor.getAPVTS().getRawParameterValue (ParamIDs::pitchScaleMode)->load());
            setChoice (ParamIDs::pitchScaleMode, cur == 0 ? 1 : 0);
        }
        else if (id == 202)
        {
            const int cur = static_cast<int> (processor.getAPVTS().getRawParameterValue (ParamIDs::stretchQuality)->load());
            setChoice (ParamIDs::stretchQuality, cur == 0 ? 1 : 0);
            processor.triggerStretchPreRenderAsync();
        }
        else if (id >= 210 && id <= 213)
        {
            setChoice (ParamIDs::tempoSyncMode, id - 210);
            processor.triggerStretchPreRenderAsync();
        }
        else if (id == 300)
            processor.clearBpmOverride();
        else if (id == 301)
            processor.loadBuiltInDemoSample();
        else if (id == 302 && onOpenExportDialog)
            onOpenExportDialog();
        else if (id == 400) processor.startMidiLearn (ParamIDs::variation);
        else if (id == 401) processor.startMidiLearn (ParamIDs::fxFilterCutoff);
        else if (id == 402) processor.startMidiLearn (ParamIDs::intensity);
        else if (id == 403) processor.cancelMidiLearn();

        refreshFromProcessor();
    });
}

void TopBarComponent::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    juce::ColourGradient bg (juce::Colour (0xFF151B26), 0.0f, 0.0f,
                             juce::Colour (0xFF0C1017), 0.0f, b.getBottom(), false);
    g.setGradientFill (bg);
    g.fillRect (b);

    g.setColour (Palette::borderSubtle);
    g.drawHorizontalLine (getHeight() - 1, 0.0f, b.getWidth());

    // Brand Logo: PRATEEK FLIP DNA (warm metallic/amber styling matching Designer_(2).png)
    g.setColour (Palette::textSecondary);
    g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
    g.drawText ("PRATEEK", 14, 3, 120, 13, juce::Justification::centredLeft);

    g.setFont (juce::FontOptions (23.0f, juce::Font::bold | juce::Font::italic));
    g.setColour (Palette::textPrimary);
    g.drawText ("FLIP", 14, 14, 68, 25, juce::Justification::centredLeft);
    g.setColour (Palette::amberCore);
    g.drawText ("DNA", 75, 14, 72, 25, juce::Justification::centredLeft);

    g.setColour (Palette::textMuted);
    g.setFont (juce::FontOptions (8.8f));
    g.drawText ("SAMPLE FLIPPING INSTRUMENT", 14, 38, 175, 12, juce::Justification::centredLeft);
}

void TopBarComponent::resized()
{
    auto area = getLocalBounds().reduced (10, 9);
    area.removeFromLeft (180); // Reserve logo area

    origFlipBtn.setBounds (area.removeFromLeft (56).reduced (1));
    halfTimeBtn.setBounds (area.removeFromLeft (48).reduced (1));
    doubleTimeBtn.setBounds (area.removeFromLeft (38).reduced (1));
    area.removeFromLeft (10);

    bpmCaption.setBounds (area.removeFromLeft (32));
    bpmEditor.setBounds (area.removeFromLeft (66).reduced (1));
    area.removeFromLeft (10);

    keyCaption.setBounds (area.removeFromLeft (28));
    targetKeyBox.setBounds (area.removeFromLeft (60).reduced (1));
    area.removeFromLeft (6);

    modeCaption.setBounds (area.removeFromLeft (36));
    targetModeBox.setBounds (area.removeFromLeft (70).reduced (1));
    pitchDeltaBadge.setBounds (area.removeFromLeft (42));
    area.removeFromLeft (6);
    chordsBtn.setBounds (area.removeFromLeft (100).reduced (1));

    // Right aligned utilities
    menuBtn.setBounds (area.removeFromRight (54).reduced (1));
    favBtn.setBounds (area.removeFromRight (44).reduced (1));
    redoBtn.setBounds (area.removeFromRight (48).reduced (1));
    undoBtn.setBounds (area.removeFromRight (48).reduced (1));
    area.removeFromRight (8);
    slotBBtn.setBounds (area.removeFromRight (30).reduced (1));
    slotABtn.setBounds (area.removeFromRight (30).reduced (1));
}

} // namespace flipdna
