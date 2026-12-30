#include "AudioRenderer.h"
#include "../synth/VoiceManager.h"
#include "../midi/MidiPatternGenerator.h"
#include <algorithm>
#include <cmath>

namespace flipdna
{

void AudioRenderer::applyPeakNormalization (juce::AudioBuffer<float>& buffer, float targetPeakLinear)
{
    float peak = 0.0f;
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        peak = std::max (peak, buffer.getMagnitude (ch, 0, buffer.getNumSamples()));
    if (peak > 1.0e-5f)
        buffer.applyGain (targetPeakLinear / peak);
}

juce::AudioBuffer<float> AudioRenderer::renderPattern (const SampleData& sample,
                                                       const SliceBank& slices,
                                                       const FlipPattern& pattern,
                                                       const EffectsParams& fxParams,
                                                       const AudioExportOptions& options) const
{
    const double sr = std::clamp (options.sampleRate, 22050.0, 192000.0);
    const double bpm = std::clamp (options.renderBpm > 20.0 ? options.renderBpm : pattern.bpm, 40.0, 240.0);
    const double totalBeats = std::max (1.0, pattern.getTotalBeats());
    const double patternSeconds = (totalBeats * 60.0) / bpm;
    const double tailSec = options.includeTail ? std::clamp (options.tailSeconds, 0.0, 8.0) : 0.0;

    const int patternSamples = std::max (1, static_cast<int> (std::round (patternSeconds * sr)));
    const int tailSamples = static_cast<int> (std::round (tailSec * sr));
    const int totalSamples = patternSamples + tailSamples;

    // Prepare continuous warpedMasterAudio (and per-slice overrides) matching real-time MPC play-through!
    SliceBank renderBank = slices;
    PitchShiftProcessor pitchProc;
    TimeStretchProcessor masterStretch;
    const StretchQuality qual = options.highQualityStretch ? StretchQuality::HighQuality : StretchQuality::Realtime;

    const bool needsGlobalWarp = (std::abs (options.globalPitchSemitones) > 0.01f)
                              || (std::abs (options.globalTimeStretchRatio - 1.0) > 0.005);
    if (needsGlobalWarp)
    {
        auto warped = std::make_shared<ProcessedSliceAudio>();
        warped->buffer = masterStretch.process (sample.buffer, sample.sampleRate,
                                                options.globalTimeStretchRatio,
                                                static_cast<double> (options.globalPitchSemitones),
                                                qual, options.preserveFormants, true);
        warped->sampleRate = sample.sampleRate;
        warped->pitchSemitones = options.globalPitchSemitones;
        warped->timeStretchRatio = static_cast<float> (options.globalTimeStretchRatio);
        warped->formantPreserved = options.preserveFormants;
        renderBank.warpedMasterAudio = std::move (warped);
    }
    else
    {
        renderBank.warpedMasterAudio.reset();
    }

    for (auto& sl : renderBank.slices)
    {
        const bool hasPerSliceOverride = (std::abs (sl.pitchSemitones) > 0.01f)
                                      || (std::abs (sl.timeStretchRatio - 1.0f) > 0.005f);
        if (hasPerSliceOverride)
        {
            sl.processedAudio = pitchProc.renderSlice (sample, sl,
                                                       options.globalPitchSemitones,
                                                       options.globalTimeStretchRatio,
                                                       qual, options.preserveFormants);
        }
        else
        {
            sl.processedAudio.reset();
        }
    }

    VoiceManager vm;
    vm.prepare (sr);
    vm.setMaxVoices (options.maxVoices);
    vm.setPolyphonic (options.polyphonic);
    vm.setGlobalPitchSemitones (options.globalPitchSemitones);
    vm.setAutoFadeEnabled (options.autoFadeEnabled);

    EffectsProcessor fx;
    constexpr int kBlockSize = 256;
    fx.prepare (sr, kBlockSize);
    EffectsParams localFx = fxParams;
    localFx.hostBpm = bpm;
    fx.snapSmoothersTo (localFx);
    const int fxLatency = fx.getLatencySamples();

    // Build sorted list of one-shot sample-accurate events across [0, patternSamples)
    struct OfflineEv
    {
        int samplePos = 0;
        bool isNoteOn = true;
        PatternEvent ev;
    };
    std::vector<OfflineEv> timeline;
    timeline.reserve (pattern.events.size() * 2);

    const double samplesPerBeat = (60.0 / bpm) * sr;
    for (const auto& ev : pattern.events)
    {
        const int onPos = std::clamp (static_cast<int> (std::round (ev.startBeat * samplesPerBeat)), 0, patternSamples - 1);
        const int offPos = std::clamp (static_cast<int> (std::round ((ev.startBeat + std::max (0.04, ev.durationBeats)) * samplesPerBeat)),
                                       onPos + 1, patternSamples);
        timeline.push_back ({ onPos, true, ev });
        timeline.push_back ({ offPos, false, ev });
    }

    std::sort (timeline.begin(), timeline.end(), [] (const OfflineEv& a, const OfflineEv& b) {
        if (a.samplePos != b.samplePos)
            return a.samplePos < b.samplePos;
        return (! a.isNoteOn && b.isNoteOn);
    });

    juce::AudioBuffer<float> output (2, totalSamples);
    output.clear();
    juce::AudioBuffer<float> blockBuf (2, kBlockSize);

    // Render totalSamples + fxLatency and discard leading fxLatency samples so Beat 1 lands on exact sample 0!
    const int renderTotal = totalSamples + fxLatency;
    size_t evCursor = 0;
    for (int pos = 0; pos < renderTotal; pos += kBlockSize)
    {
        const int blockLen = std::min (kBlockSize, renderTotal - pos);
        blockBuf.setSize (2, blockLen, false, false, true);
        blockBuf.clear();

        int subPos = 0;
        while (evCursor < timeline.size() && timeline[evCursor].samplePos < pos + blockLen)
        {
            const int relPos = std::clamp (timeline[evCursor].samplePos - pos, subPos, blockLen);
            if (relPos > subPos)
                vm.renderBlock (blockBuf, subPos, relPos - subPos);
            subPos = relPos;

            const auto& item = timeline[evCursor];
            if (item.isNoteOn)
            {
                vm.noteOn (&sample, &renderBank, item.ev.triggerMidiNote, item.ev.velocity,
                           item.ev.pitchOffsetSemitones, item.ev.filterCutoffMod,
                           item.ev.panOffset, item.ev.reverse);
            }
            else
            {
                vm.noteOff (item.ev.triggerMidiNote);
            }
            ++evCursor;
        }

        if (subPos < blockLen)
            vm.renderBlock (blockBuf, subPos, blockLen - subPos);

        fx.process (blockBuf, localFx);

        // Copy latency-compensated portion into output [0, totalSamples)
        const int outStart = pos - fxLatency;
        const int srcOffset = outStart < 0 ? -outStart : 0;
        const int dstOffset = std::max (0, outStart);
        const int copyLen = std::min (blockLen - srcOffset, totalSamples - dstOffset);
        if (copyLen > 0)
        {
            output.copyFrom (0, dstOffset, blockBuf, 0, srcOffset, copyLen);
            output.copyFrom (1, dstOffset, blockBuf, 1, srcOffset, copyLen);
        }
    }

    // Smooth 3 ms micro fade-out at end of render to prevent any truncation click
    const int fadeOut = std::min (totalSamples / 8, static_cast<int> (0.003 * sr));
    for (int ch = 0; ch < 2; ++ch)
    {
        auto* p = output.getWritePointer (ch);
        for (int i = 0; i < fadeOut; ++i)
            p[totalSamples - 1 - i] *= static_cast<float> (i) / static_cast<float> (std::max (1, fadeOut));
    }

    if (options.normalize)
        applyPeakNormalization (output);

    return output;
}

juce::AudioBuffer<float> AudioRenderer::renderSingleSlice (const SampleData& sample,
                                                           const Slice& slice,
                                                           const EffectsParams& fxParams,
                                                           const AudioExportOptions& options,
                                                           bool applyEffects) const
{
    const double sr = std::clamp (options.sampleRate, 22050.0, 192000.0);
    SliceBank singleBank;
    Slice copySlice = slice;
    copySlice.id = 0;
    copySlice.midiNote = kBaseMidiNote;
    copySlice.muted = false;
    copySlice.solo = false;
    copySlice.loop = false;

    const double totalStretch = options.globalTimeStretchRatio * static_cast<double> (copySlice.timeStretchRatio);
    const double sliceSec = (static_cast<double> (std::max (64, copySlice.getLengthSamples())) / std::max (1.0, sample.sampleRate)) * totalStretch;
    const double tailSec = (applyEffects && options.includeTail) ? std::min (options.tailSeconds, 1.5) : 0.05;
    const int noteSamples = std::max (64, static_cast<int> (std::round (sliceSec * sr)));
    const int totalSamples = noteSamples + static_cast<int> (std::round ((tailSec + copySlice.releaseMs * 0.001) * sr));

    PitchShiftProcessor pitchProc;
    const StretchQuality qual = options.highQualityStretch ? StretchQuality::HighQuality : StretchQuality::Realtime;
    copySlice.processedAudio = pitchProc.renderSlice (sample, copySlice, options.globalPitchSemitones,
                                                      options.globalTimeStretchRatio, qual, options.preserveFormants);
    singleBank.slices.push_back (copySlice);

    VoiceManager vm;
    vm.prepare (sr);
    vm.setGlobalPitchSemitones (options.globalPitchSemitones);
    vm.setAutoFadeEnabled (options.autoFadeEnabled);

    EffectsProcessor fx;
    constexpr int kBlockSize = 256;
    fx.prepare (sr, kBlockSize);
    if (applyEffects)
        fx.snapSmoothersTo (fxParams);
    const int fxLatency = applyEffects ? fx.getLatencySamples() : 0;

    juce::AudioBuffer<float> output (2, totalSamples);
    output.clear();
    juce::AudioBuffer<float> blockBuf (2, kBlockSize);

    vm.noteOn (&sample, &singleBank, kBaseMidiNote, 1.0f);
    bool noteReleased = false;

    const int renderTotal = totalSamples + fxLatency;
    for (int pos = 0; pos < renderTotal; pos += kBlockSize)
    {
        const int blockLen = std::min (kBlockSize, renderTotal - pos);
        blockBuf.setSize (2, blockLen, false, false, true);
        blockBuf.clear();

        if (! noteReleased && pos >= noteSamples)
        {
            vm.noteOff (kBaseMidiNote);
            noteReleased = true;
        }

        vm.renderBlock (blockBuf, 0, blockLen);
        if (applyEffects)
            fx.process (blockBuf, fxParams);

        const int outStart = pos - fxLatency;
        const int srcOffset = outStart < 0 ? -outStart : 0;
        const int dstOffset = std::max (0, outStart);
        const int copyLen = std::min (blockLen - srcOffset, totalSamples - dstOffset);
        if (copyLen > 0)
        {
            output.copyFrom (0, dstOffset, blockBuf, 0, srcOffset, copyLen);
            output.copyFrom (1, dstOffset, blockBuf, 1, srcOffset, copyLen);
        }
    }

    if (options.normalize)
        applyPeakNormalization (output);

    return output;
}

bool AudioRenderer::writeWavFile (const juce::AudioBuffer<float>& buffer,
                                  double sampleRate,
                                  ExportBitDepth bitDepth,
                                  const juce::File& targetFile)
{
    if (buffer.getNumSamples() <= 0 || buffer.getNumChannels() <= 0 || sampleRate <= 0.0)
        return false;

    targetFile.getParentDirectory().createDirectory();
    if (targetFile.existsAsFile())
        targetFile.deleteFile();

    std::unique_ptr<juce::FileOutputStream> stream (targetFile.createOutputStream());
    if (stream == nullptr || ! stream->openedOk())
        return false;

    juce::WavAudioFormat wavFormat;
    const int bits = static_cast<int> (bitDepth);
    // JUCE WavAudioFormat automatically writes IEEE Float format when bits == 32!
    std::unique_ptr<juce::AudioFormatWriter> writer (
        wavFormat.createWriterFor (stream.get(),
                                   sampleRate,
                                   static_cast<unsigned int> (buffer.getNumChannels()),
                                   bits,
                                   {},
                                   0));
    if (writer == nullptr)
        return false;

    stream.release(); // writer now owns stream
    return writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());
}

} // namespace flipdna
