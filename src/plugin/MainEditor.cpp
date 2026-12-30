#include "MainEditor.h"

namespace flipdna
{

namespace
{
// Full WAV / Individual Slice Export Dialog Panel
class ExportDialogComponent : public juce::Component
{
public:
    explicit ExportDialogComponent (MainProcessor& proc)
        : processor (proc)
    {
        bitDepthBox.addItem ("WAV 16-bit PCM", 16);
        bitDepthBox.addItem ("WAV 24-bit PCM", 24);
        bitDepthBox.addItem ("WAV 32-bit Float", 32);
        bitDepthBox.setSelectedId (24, juce::dontSendNotification);
        addAndMakeVisible (bitDepthBox);

        sampleRateBox.addItem ("44.1 kHz", 44100);
        sampleRateBox.addItem ("48.0 kHz", 48000);
        sampleRateBox.addItem ("88.2 kHz", 88200);
        sampleRateBox.addItem ("96.0 kHz", 96000);
        sampleRateBox.setSelectedId (44100, juce::dontSendNotification);
        addAndMakeVisible (sampleRateBox);

        tailToggle.setToggleState (true, juce::dontSendNotification);
        addAndMakeVisible (tailToggle);

        normalizeToggle.setToggleState (false, juce::dontSendNotification);
        addAndMakeVisible (normalizeToggle);

        hqToggle.setToggleState (true, juce::dontSendNotification);
        addAndMakeVisible (hqToggle);

        exportArrangementBtn.onClick = [this] {
            chooser = std::make_unique<juce::FileChooser> ("Export Flip Arrangement WAV",
                juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("FlipDNA_Arrangement.wav"), "*.wav");
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& fc) {
                const auto f = fc.getResult();
                if (f != juce::File())
                {
                    const bool ok = processor.exportAudioToFile (f, buildOptions());
                    statusLbl.setText (ok ? "Saved: " + f.getFileName() : "Export failed!", juce::dontSendNotification);
                }
            });
        };
        addAndMakeVisible (exportArrangementBtn);

        exportSlicesBtn.onClick = [this] {
            chooser = std::make_unique<juce::FileChooser> ("Select Folder for Individual Slices",
                juce::File::getSpecialLocation (juce::File::userMusicDirectory));
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                                  [this] (const juce::FileChooser& fc) {
                const auto dir = fc.getResult();
                if (dir.isDirectory())
                {
                    const int count = processor.exportSlicesToDirectory (dir, buildOptions());
                    statusLbl.setText ("Exported " + juce::String (count) + " slices.", juce::dontSendNotification);
                }
            });
        };
        addAndMakeVisible (exportSlicesBtn);

