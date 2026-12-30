#include "ExportManager.h"

namespace flipdna
{

juce::File ExportManager::getExportTempDirectory()
{
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory)
                   .getChildFile ("PrateekFlipDNA_Exports");
    dir.createDirectory();
    return dir;
}

juce::String ExportManager::sanitizeFilename (const juce::String& name)
{
    auto s = name.retainCharacters ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_- ");
    s = s.trim().replaceCharacter (' ', '_');
    return s.isNotEmpty() ? s : "FlipDNA_Export";
}

bool ExportManager::exportFlipAudio (const SampleData& sample,
                                     const SliceBank& slices,
                                     const FlipPattern& pattern,
                                     const EffectsParams& fxParams,
                                     const AudioExportOptions& options,
                                     const juce::File& targetFile) const
{
    auto rendered = renderer.renderPattern (sample, slices, pattern, fxParams, options);
    return AudioRenderer::writeWavFile (rendered, options.sampleRate, options.bitDepth, targetFile);
}

int ExportManager::exportIndividualSlices (const SampleData& sample,
                                           const SliceBank& slices,
                                           const EffectsParams& fxParams,
                                           const AudioExportOptions& options,
                                           const juce::File& targetDirectory,
                                           bool applyEffects) const
{
    targetDirectory.createDirectory();
    const juce::String base = sanitizeFilename (sample.displayName.upToLastOccurrenceOf (".", false, false));
    int written = 0;

    for (int i = 0; i < slices.size(); ++i)
    {
        const auto& sl = slices.slices[static_cast<size_t> (i)];
        auto buf = renderer.renderSingleSlice (sample, sl, fxParams, options, applyEffects);
        const juce::String fileName = base + "_Slice_" + juce::String (i + 1).paddedLeft ('0', 2) + ".wav";
        if (AudioRenderer::writeWavFile (buf, options.sampleRate, options.bitDepth, targetDirectory.getChildFile (fileName)))
            ++written;
    }
    return written;
}

bool ExportManager::exportFlipMidi (const FlipPattern& pattern,
                                    const juce::File& targetFile,
                                    double overrideBpm) const
{
    return MidiPatternGenerator::exportMidiToFile (pattern, targetFile, overrideBpm);
}

juce::File ExportManager::prepareAudioDragOutFile (const SampleData& sample,
                                                   const SliceBank& slices,
                                                   const FlipPattern& pattern,
                                                   const EffectsParams& fxParams,
                                                   const AudioExportOptions& options) const
{
    const auto dir = getExportTempDirectory();
    const juce::String fname = "FlipDNA_" + sanitizeFilename (pattern.name)
                             + "_" + juce::String (static_cast<int> (std::round (options.renderBpm > 20.0 ? options.renderBpm : pattern.bpm)))
                             + "bpm.wav";
    const auto file = dir.getChildFile (fname);
    if (exportFlipAudio (sample, slices, pattern, fxParams, options, file))
        return file;
    return {};
}

juce::File ExportManager::prepareMidiDragOutFile (const FlipPattern& pattern, double overrideBpm) const
{
    const auto dir = getExportTempDirectory();
    const juce::String fname = "FlipDNA_" + sanitizeFilename (pattern.name) + ".mid";
    const auto file = dir.getChildFile (fname);
    if (exportFlipMidi (pattern, file, overrideBpm))
        return file;
    return {};
}

} // namespace flipdna
