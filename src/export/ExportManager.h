#pragma once

#include "AudioRenderer.h"
#include "../midi/MidiPatternGenerator.h"

namespace flipdna
{

class ExportManager
{
public:
    ExportManager() = default;

    // Export complete flip arrangement to a specified WAV file.
    bool exportFlipAudio (const SampleData& sample,
                          const SliceBank& slices,
                          const FlipPattern& pattern,
                          const EffectsParams& fxParams,
                          const AudioExportOptions& options,
                          const juce::File& targetFile) const;

    // Export all slices as individual WAV files into targetDirectory.
    int exportIndividualSlices (const SampleData& sample,
                                const SliceBank& slices,
                                const EffectsParams& fxParams,
                                const AudioExportOptions& options,
                                const juce::File& targetDirectory,
                                bool applyEffects = true) const;

    // Export flip arrangement as a standard .mid file.
    bool exportFlipMidi (const FlipPattern& pattern,
                         const juce::File& targetFile,
                         double overrideBpm = 0.0) const;

    // Creates a temporary rendered WAV or MID file suitable for JUCE
    // DragAndDropContainer::performExternalDragDropOfFiles into any DAW.
    juce::File prepareAudioDragOutFile (const SampleData& sample,
                                        const SliceBank& slices,
                                        const FlipPattern& pattern,
                                        const EffectsParams& fxParams,
                                        const AudioExportOptions& options) const;

    juce::File prepareMidiDragOutFile (const FlipPattern& pattern,
                                       double overrideBpm = 0.0) const;

    static juce::File getExportTempDirectory();

private:
    static juce::String sanitizeFilename (const juce::String& name);
    AudioRenderer renderer;
};

} // namespace flipdna