        exportMidiBtn.onClick = [this] {
            chooser = std::make_unique<juce::FileChooser> ("Export Flip MIDI Arrangement",
                juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("FlipDNA_Pattern.mid"), "*.mid");
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& fc) {
                const auto f = fc.getResult();
                if (f != juce::File())
                {
                    const bool ok = processor.exportMidiToFile (f);
                    statusLbl.setText (ok ? "Saved MIDI: " + f.getFileName() : "MIDI export failed!", juce::dontSendNotification);
                }
            });
        };
        addAndMakeVisible (exportMidiBtn);

        exportSampleMidiBtn.onClick = [this] {
            chooser = std::make_unique<juce::FileChooser> ("Export Extracted Sample MIDI",
                juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("FlipDNA_Sample_MIDI.mid"), "*.mid");
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& fc) {
                const auto f = fc.getResult();
                if (f != juce::File())
                {
                    const bool ok = processor.exportSampleMidiToFile (f);
                    statusLbl.setText (ok ? "Saved Sample MIDI: " + f.getFileName() : "Sample MIDI export failed!", juce::dontSendNotification);
                }
            });
        };
        addAndMakeVisible (exportSampleMidiBtn);

        exportChordsMidiBtn.onClick = [this] {
            chooser = std::make_unique<juce::FileChooser> ("Export Suggested Chord Progression MIDI",
                juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("FlipDNA_Chords.mid"), "*.mid");
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& fc) {
                const auto f = fc.getResult();
                if (f != juce::File())
                {
                    const bool ok = processor.exportChordProgressionToFile (0, f);
                    statusLbl.setText (ok ? "Saved Chords MIDI: " + f.getFileName() : "Chords export failed!", juce::dontSendNotification);
                }
            });
        };
        addAndMakeVisible (exportChordsMidiBtn);

        statusLbl.setFont (juce::FontOptions (11.5f));
        statusLbl.setColour (juce::Label::textColourId, Palette::cyanAccent);
        addAndMakeVisible (statusLbl);

        setSize (340, 356);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (Palette::bgCard);
        g.setColour (Palette::amberCore);
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText ("AUDIO & MIDI EXPORT", 12, 8, getWidth() - 24, 20, juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (14, 10).withTrimmedTop (26);
        bitDepthBox.setBounds (b.removeFromTop (26));
        b.removeFromTop (6);
        sampleRateBox.setBounds (b.removeFromTop (26));
        b.removeFromTop (6);
        tailToggle.setBounds (b.removeFromTop (24));
        normalizeToggle.setBounds (b.removeFromTop (24));
        hqToggle.setBounds (b.removeFromTop (24));
        b.removeFromTop (8);
        exportArrangementBtn.setBounds (b.removeFromTop (28));
        b.removeFromTop (5);
        exportSlicesBtn.setBounds (b.removeFromTop (28));
        b.removeFromTop (5);
        exportMidiBtn.setBounds (b.removeFromTop (28));
        b.removeFromTop (5);
        exportSampleMidiBtn.setBounds (b.removeFromTop (28));
        b.removeFromTop (5);
        exportChordsMidiBtn.setBounds (b.removeFromTop (28));
        b.removeFromTop (4);
        statusLbl.setBounds (b);
    }

private:
    AudioExportOptions buildOptions() const
    {
        auto opts = processor.buildDefaultExportOptions();
        opts.bitDepth = static_cast<ExportBitDepth> (bitDepthBox.getSelectedId());
        opts.sampleRate = static_cast<double> (sampleRateBox.getSelectedId());
        opts.includeTail = tailToggle.getToggleState();
        opts.normalize = normalizeToggle.getToggleState();
        opts.highQualityStretch = hqToggle.getToggleState();
        return opts;
    }

    MainProcessor& processor;
    juce::ComboBox bitDepthBox, sampleRateBox;
    juce::ToggleButton tailToggle { "Include Reverb/Delay Tail (1.5s)" };
    juce::ToggleButton normalizeToggle { "Normalize Peak (-0.5 dBFS)" };
    juce::ToggleButton hqToggle { "High-Quality Phase Vocoder" };
    juce::TextButton exportArrangementBtn { "Export Complete Flip (WAV)" };
    juce::TextButton exportSlicesBtn { "Export Individual Slices (WAVs)" };
    juce::TextButton exportMidiBtn { "Export Flip Pattern MIDI (.mid)" };
    juce::TextButton exportSampleMidiBtn { "Export Sample Audio-to-MIDI (.mid)" };
    juce::TextButton exportChordsMidiBtn { "Export Suggested Chords MIDI (.mid)" };
    juce::Label statusLbl;
    std::unique_ptr<juce::FileChooser> chooser;
};
} // namespace

MainEditor::MainEditor (MainProcessor& proc)
    : AudioProcessorEditor (&proc),
      processor (proc),
      topBar (proc),
      leftSidebar (proc),
      waveformDisplay (proc),
      flipControlPanel (proc),
      patternSequencer (proc),
      sliceEditPanel (proc),
      pianoKeyboardBar (proc)
{
    setLookAndFeel (&lookAndFeel);

    topBar.onOpenExportDialog = [this] { openAudioExportDialog(); };
    topBar.onOpenChordsPanel = [this] { openChordsPanel(); };
    patternSequencer.onRequestAudioExportDialog = [this] { openAudioExportDialog(); };
    patternSequencer.onRequestMidiExportDialog = [this] { openMidiExportDialog(); };
    pianoKeyboardBar.onClickExport = [this] { openAudioExportDialog(); };

    addAndMakeVisible (topBar);
    addAndMakeVisible (leftSidebar);
    addAndMakeVisible (waveformDisplay);
    addAndMakeVisible (flipControlPanel);
    addAndMakeVisible (patternSequencer);
    addAndMakeVisible (sliceEditPanel);
    addAndMakeVisible (pianoKeyboardBar);

    setResizable (true, true);
    setResizeLimits (1040, 680, 2200, 1400);
    setSize (1280, 800);

    startTimerHz (30);
}

