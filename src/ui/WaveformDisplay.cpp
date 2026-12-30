#include "WaveformDisplay.h"
#include <algorithm>
#include <cmath>

namespace flipdna
{

WaveformDisplay::WaveformDisplay (MainProcessor& proc)
    : processor (proc)
{
    auto setupBtn = [this] (juce::TextButton& b, const juce::String& tip)
    {
        b.setTooltip (tip);
        addAndMakeVisible (b);
    };

    setupBtn (zoomInBtn, "Zoom In");
    setupBtn (zoomOutBtn, "Zoom Out");
    setupBtn (zoomFitBtn, "Fit Full Sample");

    zoomInBtn.onClick = [this] { zoomFactor = std::min (16.0f, zoomFactor * 1.5f); repaint(); };
    zoomOutBtn.onClick = [this] { zoomFactor = std::max (1.0f, zoomFactor / 1.5f); if (zoomFactor <= 1.01f) scrollNormalized = 0.0f; repaint(); };
    zoomFitBtn.onClick = [this] { zoomFactor = 1.0f; scrollNormalized = 0.0f; scrollSlider.setValue (0.0, juce::dontSendNotification); repaint(); };

    scrollSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    scrollSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    scrollSlider.setRange (0.0, 1.0, 0.001);
    scrollSlider.setValue (0.0);
    scrollSlider.onValueChange = [this] {
        scrollNormalized = static_cast<float> (scrollSlider.getValue());
        repaint();
    };
    addAndMakeVisible (scrollSlider);

    snapLabel.setFont (juce::FontOptions (11.5f));
    snapLabel.setColour (juce::Label::textColourId, Palette::textSecondary);
    addAndMakeVisible (snapLabel);

    snapBox.addItem ("Grid", 1);
    snapBox.addItem ("Transient", 2);
    snapBox.addItem ("Free", 3);
    snapBox.setSelectedId (1, juce::dontSendNotification);
    addAndMakeVisible (snapBox);

    refreshFromProcessor();
}

void WaveformDisplay::refreshFromProcessor()
{
    auto s = processor.getSampleSnapshot();
    auto sl = processor.getSlicesSnapshot();

    if (s != nullptr && s->revisionId != cachedSampleRev)
    {
        cachedSample = s;
        cachedSampleRev = s->revisionId;
        rebuildPeakCache (*s);
    }
    cachedSlices = sl;
    repaint();
}

void WaveformDisplay::updatePlayhead()
{
    const int newPos = processor.getActiveWaveformPlayheadSample();
    const uint64_t newMask = processor.getActiveSliceMask();
    if (newPos != playheadSample || newMask != activeSliceMask)
    {
        playheadSample = newPos;
        activeSliceMask = newMask;
        repaint();
    }
}

void WaveformDisplay::rebuildPeakCache (const SampleData& sample)
{
    minPeaks.assign (kPeakBins, 0.0f);
    maxPeaks.assign (kPeakBins, 0.0f);
    const int total = sample.getNumSamples();
    if (total <= 0 || sample.getNumChannels() <= 0)
        return;

    const auto* chL = sample.buffer.getReadPointer (0);
    const auto* chR = sample.buffer.getReadPointer (sample.getNumChannels() > 1 ? 1 : 0);

    for (int b = 0; b < kPeakBins; ++b)
    {
        const int i0 = static_cast<int> ((static_cast<int64_t> (b) * total) / kPeakBins);
        const int i1 = std::max (i0 + 1, static_cast<int> ((static_cast<int64_t> (b + 1) * total) / kPeakBins));
        float mn = 0.0f, mx = 0.0f;
        const int stride = std::max (1, (i1 - i0) / 64);
        for (int i = i0; i < std::min (total, i1); i += stride)
        {
            const float v = 0.5f * (chL[i] + chR[i]);
            mn = std::min (mn, v);
            mx = std::max (mx, v);
        }
        minPeaks[static_cast<size_t> (b)] = mn;
        maxPeaks[static_cast<size_t> (b)] = mx;
    }
}

juce::Rectangle<float> WaveformDisplay::getWaveArea() const
{
    return getLocalBounds().toFloat().reduced (8.0f, 6.0f).withTrimmedTop (18.0f).withTrimmedBottom (32.0f);
}

float WaveformDisplay::sampleToX (int samplePos, juce::Rectangle<float> waveRect) const
{
    if (cachedSample == nullptr || cachedSample->getNumSamples() <= 0)
        return waveRect.getX();
    const double total = static_cast<double> (cachedSample->getNumSamples());
    const double viewFrac = 1.0 / static_cast<double> (std::max (1.0f, zoomFactor));
    const double startFrac = static_cast<double> (scrollNormalized) * (1.0 - viewFrac);
    const double sampleFrac = static_cast<double> (samplePos) / total;
    const double normX = (sampleFrac - startFrac) / viewFrac;
    return waveRect.getX() + static_cast<float> (normX) * waveRect.getWidth();
}

int WaveformDisplay::xToSample (float x, juce::Rectangle<float> waveRect) const
{
    if (cachedSample == nullptr || cachedSample->getNumSamples() <= 0 || waveRect.getWidth() <= 1.0f)
        return 0;
    const double total = static_cast<double> (cachedSample->getNumSamples());
    const double viewFrac = 1.0 / static_cast<double> (std::max (1.0f, zoomFactor));
    const double startFrac = static_cast<double> (scrollNormalized) * (1.0 - viewFrac);
    const double normX = std::clamp (static_cast<double> (x - waveRect.getX()) / static_cast<double> (waveRect.getWidth()), 0.0, 1.0);
    const double sampleFrac = startFrac + normX * viewFrac;
    return std::clamp (static_cast<int> (std::round (sampleFrac * total)), 0, cachedSample->getNumSamples() - 1);
}

void WaveformDisplay::resized()
{
    auto bar = getLocalBounds().reduced (10, 4).removeFromBottom (26);
    zoomInBtn.setBounds (bar.removeFromLeft (28).reduced (1));
    zoomOutBtn.setBounds (bar.removeFromLeft (28).reduced (1));
    zoomFitBtn.setBounds (bar.removeFromLeft (38).reduced (1));
    bar.removeFromLeft (8);

    snapBox.setBounds (bar.removeFromRight (92).reduced (1));
    snapLabel.setBounds (bar.removeFromRight (40));
    bar.removeFromRight (8);

    scrollSlider.setBounds (bar);
}

void WaveformDisplay::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    FlipLookAndFeel::drawHardwareCard (g, bounds, 9.0f, isFileDragHover);

