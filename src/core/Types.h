#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include <cstdint>
#include <string>

namespace flipdna
{

static constexpr int kBaseMidiNote = 36; // C1 chromatic slice start
static constexpr int kMaxSlices = 64;
static constexpr int kMaxVoices = 32;
static constexpr int kDefaultVoices = 8;

enum class ChopMode : int
{
    Transient = 0,
    Grid = 1,
    Smart = 2,
    MusicalPhrase = 3,
    Manual = 4
};

enum class GridDivision : int
{
    Quarter = 0,      // 1/4
    Eighth = 1,       // 1/8
    Sixteenth = 2,    // 1/16
    ThirtySecond = 3, // 1/32
    EighthTriplet = 4,// 1/8T
    SixteenthTriplet = 5 // 1/16T
};

enum class FlipStyle : int
{
    BoomBap = 0,
    Trap = 1,
    LoFi = 2,
    House = 3,
    SoulFlip = 4,
    JazzFlip = 5,
    RnB = 6,
    Experimental = 7
};

static constexpr int kNumFlipStyles = 8;

enum class MusicalMode : int
{
    Major = 0,
    Minor = 1
};

enum class PlaybackDirection : int
{
    Forward = 0,
    Reverse = 1,
    PingPong = 2
};

enum class FilterMode : int
{
    LowPass = 0,
    HighPass = 1,
    BandPass = 2
};

enum class StretchQuality : int
{
    Realtime = 0,
    HighQuality = 1
};

enum class TempoSyncMode : int
{
    HostSync = 0,
    OriginalTempo = 1,
    HalfTime = 2,
    DoubleTime = 3
};

enum class PitchScaleMode : int
{
    ScaleConstrained = 0,
    Chromatic = 1
};

enum class ExportBitDepth : int
{
    Bits16 = 16,
    Bits24 = 24,
    Float32 = 32
};

inline juce::String getNoteName (int pitchClass, bool useFlats = false)
{
    static constexpr const char* kSharpNames[12] = {
        "C", "C#", "D", "D#", "E", "F",
        "F#", "G", "G#", "A", "A#", "B"
    };
    static constexpr const char* kFlatNames[12] = {
        "C", "Db", "D", "Eb", "E", "F",
        "Gb", "G", "Ab", "A", "Bb", "B"
    };
    const int idx = ((pitchClass % 12) + 12) % 12;
    return juce::String (useFlats ? kFlatNames[idx] : kSharpNames[idx]);
}

inline bool shouldUseFlatsForKey (int rootPitchClass, MusicalMode mode) noexcept
{
    const int r = ((rootPitchClass % 12) + 12) % 12;
    if (mode == MusicalMode::Minor)
        // Flat minor keys: Cm(0), Dm(2), Ebm(3), Fm(5), Gm(7), Bbm(10)
        return r == 0 || r == 2 || r == 3 || r == 5 || r == 7 || r == 10;
    // Flat major keys: Db(1), Eb(3), F(5), Gb(6), Ab(8), Bb(10)
    return r == 1 || r == 3 || r == 5 || r == 6 || r == 8 || r == 10;
}

inline juce::String getKeyDisplayName (int rootPitchClass, MusicalMode mode)
{
    if (rootPitchClass < 0 || rootPitchClass > 11)
        return "Unknown";
    return getNoteName (rootPitchClass, shouldUseFlatsForKey (rootPitchClass, mode))
         + (mode == MusicalMode::Minor ? "min" : "maj");
}

inline juce::String getStyleName (FlipStyle style)
{
    switch (style)
    {
        case FlipStyle::BoomBap:      return "Boom Bap";
        case FlipStyle::Trap:         return "Trap";
        case FlipStyle::LoFi:         return "Lo-Fi";
        case FlipStyle::House:        return "House";
        case FlipStyle::SoulFlip:     return "Soul Flip";
        case FlipStyle::JazzFlip:     return "Jazz Flip";
        case FlipStyle::RnB:          return "R&B";
        case FlipStyle::Experimental: return "Experimental";
    }
    return "Boom Bap";
}

inline juce::String getChopModeName (ChopMode mode)
{
    switch (mode)
    {
        case ChopMode::Transient:     return "Transient";
        case ChopMode::Grid:          return "Grid";
        case ChopMode::Smart:         return "Smart";
        case ChopMode::MusicalPhrase: return "Phrase";
        case ChopMode::Manual:        return "Manual";
    }
    return "Transient";
}

inline double getGridDivisionBeats (GridDivision div)
{
    switch (div)
    {
        case GridDivision::Quarter:          return 1.0;
        case GridDivision::Eighth:           return 0.5;
        case GridDivision::Sixteenth:        return 0.25;
        case GridDivision::ThirtySecond:     return 0.125;
        case GridDivision::EighthTriplet:    return 1.0 / 3.0;
        case GridDivision::SixteenthTriplet: return 1.0 / 6.0;
    }
    return 0.25;
}

inline juce::String getGridDivisionName (GridDivision div)
{
    switch (div)
    {
        case GridDivision::Quarter:          return "1/4";
        case GridDivision::Eighth:           return "1/8";
        case GridDivision::Sixteenth:        return "1/16";
        case GridDivision::ThirtySecond:     return "1/32";
        case GridDivision::EighthTriplet:    return "1/8T";
        case GridDivision::SixteenthTriplet: return "1/16T";
    }
    return "1/16";
}

inline std::array<int, 7> getScaleIntervals (MusicalMode mode)
{
    if (mode == MusicalMode::Minor)
        return { 0, 2, 3, 5, 7, 8, 10 }; // Natural minor
    return { 0, 2, 4, 5, 7, 9, 11 };     // Major
}

inline int quantizeSemitoneToScale (int semitoneOffset, int rootPitchClass, MusicalMode mode)
{
    const auto intervals = getScaleIntervals (mode);
    const int octave = static_cast<int> (std::floor (static_cast<double> (semitoneOffset) / 12.0));
    const int rel = ((semitoneOffset % 12) + 12) % 12;
    int bestInterval = intervals[0];
    int bestDist = 99;
    for (int iv : intervals)
    {
        const int d = std::min (std::abs (rel - iv), 12 - std::abs (rel - iv));
        if (d < bestDist)
        {
            bestDist = d;
            bestInterval = iv;
        }
    }
    juce::ignoreUnused (rootPitchClass);
    return octave * 12 + bestInterval;
}

} // namespace flipdna
