#pragma once

#include "../core/SampleData.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>
#include <functional>

namespace flipdna
{

struct SampleLoadResult
{
    bool success = false;
    juce::String errorMessage;
    SampleSnapshotPtr sample;
};

class SampleLoader
{
public:
    SampleLoader();
    ~SampleLoader() = default;

    // Supported file extensions: wav, aif, aiff, flac, mp3
    static bool isSupportedAudioFile (const juce::File& file);
    static juce::String getWildcardFilter();

    // Synchronous decode (call from background thread or offline tests, NEVER audio thread).
    SampleLoadResult loadFromFile (const juce::File& file,
                                   uint64_t revisionId = 1,
                                   const std::atomic<bool>* cancelFlag = nullptr) const;

    // Wrap an in-memory buffer into an immutable SampleData snapshot.
    static SampleSnapshotPtr createFromBuffer (const juce::AudioBuffer<float>& buffer,
                                               double sampleRate,
                                               const juce::String& name,
                                               uint64_t revisionId = 1,
                                               int bitDepth = 24,
                                               const juce::File& sourceFile = {});

    // Generates a musical 4-bar 90 BPM C-minor soul-electric-piano + bass + drum-break
    // stereo sample in memory so first-time users can immediately audition and flip.
    static SampleSnapshotPtr createBuiltInSoulDemoSample (double sampleRate = 44100.0,
                                                          uint64_t revisionId = 1);

private:
    mutable juce::AudioFormatManager formatManager;
    static constexpr double kMaxDurationSeconds = 300.0; // 5 minutes safety limit
};

} // namespace flipdna
