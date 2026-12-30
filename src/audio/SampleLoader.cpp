#include "SampleLoader.h"
#include <cmath>

namespace flipdna
{

SampleLoader::SampleLoader()
{
    formatManager.registerBasicFormats();
}

bool SampleLoader::isSupportedAudioFile (const juce::File& file)
{
    if (! file.existsAsFile())
        return false;
    const auto ext = file.getFileExtension().toLowerCase();
    return ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".flac" || ext == ".mp3";
}

juce::String SampleLoader::getWildcardFilter()
{
    return "*.wav;*.aif;*.aiff;*.flac;*.mp3";
}

SampleLoadResult SampleLoader::loadFromFile (const juce::File& file,
                                             uint64_t revisionId,
                                             const std::atomic<bool>* cancelFlag) const
{
    SampleLoadResult result;

    if (! file.existsAsFile())
    {
        result.errorMessage = "File does not exist: " + file.getFullPathName();
        return result;
    }

    if (file.getSize() <= 0)
    {
        result.errorMessage = "Audio file is empty: " + file.getFileName();
        return result;
    }

    std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));
    if (reader == nullptr)
    {
        result.errorMessage = "Unsupported or unreadable audio format: " + file.getFileName();
        return result;
    }

    if (reader->sampleRate <= 0.0 || reader->numChannels == 0 || reader->lengthInSamples <= 0)
    {
        result.errorMessage = "Audio file contains no valid audio samples.";
        return result;
    }

    const int64_t maxSamples = static_cast<int64_t> (std::floor (kMaxDurationSeconds * reader->sampleRate));
    const int64_t totalToRead = std::min<int64_t> (reader->lengthInSamples, maxSamples);
    const int numSamples = static_cast<int> (totalToRead);
    const int srcChannels = static_cast<int> (reader->numChannels);
    const int dstChannels = srcChannels == 1 ? 2 : std::min (2, srcChannels);

    juce::AudioBuffer<float> tempBuf (srcChannels, numSamples);
    constexpr int kChunk = 65536;
    int64_t pos = 0;
    while (pos < totalToRead)
    {
        if (cancelFlag != nullptr && cancelFlag->load (std::memory_order_relaxed))
        {
            result.errorMessage = "Sample load cancelled.";
            return result;
        }
        const int block = static_cast<int> (std::min<int64_t> (kChunk, totalToRead - pos));
        if (! reader->read (&tempBuf, static_cast<int> (pos), block, pos, true, true))
        {
            result.errorMessage = "Failed while reading audio data from " + file.getFileName();
            return result;
        }
        pos += block;
    }

    auto data = std::make_shared<SampleData>();
    data->buffer.setSize (dstChannels, numSamples, false, true, true);
    if (srcChannels == 1)
    {
        data->buffer.copyFrom (0, 0, tempBuf, 0, 0, numSamples);
        data->buffer.copyFrom (1, 0, tempBuf, 0, 0, numSamples);
    }
    else
    {
        data->buffer.copyFrom (0, 0, tempBuf, 0, 0, numSamples);
        data->buffer.copyFrom (1, 0, tempBuf, 1, 0, numSamples);
    }

    // Sanitize NaN/Inf from malformed files
    for (int ch = 0; ch < data->buffer.getNumChannels(); ++ch)
    {
        auto* ptr = data->buffer.getWritePointer (ch);
        for (int i = 0; i < numSamples; ++i)
        {
            if (! std::isfinite (ptr[i]))
                ptr[i] = 0.0f;
        }
    }

    data->sampleRate = reader->sampleRate;
    data->bitDepth = reader->bitsPerSample > 0 ? static_cast<int> (reader->bitsPerSample) : 24;
    data->sourceFile = file;
    data->displayName = file.getFileName();
    data->revisionId = revisionId;

    result.success = true;
    result.sample = std::move (data);
    return result;
}

