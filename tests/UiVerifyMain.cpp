#include "../src/plugin/MainProcessor.h"
#include "../src/plugin/MainEditor.h"
#include "../src/ui/ChordsMidiPanel.h"
#include <iostream>

static bool saveComponentPng (juce::Component& comp, int w, int h, const juce::File& outFile)
{
    comp.setSize (w, h);
    comp.resized();

    auto img = comp.createComponentSnapshot (comp.getLocalBounds());
    outFile.getParentDirectory().createDirectory();
    if (outFile.existsAsFile())
        outFile.deleteFile();

    juce::PNGImageFormat png;
    std::unique_ptr<juce::FileOutputStream> stream (outFile.createOutputStream());
    if (stream == nullptr || ! png.writeImageToStream (img, *stream))
        return false;

    std::cout << "Saved UI snapshot (" << img.getWidth() << "x" << img.getHeight() << ") to "
              << outFile.getFullPathName() << "\n";
    return true;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    flipdna::MainProcessor processor;
    processor.prepareToPlay (44100.0, 512);
    processor.triggerFlip (false);

    // Simulate active playback so glowing amber piano keys & live playhead are visibly verified
    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 36, 0.95f), 0);
    midi.addEvent (juce::MidiMessage::noteOn (1, 40, 0.85f), 0);
    midi.addEvent (juce::MidiMessage::noteOn (1, 43, 0.85f), 0);
    processor.processBlock (buf, midi);

    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
    if (editor == nullptr)
        return 1;

    juce::File mainOut (argc > 1 ? argv[1] : "/tmp/flipdna_ui_preview.png");
    if (! saveComponentPng (*editor, 1280, 800, mainOut))
        return 1;

    if (argc > 2)
    {
        flipdna::FlipLookAndFeel lnf;
        flipdna::ChordsMidiPanel chordsPanel (processor);
        chordsPanel.setLookAndFeel (&lnf);
        const bool ok = saveComponentPng (chordsPanel, 680, 540, juce::File (argv[2]));
        chordsPanel.setLookAndFeel (nullptr);
        if (! ok)
            return 1;
    }

    return 0;
}