    const auto waveRect = getWaveArea();

    // Inset dark waveform backdrop
    g.setColour (Palette::bgInset);
    g.fillRoundedRectangle (waveRect, 6.0f);

    // Subtle vertical beat/second grid & time ruler
    if (cachedSample != nullptr && ! cachedSample->isEmpty())
    {
        const double durSec = cachedSample->getDurationSeconds();
        const double viewFrac = 1.0 / static_cast<double> (std::max (1.0f, zoomFactor));
        const double startSec = static_cast<double> (scrollNormalized) * (1.0 - viewFrac) * durSec;
        const double visibleSec = durSec * viewFrac;

        g.setFont (juce::FontOptions (10.5f));
        const int numTicks = 12;
        for (int t = 0; t <= numTicks; ++t)
        {
            const float tx = waveRect.getX() + (waveRect.getWidth() * static_cast<float> (t)) / static_cast<float> (numTicks);
            g.setColour (Palette::borderSubtle.withAlpha (0.35f));
            g.drawVerticalLine (static_cast<int> (tx), waveRect.getY(), waveRect.getBottom());

            const double sec = startSec + (visibleSec * static_cast<double> (t)) / static_cast<double> (numTicks);
            const int mins = static_cast<int> (sec) / 60;
            const double remSec = sec - static_cast<double> (mins * 60);
            const juce::String timeStr = (visibleSec < 20.0)
                ? (juce::String (mins) + ":" + juce::String (remSec, 1).paddedLeft ('0', 4))
                : (juce::String (mins) + ":" + juce::String (static_cast<int> (remSec)).paddedLeft ('0', 2));
            g.setColour (Palette::textMuted);
            if (t == 0)
                g.drawText (timeStr, static_cast<int> (tx), static_cast<int> (waveRect.getY()) - 17, 44, 15, juce::Justification::centredLeft);
            else if (t == numTicks)
                g.drawText (timeStr, static_cast<int> (tx) - 44, static_cast<int> (waveRect.getY()) - 17, 44, 15, juce::Justification::centredRight);
            else
                g.drawText (timeStr, static_cast<int> (tx) - 22, static_cast<int> (waveRect.getY()) - 17, 44, 15, juce::Justification::centred);
        }

        // Highlight selected slice & currently sounding slices
        const int selIdx = processor.getSelectedSliceIndex();
        if (cachedSlices != nullptr)
        {
            for (int i = 0; i < cachedSlices->size(); ++i)
            {
                const auto& sl = cachedSlices->slices[static_cast<size_t> (i)];
                const float x0 = std::max (waveRect.getX(), sampleToX (sl.startSample, waveRect));
                const float x1 = std::min (waveRect.getRight(), sampleToX (sl.endSample, waveRect));
                if (x1 <= x0)
                    continue;

                const bool isPlaying = (i < 64) && ((activeSliceMask & (1ULL << static_cast<uint64_t> (i))) != 0);
                if (i == selIdx)
                {
                    g.setColour (Palette::amberCore.withAlpha (0.16f));
                    g.fillRect (x0, waveRect.getY(), x1 - x0, waveRect.getHeight());
                    g.setColour (Palette::amberCore.withAlpha (0.60f));
                    g.drawRect (x0, waveRect.getY(), x1 - x0, waveRect.getHeight(), 1.2f);
                }
                else if (isPlaying)
                {
                    g.setColour (Palette::cyanAccent.withAlpha (0.13f));
                    g.fillRect (x0, waveRect.getY(), x1 - x0, waveRect.getHeight());
                }
            }
        }

        // Center zero line
        const float midY = waveRect.getCentreY();
        g.setColour (Palette::borderSubtle.withAlpha (0.4f));
        g.drawHorizontalLine (static_cast<int> (midY), waveRect.getX(), waveRect.getRight());

        // High-resolution glowing warm amber waveform rendering
        g.saveState();
        g.reduceClipRegion (waveRect.toNearestInt());

        const int pixelW = std::max (1, static_cast<int> (waveRect.getWidth()));
        const float halfH = waveRect.getHeight() * 0.45f;
        const double startBinF = static_cast<double> (scrollNormalized) * (1.0 - viewFrac) * static_cast<double> (kPeakBins);
        const double visibleBins = static_cast<double> (kPeakBins) * viewFrac;

        juce::ColourGradient waveGrad (Palette::amberBright, waveRect.getX(), waveRect.getY(),
                                       Palette::amberDeep, waveRect.getX(), waveRect.getBottom(), false);
        g.setGradientFill (waveGrad);

        for (int px = 0; px < pixelW; ++px)
        {
            const int b0 = std::clamp (static_cast<int> (std::floor (startBinF + (static_cast<double> (px) / pixelW) * visibleBins)), 0, kPeakBins - 1);
            const int b1 = std::clamp (static_cast<int> (std::ceil (startBinF + (static_cast<double> (px + 1) / pixelW) * visibleBins)), b0, kPeakBins - 1);
            float mn = 0.0f, mx = 0.0f;
            for (int b = b0; b <= b1; ++b)
            {
                mn = std::min (mn, minPeaks[static_cast<size_t> (b)]);
                mx = std::max (mx, maxPeaks[static_cast<size_t> (b)]);
            }
            const float topY = midY - mx * halfH;
            const float botY = midY - mn * halfH;
            const float xPos = waveRect.getX() + static_cast<float> (px);
            g.drawVerticalLine (static_cast<int> (xPos), topY, std::max (topY + 1.0f, botY));
        }

        // Draw Cyan Chop Markers with numbered diamond tags (matching Designer_(2).png!)
        if (cachedSlices != nullptr)
        {
            g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
            for (int i = 0; i < cachedSlices->size(); ++i)
            {
                const auto& sl = cachedSlices->slices[static_cast<size_t> (i)];
                const float mx = sampleToX (sl.startSample, waveRect);
                if (mx < waveRect.getX() - 10.0f || mx > waveRect.getRight() + 10.0f)
                    continue;

                const bool isSel = (i == selIdx);
                const auto markerCol = sl.locked ? Palette::amberBright : (isSel ? Palette::amberCore : Palette::cyanAccent);

                // Vertical cyan laser line
                g.setColour (markerCol.withAlpha (0.85f));
                g.drawVerticalLine (static_cast<int> (mx), waveRect.getY() + 14.0f, waveRect.getBottom());

                // Diamond badge at top (clamped inside waveform clip so marker #1 at 0 is never cut off)
                const float dx = std::clamp (mx, waveRect.getX() + 10.0f, waveRect.getRight() - 10.0f);
                const float dy = waveRect.getY() + 13.0f;
                const float dr = 9.0f;
                juce::Path diamond;
                diamond.startNewSubPath (dx, dy - dr);
                diamond.lineTo (dx + dr, dy);
                diamond.lineTo (dx, dy + dr);
                diamond.lineTo (dx - dr, dy);
                diamond.closeSubPath();

                g.setColour (Palette::bgCard);
                g.fillPath (diamond);
                g.setColour (markerCol);
                g.strokePath (diamond, juce::PathStrokeType (1.4f));

                g.setColour (Palette::textPrimary);
                g.drawText (juce::String (i + 1), static_cast<int> (dx - 10.0f), static_cast<int> (dy - 7.0f), 20, 14, juce::Justification::centred);
            }
        }

        // Live moving playhead line
        if (playheadSample > 0 && activeSliceMask != 0)
        {
            const float px = sampleToX (playheadSample, waveRect);
            if (px >= waveRect.getX() && px <= waveRect.getRight())
            {
                g.setColour (juce::Colours::white.withAlpha (0.9f));
                g.drawVerticalLine (static_cast<int> (px), waveRect.getY(), waveRect.getBottom());
            }
        }

        g.restoreState();
    }
    else
    {
        g.setColour (Palette::textSecondary);
        g.setFont (juce::FontOptions (15.0f));
        g.drawText ("Drag & Drop WAV / AIFF / FLAC / MP3 Sample Here", waveRect, juce::Justification::centred);
    }