SampleSnapshotPtr SampleLoader::createFromBuffer (const juce::AudioBuffer<float>& buffer,
                                                  double sampleRate,
                                                  const juce::String& name,
                                                  uint64_t revisionId,
                                                  int bitDepth,
                                                  const juce::File& sourceFile)
{
    auto data = std::make_shared<SampleData>();
    const int numSamples = buffer.getNumSamples();
    const int srcChannels = buffer.getNumChannels();
    if (numSamples > 0 && srcChannels > 0)
    {
        data->buffer.setSize (2, numSamples, false, true, true);
        data->buffer.copyFrom (0, 0, buffer, 0, 0, numSamples);
        data->buffer.copyFrom (1, 0, buffer, srcChannels > 1 ? 1 : 0, 0, numSamples);
    }
    data->sampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    data->bitDepth = bitDepth;
    data->sourceFile = sourceFile;
    data->displayName = name;
    data->revisionId = revisionId;
    return data;
}

SampleSnapshotPtr SampleLoader::createBuiltInSoulDemoSample (double sampleRate, uint64_t revisionId)
{
    // 4 bars at 90 BPM in C minor (Cm9 -> Fm9 -> Abmaj7 -> G7#9) with warm Rhodes EP,
    // sub-bass, and crisp vinyl-style boom-bap drum accents.
    const double bpm = 90.0;
    const double beatsPerSec = bpm / 60.0;
    const int totalBeats = 16; // 4 bars
    const int numSamples = static_cast<int> (std::round ((static_cast<double> (totalBeats) / beatsPerSec) * sampleRate));

    juce::AudioBuffer<float> buf (2, numSamples);
    buf.clear();

    auto* left = buf.getWritePointer (0);
    auto* right = buf.getWritePointer (1);

    auto midiToHz = [] (double midi) { return 440.0 * std::pow (2.0, (midi - 69.0) / 12.0); };

    struct ChordEvent
    {
        double beatStart;
        double beatLen;
        std::array<int, 4> notes;
        int bassNote;
    };

    const std::array<ChordEvent, 8> chords {{
        { 0.0,  2.0, { 60, 63, 67, 74 }, 36 }, // Cm9
        { 2.0,  2.0, { 60, 63, 70, 74 }, 36 }, // Cm9 inversion
        { 4.0,  2.0, { 53, 56, 60, 67 }, 41 }, // Fm9
        { 6.0,  2.0, { 56, 60, 63, 67 }, 41 }, // Fm7
        { 8.0,  2.0, { 56, 60, 63, 67 }, 44 }, // Abmaj7
        { 10.0, 2.0, { 58, 62, 65, 68 }, 46 }, // Bb7sus
        { 12.0, 2.0, { 55, 59, 62, 65 }, 43 }, // G7
        { 14.0, 2.0, { 55, 60, 63, 67 }, 43 }  // Cm/G turnaround
    }};

    const double twoPi = juce::MathConstants<double>::twoPi;

    // Synthesize warm electric piano chords + bass
    for (const auto& ev : chords)
    {
        const int startSmp = static_cast<int> (std::round ((ev.beatStart / beatsPerSec) * sampleRate));
        const int lenSmp = static_cast<int> (std::round ((ev.beatLen / beatsPerSec) * sampleRate));
        const int endSmp = std::min (numSamples, startSmp + lenSmp);
        const double bassHz = midiToHz (ev.bassNote);

        for (int i = startSmp; i < endSmp; ++i)
        {
            const double t = static_cast<double> (i - startSmp) / sampleRate;
            const double rel = static_cast<double> (i - startSmp) / std::max (1, lenSmp);
            const double env = std::min (1.0, t / 0.008) * std::exp (-t * 1.45) * (rel > 0.92 ? (1.0 - rel) / 0.08 : 1.0);
            const double tineEnv = std::exp (-t * 14.0);
            const double trem = 1.0 + 0.12 * std::sin (twoPi * 3.0 * (static_cast<double> (i) / sampleRate));

            double chordL = 0.0;
            double chordR = 0.0;
            for (size_t n = 0; n < ev.notes.size(); ++n)
            {
                const double f = midiToHz (ev.notes[n]);
                const double pan = (n % 2 == 0) ? 0.35 : 0.65;
                const double voice = (0.72 * std::sin (twoPi * f * t)
                                    + 0.22 * std::sin (twoPi * 2.0 * f * t) * std::exp (-t * 2.5)
                                    + 0.14 * std::sin (twoPi * 4.0 * f * t) * tineEnv) * env;
                chordL += voice * (1.0 - pan * 0.45);
                chordR += voice * (0.55 + pan * 0.45);
            }

            const double bassEnv = std::min (1.0, t / 0.005) * std::exp (-t * 1.8);
            const double bass = (0.8 * std::sin (twoPi * bassHz * t) + 0.2 * std::sin (twoPi * 2.0 * bassHz * t)) * bassEnv * 0.24;

            left[i]  += static_cast<float> (chordL * 0.14 * trem + bass);
            right[i] += static_cast<float> (chordR * 0.14 * (2.0 - trem) + bass);
        }
    }

    // Add punchy boom-bap drum transients (kick on 1, 2.75, 3.5; snare on 2, 4; hats on 8ths)
    uint32_t noiseState = 0x12345678u;
    auto nextNoise = [&noiseState]() -> float
    {
        noiseState = noiseState * 1664525u + 1013904223u;
        return static_cast<float> (static_cast<int32_t> (noiseState)) / 2147483648.0f;
    };

    for (int bar = 0; bar < 4; ++bar)
    {
        const double barStart = bar * 4.0;
        const std::array<double, 3> kickBeats { 0.0, 2.5, 3.25 };
        for (double kb : kickBeats)
        {
            const int startSmp = static_cast<int> (std::round (((barStart + kb) / beatsPerSec) * sampleRate));
            const int lenSmp = static_cast<int> (0.22 * sampleRate);
            double phase = 0.0;
            for (int j = 0; j < lenSmp && (startSmp + j) < numSamples; ++j)
            {
                const double t = static_cast<double> (j) / sampleRate;
                const double freq = 48.0 + 130.0 * std::exp (-t * 32.0);
                phase += twoPi * freq / sampleRate;
                const float env = static_cast<float> (std::min (1.0, t / 0.002) * std::exp (-t * 14.0));
                const float k = std::tanh (static_cast<float> (std::sin (phase)) * 1.5f) * env * 0.32f;
                left[startSmp + j] += k;
                right[startSmp + j] += k;
            }
        }

        const std::array<double, 2> snareBeats { 1.0, 3.0 };
        for (double sb : snareBeats)
        {
            const int startSmp = static_cast<int> (std::round (((barStart + sb) / beatsPerSec) * sampleRate));
            const int lenSmp = static_cast<int> (0.18 * sampleRate);
            for (int j = 0; j < lenSmp && (startSmp + j) < numSamples; ++j)
            {
                const double t = static_cast<double> (j) / sampleRate;
                const float body = static_cast<float> (std::sin (twoPi * 185.0 * t) * std::exp (-t * 24.0));
                const float snap = nextNoise() * static_cast<float> (std::exp (-t * 20.0));
                const float s = (body * 0.18f + snap * 0.22f) * static_cast<float> (std::min (1.0, t / 0.001));
                left[startSmp + j] += s;
                right[startSmp + j] += s * 0.96f;
            }
        }

        // Swung 8th closed hi-hats
        for (int step = 0; step < 8; ++step)
        {
            const double swing = (step % 2 == 1) ? 0.06 : 0.0;
            const int startSmp = static_cast<int> (std::round (((barStart + step * 0.5 + swing) / beatsPerSec) * sampleRate));
            const int lenSmp = static_cast<int> (0.045 * sampleRate);
            float prev = 0.0f;
            for (int j = 0; j < lenSmp && (startSmp + j) < numSamples; ++j)
            {
                const double t = static_cast<double> (j) / sampleRate;
                const float n = nextNoise();
                const float hp = n - prev;
                prev = n;
                const float hh = hp * static_cast<float> (std::exp (-t * 65.0)) * 0.07f;
                left[startSmp + j] += hh * 0.85f;
                right[startSmp + j] += hh * 1.15f;
            }
        }
    }

    // Gentle soft-clip limiting to ensure clean headroom
    for (int ch = 0; ch < 2; ++ch)
    {
        auto* p = buf.getWritePointer (ch);
        for (int i = 0; i < numSamples; ++i)
            p[i] = std::tanh (p[i] * 1.1f) * 0.88f;
    }

    return createFromBuffer (buf, sampleRate, "Soul Break.wav", revisionId, 24);
}

} // namespace flipdna
