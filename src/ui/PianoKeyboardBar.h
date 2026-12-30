#pragma once

#include "../plugin/MainProcessor.h"
#include "FlipLookAndFeel.h"

namespace flipdna
{

// Custom hardware-styled virtual MIDI piano keyboard mapped chromatically from C1 (MIDI 36)
// with glowing amber active-slice key illumination!
class VirtualPianoComponent : public juce::Component
{
public:
    explicit VirtualPianoComponent (MainProcessor& proc);

    void updateActiveSlices();
    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;

private:
    int hitTestNote (juce::Point<float> pos) const;
    static bool isBlackKey (int midiNote) noexcept;

    MainProcessor& processor;
    static constexpr int kStartNote = 36; // C1
    static constexpr int kNumNotes = 49;  // 4 octaves (C1 .. C5)
    uint64_t activeMask = 0;
    int mappedSliceCount = 8;
    int mouseHeldNote = -1;
};

class PianoKeyboardBar : public juce::Component
{
public:
    explicit PianoKeyboardBar (MainProcessor& proc);
    ~PianoKeyboardBar() override = default;

    void refreshFromProcessor();
    void updateActiveSlices();

    void paint (juce::Graphics& g) override;
    void resized() override;

    std::function<void()> onClickExport;

private:
    MainProcessor& processor;

    juce::Slider globalPitchKnob;
    juce::Label pitchLbl { {}, "Pitch" };
    juce::Label pitchVal { {}, "0 st" };
    juce::Slider modWheelSlider;
    juce::Label modLbl { {}, "Mod" };

    VirtualPianoComponent piano;

    juce::Label voicesLbl { {}, "Voices" };
    juce::ComboBox voicesBox;
    juce::TextButton polyBtn { "Poly" };
    juce::TextButton exportBtn { "Export..." };

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> pitchAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> polyAtt;
};

} // namespace flipdna