    // Subtle border over waveform box
    g.setColour (isFileDragHover ? Palette::amberCore : Palette::borderSubtle);
    g.drawRoundedRectangle (waveRect, 6.0f, isFileDragHover ? 2.0f : 1.0f);

    if (processor.isAnalyzing())
    {
        g.setColour (Palette::bgDark.withAlpha (0.72f));
        g.fillRoundedRectangle (waveRect, 6.0f);
        g.setColour (Palette::cyanAccent);
        g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        g.drawText ("Analyzing BPM, Key & Transients...", waveRect, juce::Justification::centred);
    }
}

void WaveformDisplay::mouseDown (const juce::MouseEvent& e)
{
    const auto waveRect = getWaveArea();
    if (! waveRect.contains (e.position) || cachedSample == nullptr || cachedSlices == nullptr)
        return;

    // 1. Check if clicking near a chop marker diamond or line to drag it
    for (int i = 1; i < cachedSlices->size(); ++i)
    {
        const float mx = sampleToX (cachedSlices->slices[static_cast<size_t> (i)].startSample, waveRect);
        if (std::abs (e.position.x - mx) <= 9.0f)
        {
            if (e.mods.isRightButtonDown())
            {
                juce::PopupMenu m;
                m.addItem (1, "Delete Slice Marker " + juce::String (i + 1));
                m.addItem (2, cachedSlices->slices[static_cast<size_t> (i)].locked ? "Unlock Slice" : "Lock Slice");
                m.showMenuAsync (juce::PopupMenu::Options(), [this, i] (int choice) {
                    if (choice == 1)
                        processor.deleteSliceMarker (i);
                    else if (choice == 2 && cachedSlices != nullptr && i < cachedSlices->size())
                    {
                        auto sl = cachedSlices->slices[static_cast<size_t> (i)];
                        sl.locked = ! sl.locked;
                        processor.updateSlice (i, sl, false);
                    }
                });
                return;
            }
            draggingMarkerSliceIdx = i;
            processor.setSelectedSliceIndex (i);
            repaint();
            return;
        }
    }

    // 2. Otherwise select and audition the clicked slice
    const int clickedSample = xToSample (e.position.x, waveRect);
    for (int i = 0; i < cachedSlices->size(); ++i)
    {
        const auto& sl = cachedSlices->slices[static_cast<size_t> (i)];
        if (clickedSample >= sl.startSample && clickedSample < sl.endSample)
        {
            processor.setSelectedSliceIndex (i);
            if (e.mods.isRightButtonDown())
            {
                juce::PopupMenu m;
                m.addItem (1, "Add Slice Marker Here");
                m.addItem (2, sl.locked ? "Unlock Slice " + juce::String (i + 1) : "Lock Slice " + juce::String (i + 1));
                if (i > 0) m.addItem (3, "Delete Slice " + juce::String (i + 1));
                m.showMenuAsync (juce::PopupMenu::Options(), [this, i, clickedSample] (int choice) {
                    if (choice == 1)
                        processor.addManualSliceMarker (clickedSample);
                    else if (choice == 2 && cachedSlices != nullptr && i < cachedSlices->size())
                    {
                        auto copy = cachedSlices->slices[static_cast<size_t> (i)];
                        copy.locked = ! copy.locked;
                        processor.updateSlice (i, copy, false);
                    }
                    else if (choice == 3)
                        processor.deleteSliceMarker (i);
                });
            }
            else
            {
                processor.triggerUiNoteOn (sl.midiNote, 0.92f);
            }
            repaint();
            return;
        }
    }
}

