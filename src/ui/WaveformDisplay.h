#pragma once

#include "../plugin/MainProcessor.h"
#include "FlipLookAndFeel.h"
#include <vector>

namespace flipdna
{

// High-resolution waveform display with colored cyan diamond chop markers,
// interactive zoom, horizontal scrolling, drag-to-edit slice boundaries,
// double-click add marker, right-click menu, live playhead, and file drag-and-drop.
class WaveformDisplay : public juce::Component,
                        public juce::FileDragAndDropTarget
{
public:
    explicit WaveformDisplay (MainProcessor& processor);
    ~WaveformDisplay() override = default;

    void refreshFromProcessor();
    void updatePlayhead();

    void paint (juce::Graphics& g) override;
    void resized() override;

    // Mouse interaction for slice selection, auditioning, dragging markers, adding/deleting markers
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void mouseDoubleClick (const juce::MouseEvent& e) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

    // Drag-and-drop audio sample loading
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray& files, int x, int y) override;
    void fileDragExit (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

private:
    void rebuildPeakCache (const SampleData& sample);
    float sampleToX (int samplePos, juce::Rectangle<float> waveRect) const;
    int xToSample (float x, juce::Rectangle<float> waveRect) const;
    juce::Rectangle<float> getWaveArea() const;

    MainProcessor& processor;
    SampleSnapshotPtr cachedSample;
    SliceBankSnapshotPtr cachedSlices;
    uint64_t cachedSampleRev = 0;

    // Multi-column min/max peak cache for silky high-DPI rendering
    static constexpr int kPeakBins = 2048;
    std::vector<float> minPeaks;
    std::vector<float> maxPeaks;

    float zoomFactor = 1.0f;       // 1.0 = full sample .. 16.0 = deep zoom
    float scrollNormalized = 0.0f; // [0..1]
    int draggingMarkerSliceIdx = -1;
    int playheadSample = 0;
    uint64_t activeSliceMask = 0;
    bool isFileDragHover = false;

    // Toolbar controls
    juce::TextButton zoomInBtn { "+" };
    juce::TextButton zoomOutBtn { "-" };
    juce::TextButton zoomFitBtn { "Fit" };
    juce::Slider scrollSlider;
    juce::ComboBox snapBox;
    juce::Label snapLabel { {}, "Snap:" };
};

} // namespace flipdna