MainEditor::~MainEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void MainEditor::openAudioExportDialog()
{
    auto dlg = std::make_unique<ExportDialogComponent> (processor);
    juce::CallOutBox::launchAsynchronously (std::move (dlg), getScreenBounds().withSizeKeepingCentre (10, 10), nullptr);
}

void MainEditor::openChordsPanel()
{
    auto panel = std::make_unique<ChordsMidiPanel> (processor);
    juce::CallOutBox::launchAsynchronously (std::move (panel), getScreenBounds().withSizeKeepingCentre (10, 10), nullptr);
}

void MainEditor::openMidiExportDialog()
{
    exportChooser = std::make_unique<juce::FileChooser> (
        "Save Flip MIDI Pattern",
        juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("FlipDNA_Pattern.mid"),
        "*.mid");
    exportChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
                                [this] (const juce::FileChooser& fc) {
        const auto f = fc.getResult();
        if (f != juce::File())
            processor.exportMidiToFile (f);
    });
}

void MainEditor::timerCallback()
{
    const uint64_t ver = processor.getUiStateVersion();
    if (ver != lastSeenUiVersion)
    {
        lastSeenUiVersion = ver;
        topBar.refreshFromProcessor();
        leftSidebar.refreshFromProcessor();
        waveformDisplay.refreshFromProcessor();
        flipControlPanel.refreshFromProcessor();
        patternSequencer.refreshFromProcessor();
        sliceEditPanel.refreshFromProcessor();
        pianoKeyboardBar.refreshFromProcessor();
    }

    waveformDisplay.updatePlayhead();
    patternSequencer.updatePlayhead();
    pianoKeyboardBar.updateActiveSlices();
    flipControlPanel.tickAnimation();
}

void MainEditor::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    juce::ColourGradient bg (juce::Colour (0xFF0E1219), 0.0f, 0.0f,
                             juce::Colour (0xFF080A0E), 0.0f, b.getBottom(), false);
    g.setGradientFill (bg);
    g.fillRect (b);
}

void MainEditor::resized()
{
    auto area = getLocalBounds();

    // Top bar (54 px)
    topBar.setBounds (area.removeFromTop (54));

    // Bottom virtual piano keyboard bar (96 px)
    pianoKeyboardBar.setBounds (area.removeFromBottom (98).reduced (6, 4));

    // Main middle workspace: Left Sidebar | Center Stage | Right Sidebar
    auto body = area.reduced (4, 4);
    const int leftW = std::clamp (body.getWidth() / 6, 200, 232);
    const int rightW = std::clamp (body.getWidth() / 6, 206, 240);

    leftSidebar.setBounds (body.removeFromLeft (leftW));
    sliceEditPanel.setBounds (body.removeFromRight (rightW));

    auto center = body.reduced (4, 0);
    const int waveH = std::max (145, static_cast<int> (center.getHeight() * 0.32f));
    const int seqH = std::max (135, static_cast<int> (center.getHeight() * 0.25f));

    waveformDisplay.setBounds (center.removeFromTop (waveH));
    center.removeFromTop (6);
    patternSequencer.setBounds (center.removeFromBottom (seqH));
    center.removeFromBottom (6);
    flipControlPanel.setBounds (center);
}

bool MainEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (SampleLoader::isSupportedAudioFile (juce::File (f)))
            return true;
    return false;
}

void MainEditor::filesDropped (const juce::StringArray& files, int, int)
{
    for (const auto& f : files)
    {
        juce::File file (f);
        if (SampleLoader::isSupportedAudioFile (file))
        {
            processor.loadSampleFileAsync (file);
            break;
        }
    }
}

} // namespace flipdna