void WaveformDisplay::mouseDrag (const juce::MouseEvent& e)
{
    if (draggingMarkerSliceIdx > 0 && cachedSample != nullptr)
    {
        const auto waveRect = getWaveArea();
        const int newSample = xToSample (e.position.x, waveRect);
        processor.moveSliceMarker (draggingMarkerSliceIdx, newSample);
        refreshFromProcessor();
    }
}

void WaveformDisplay::mouseUp (const juce::MouseEvent&)
{
    if (draggingMarkerSliceIdx > 0)
    {
        draggingMarkerSliceIdx = -1;
    }
    else if (cachedSlices != nullptr)
    {
        const int idx = processor.getSelectedSliceIndex();
        if (idx >= 0 && idx < cachedSlices->size())
            processor.triggerUiNoteOff (cachedSlices->slices[static_cast<size_t> (idx)].midiNote);
    }
}

void WaveformDisplay::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto waveRect = getWaveArea();
    if (! waveRect.contains (e.position) || cachedSample == nullptr)
        return;
    const int pos = xToSample (e.position.x, waveRect);
    processor.addManualSliceMarker (pos);
    refreshFromProcessor();
}

void WaveformDisplay::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    if (std::abs (wheel.deltaY) > 0.001f)
    {
        zoomFactor = std::clamp (zoomFactor * (wheel.deltaY > 0.0f ? 1.2f : 0.83f), 1.0f, 16.0f);
        if (zoomFactor <= 1.01f)
        {
            scrollNormalized = 0.0f;
            scrollSlider.setValue (0.0, juce::dontSendNotification);
        }
        repaint();
    }
}

bool WaveformDisplay::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (SampleLoader::isSupportedAudioFile (juce::File (f)))
            return true;
    return false;
}

void WaveformDisplay::fileDragEnter (const juce::StringArray&, int, int)
{
    isFileDragHover = true;
    repaint();
}

void WaveformDisplay::fileDragExit (const juce::StringArray&)
{
    isFileDragHover = false;
    repaint();
}

void WaveformDisplay::filesDropped (const juce::StringArray& files, int, int)
{
    isFileDragHover = false;
    for (const auto& f : files)
    {
        juce::File file (f);
        if (SampleLoader::isSupportedAudioFile (file))
        {
            processor.loadSampleFileAsync (file);
            break;
        }
    }
    repaint();
}

} // namespace flipdna
