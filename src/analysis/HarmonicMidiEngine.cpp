#include "HarmonicMidiEngine.h"
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>

namespace flipdna
{

namespace
{

struct ChordTemplate
{
    ChordQuality quality;
    const char* suffix;
    std::array<float, 12> weights; // Relative to root = 0
};

// Perceptually weighted 12-semitone chord templates
const std::array<ChordTemplate, 11> kChordTemplates {{
    { ChordQuality::Major,    "",      { 1.00f, 0.0f, 0.0f, 0.0f, 0.85f, 0.0f, 0.0f, 0.80f, 0.0f, 0.0f, 0.0f, 0.0f } },
    { ChordQuality::Minor,    "m",     { 1.00f, 0.0f, 0.0f, 0.88f, 0.0f, 0.0f, 0.0f, 0.80f, 0.0f, 0.0f, 0.0f, 0.0f } },
    { ChordQuality::Maj7,     "maj7",  { 1.00f, 0.0f, 0.0f, 0.0f, 0.82f, 0.0f, 0.0f, 0.72f, 0.0f, 0.0f, 0.0f, 0.75f } },
    { ChordQuality::Min7,     "m7",    { 1.00f, 0.0f, 0.0f, 0.85f, 0.0f, 0.0f, 0.0f, 0.72f, 0.0f, 0.0f, 0.75f, 0.0f } },
    { ChordQuality::Dom7,     "7",     { 1.00f, 0.0f, 0.0f, 0.0f, 0.82f, 0.0f, 0.0f, 0.72f, 0.0f, 0.0f, 0.78f, 0.0f } },
    { ChordQuality::Min9,     "m9",    { 1.00f, 0.0f, 0.62f, 0.82f, 0.0f, 0.0f, 0.0f, 0.68f, 0.0f, 0.0f, 0.70f, 0.0f } },
    { ChordQuality::Maj9,     "maj9",  { 1.00f, 0.0f, 0.62f, 0.0f, 0.80f, 0.0f, 0.0f, 0.68f, 0.0f, 0.0f, 0.0f, 0.70f } },
    { ChordQuality::Sus2,     "sus2",  { 1.00f, 0.0f, 0.82f, 0.0f, 0.0f, 0.0f, 0.0f, 0.80f, 0.0f, 0.0f, 0.0f, 0.0f } },
    { ChordQuality::Sus4,     "sus4",  { 1.00f, 0.0f, 0.0f, 0.0f, 0.0f, 0.82f, 0.0f, 0.80f, 0.0f, 0.0f, 0.0f, 0.0f } },
    { ChordQuality::Dim7,     "dim7",  { 1.00f, 0.0f, 0.0f, 0.85f, 0.0f, 0.0f, 0.85f, 0.0f, 0.0f, 0.78f, 0.0f, 0.0f } },
    { ChordQuality::HalfDim7, "m7b5",  { 1.00f, 0.0f, 0.0f, 0.85f, 0.0f, 0.0f, 0.85f, 0.0f, 0.0f, 0.0f, 0.78f, 0.0f } }
}};

std::vector<int> getChordIntervals (ChordQuality q)
{
    switch (q)
    {
        case ChordQuality::Major:    return { 0, 4, 7 };
        case ChordQuality::Minor:    return { 0, 3, 7 };
        case ChordQuality::Maj7:     return { 0, 4, 7, 11 };
        case ChordQuality::Min7:     return { 0, 3, 7, 10 };
        case ChordQuality::Dom7:     return { 0, 4, 7, 10 };
        case ChordQuality::Min9:     return { 0, 3, 7, 10, 14 };
        case ChordQuality::Maj9:     return { 0, 4, 7, 11, 14 };
        case ChordQuality::Sus2:     return { 0, 2, 7 };
        case ChordQuality::Sus4:     return { 0, 5, 7 };
        case ChordQuality::Dim7:     return { 0, 3, 6, 9 };
        case ChordQuality::HalfDim7: return { 0, 3, 6, 10 };
    }
    return { 0, 3, 7 };
}

double midiToFreq (int midi) noexcept
{
    return 440.0 * std::pow (2.0, (static_cast<double> (midi) - 69.0) / 12.0);
}

bool writeMidiFileToDisk (const juce::MidiFile& mf, const juce::File& targetFile)
{
    targetFile.getParentDirectory().createDirectory();
    if (targetFile.existsAsFile())
        targetFile.deleteFile();
    std::unique_ptr<juce::FileOutputStream> stream (targetFile.createOutputStream());
    if (stream == nullptr || ! stream->openedOk())
        return false;
    return mf.writeTo (*stream, 1);
}

} // namespace

juce::String HarmonicMidiEngine::getChordSymbol (int rootPc, ChordQuality quality, bool useFlats)
{
    const int idx = ((rootPc % 12) + 12) % 12;
    for (const auto& t : kChordTemplates)
        if (t.quality == quality)
            return getNoteName (idx, useFlats) + juce::String (t.suffix);
    return getNoteName (idx, useFlats);
}

std::vector<ChordVoicing> HarmonicMidiEngine::transposeChords (const std::vector<ChordVoicing>& chords,
                                                               int semitoneShift,
                                                               bool useFlats)
{
    std::vector<ChordVoicing> out;
    out.reserve (chords.size());
    int prevTop = 67;
    for (const auto& c : chords)
    {
        ChordVoicing tc = c;
        tc.rootPitchClass = ((c.rootPitchClass + semitoneShift) % 12 + 12) % 12;
        tc.symbol = getChordSymbol (tc.rootPitchClass, tc.quality, useFlats);
        tc.midiNotes = buildVoicing (tc.rootPitchClass, tc.quality, prevTop);
        if (! tc.midiNotes.empty())
            prevTop = tc.midiNotes.back();
        out.push_back (std::move (tc));
    }
    return out;
}

std::vector<TranscribedMidiNote> HarmonicMidiEngine::transposeNotes (const std::vector<TranscribedMidiNote>& notes,
                                                                     int semitoneShift)
{
    if (semitoneShift == 0)
        return notes;
    std::vector<TranscribedMidiNote> out = notes;
    for (auto& n : out)
        n.midiNote = std::clamp (n.midiNote + semitoneShift, 24, 108);
    return out;
}

std::vector<int> HarmonicMidiEngine::buildVoicing (int rootPc, ChordQuality quality, int prevTopNote)
{
    const int root = ((rootPc % 12) + 12) % 12;
    const auto intervals = getChordIntervals (quality);

    // Bass root placed cleanly in octave 2/3 (MIDI 36..47 -> C2..B2)
    const int bassNote = 36 + root;

    // Upper voicing centered around MIDI 55..74 (G3..D5) with smooth voice-leading
    std::vector<int> upper;
    const int baseOct = 55; // anchor lower bound
    for (int iv : intervals)
    {
        int note = 48 + root + iv;
        while (note < baseOct) note += 12;
        while (note > prevTopNote + 7 && note - 12 >= 52) note -= 12;
        upper.push_back (note);
    }

    std::sort (upper.begin(), upper.end());
    upper.erase (std::unique (upper.begin(), upper.end()), upper.end());

    // Assemble final chord: bass + upper voicing
    std::vector<int> voicing;
    voicing.reserve (upper.size() + 1);
    voicing.push_back (bassNote);
    for (int n : upper)
    {
        if (n > bassNote + 5)
            voicing.push_back (n);
    }
    return voicing;
}

std::vector<TranscribedMidiNote> HarmonicMidiEngine::transcribeAudio (const SampleData& sample,
                                                                      double bpm,
                                                                      const std::atomic<bool>* cancelFlag) const
{
    std::vector<TranscribedMidiNote> result;
    const int numSamples = sample.getNumSamples();
    const int numChannels = sample.getNumChannels();
    if (numSamples < 2048 || numChannels <= 0 || sample.sampleRate <= 0.0 || sample.analysis.isMostlySilent)
        return result;

    // 4096-pt STFT (~10.7 Hz bin spacing @ 44.1 kHz), 1024 hop (~23 ms time resolution)
    constexpr int kFftOrder = 12;
    constexpr int kFftSize = 1 << kFftOrder;
    constexpr int kHopSize = 1024;
    constexpr int kNumBins = kFftSize / 2 + 1;
    constexpr int kMinMidi = 36; // C2 (65.4 Hz)
    constexpr int kMaxMidi = 84; // C6 (1046.5 Hz)
    constexpr int kNumPitches = kMaxMidi - kMinMidi + 1;
    constexpr int kBassSplitPitchIdx = 52 - kMinMidi; // < E3 is bass register; >= E3 is chord/melody register

    juce::dsp::FFT fft (kFftOrder);
    std::vector<float> window (kFftSize);
    for (int i = 0; i < kFftSize; ++i)
        window[static_cast<size_t> (i)] = 0.5f * (1.0f - std::cos (juce::MathConstants<float>::twoPi * static_cast<float> (i) / static_cast<float> (kFftSize)));

    const double binHz = sample.sampleRate / static_cast<double> (kFftSize);
    const int numFrames = std::min (1200, std::max (1, (numSamples - kFftSize) / kHopSize + 1));

    // Precompute harmonic bin indices (h = 1, 2, 3, 4) for every candidate MIDI note
    std::array<std::array<int, 4>, kNumPitches> pitchBins {};
    for (int p = 0; p < kNumPitches; ++p)
    {
        const double f0 = midiToFreq (kMinMidi + p);
        for (int h = 0; h < 4; ++h)
        {
            const int b = static_cast<int> (std::round ((f0 * static_cast<double> (h + 1)) / binHz));
            pitchBins[static_cast<size_t> (p)][static_cast<size_t> (h)] = (b >= 1 && b < kNumBins - 1) ? b : -1;
        }
    }

    // Two-band register normalization (Bass vs Chords/Melody) so loud 808/bass never masks upper chords!
    std::vector<std::array<float, kNumPitches>> salience (static_cast<size_t> (numFrames));
    std::vector<float> fftBuf (static_cast<size_t> (kFftSize * 2), 0.0f);
    float maxBassSal = 1.0e-6f;
    float maxUpperSal = 1.0e-6f;

    for (int f = 0; f < numFrames; ++f)
    {
        if (cancelFlag != nullptr && (f & 31) == 0 && cancelFlag->load (std::memory_order_relaxed))
            return result;

        const int start = f * kHopSize;
        std::fill (fftBuf.begin(), fftBuf.end(), 0.0f);
        double frameSq = 0.0;
        for (int i = 0; i < kFftSize; ++i)
        {
            float s = 0.0f;
            if (start + i < numSamples)
            {
                for (int ch = 0; ch < numChannels; ++ch)
                    s += sample.buffer.getSample (ch, start + i);
                s /= static_cast<float> (numChannels);
            }
            fftBuf[static_cast<size_t> (i)] = s * window[static_cast<size_t> (i)];
            frameSq += static_cast<double> (s) * static_cast<double> (s);
        }

        auto& frameSal = salience[static_cast<size_t> (f)];
        frameSal.fill (0.0f);
        if (frameSq < 1.0e-4)
            continue;

        fft.performFrequencyOnlyForwardTransform (fftBuf.data());

        // Compute tonality weight (suppress drum-only broadband frames)
        double logSum = 0.0, linSum = 0.0;
        int cnt = 0;
        for (int b = 4; b < kNumBins / 2; ++b)
        {
            const double m = static_cast<double> (fftBuf[static_cast<size_t> (b)]) + 1.0e-7;
            logSum += std::log (m);
            linSum += m;
            ++cnt;
        }
        const double flatness = linSum > 1e-9 ? std::exp (logSum / std::max (1, cnt)) / (linSum / std::max (1, cnt)) : 1.0;
        const float tonality = static_cast<float> (std::clamp (1.0 - flatness * 1.35, 0.08, 1.0));

        // Harmonic salience per pitch (weighted sum of fundamental + 2nd/3rd/4th harmonics)
        static constexpr float kHarmWeights[4] = { 1.00f, 0.50f, 0.25f, 0.14f };
        for (int p = 0; p < kNumPitches; ++p)
        {
            const int b0 = pitchBins[static_cast<size_t> (p)][0];
            if (b0 < 1)
                continue;
            const float fundMag = std::max ({ fftBuf[static_cast<size_t> (b0 - 1)],
                                              fftBuf[static_cast<size_t> (b0)],
                                              fftBuf[static_cast<size_t> (b0 + 1)] });
            if (fundMag < 0.025f)
                continue;

            float sal = 0.0f;
            for (int h = 0; h < 4; ++h)
            {
                const int b = pitchBins[static_cast<size_t> (p)][static_cast<size_t> (h)];
                if (b >= 1 && b < kNumBins - 1)
                {
                    const float localPeak = std::max ({ fftBuf[static_cast<size_t> (b - 1)],
                                                        fftBuf[static_cast<size_t> (b)],
                                                        fftBuf[static_cast<size_t> (b + 1)] });
                    sal += localPeak * kHarmWeights[h];
                }
            }
            // Fundamental presence gating prevents overtones from creating phantom sub-notes
            sal *= tonality * std::clamp (fundMag / (fundMag + 0.25f), 0.15f, 1.0f);
            frameSal[static_cast<size_t> (p)] = sal;
        }

        // Local pitch-axis peak pruning (suppress +/-1 semitone FFT leakage)
        std::array<float, kNumPitches> pruned = frameSal;
        for (int p = 0; p < kNumPitches; ++p)
        {
            const float cur = frameSal[static_cast<size_t> (p)];
            if (cur <= 0.0f) continue;
            if ((p > 0 && frameSal[static_cast<size_t> (p - 1)] > cur)
                || (p + 1 < kNumPitches && frameSal[static_cast<size_t> (p + 1)] > cur))
            {
                pruned[static_cast<size_t> (p)] = 0.0f;
            }
        }
        frameSal = pruned;

        for (int p = 0; p < kNumPitches; ++p)
        {
            if (p < kBassSplitPitchIdx)
                maxBassSal = std::max (maxBassSal, frameSal[static_cast<size_t> (p)]);
            else
                maxUpperSal = std::max (maxUpperSal, frameSal[static_cast<size_t> (p)]);
        }
    }

    // Track up to 1 strong bass voice + up to 4 upper chord/melody voices simultaneously!
    const float onsetThresh = 0.26f;
    const float sustainThresh = 0.15f;
    const double frameSec = static_cast<double> (kHopSize) / sample.sampleRate;
    const double beatsPerSec = std::clamp (bpm, 40.0, 240.0) / 60.0;
    const int minFrames = std::max (2, static_cast<int> (std::round (0.075 / frameSec)));

    struct ActiveTrack
    {
        bool active = false;
        int startFrame = 0;
        float peakSal = 0.0f;
        int quietFrames = 0;
    };
    std::array<ActiveTrack, kNumPitches> tracks {};

    auto getNormSal = [&] (int f, int p) -> float
    {
        const float denom = (p < kBassSplitPitchIdx) ? maxBassSal : maxUpperSal;
        return salience[static_cast<size_t> (f)][static_cast<size_t> (p)] / std::max (1.0e-5f, denom);
    };

    auto closeTrack = [&] (int p, int endFrame)
    {
        auto& tr = tracks[static_cast<size_t> (p)];
        if (! tr.active)
            return;
        const int durFrames = endFrame - tr.startFrame;
        if (durFrames >= minFrames)
        {
            TranscribedMidiNote note;
            note.midiNote = kMinMidi + p;
            note.startBeat = static_cast<double> (tr.startFrame) * frameSec * beatsPerSec;
            note.durationBeats = std::max (0.125, static_cast<double> (durFrames) * frameSec * beatsPerSec);
            const double qStart = std::round (note.startBeat * 4.0) * 0.25;
            note.startBeat = note.startBeat * 0.25 + qStart * 0.75;
            note.velocity = std::clamp (0.44f + 0.54f * tr.peakSal, 0.35f, 0.96f);
            note.confidence = std::clamp (tr.peakSal, 0.2f, 0.98f);
            note.isBass = (p < kBassSplitPitchIdx);
            result.push_back (note);
        }
        tr = {};
    };

    for (int f = 0; f < numFrames; ++f)
    {
        std::array<bool, kNumPitches> topMask {};

        // 1. Pick strongest single bass fundamental (< E3) if bass register has genuine energy
        if (maxBassSal > maxUpperSal * 0.15f)
        {
            int bestBass = -1;
            float bestBassVal = sustainThresh;
            for (int p = 0; p < kBassSplitPitchIdx; ++p)
            {
                const float v = getNormSal (f, p);
                if (v > bestBassVal)
                {
                    bestBassVal = v;
                    bestBass = p;
                }
            }
            if (bestBass >= 0)
                topMask[static_cast<size_t> (bestBass)] = true;
        }

        // 2. Pick top 4 upper-register chord/melody notes (>= E3)
        if (maxUpperSal > maxBassSal * 0.08f)
        {
            std::vector<std::pair<float, int>> upperRanked;
            upperRanked.reserve (static_cast<size_t> (kNumPitches - kBassSplitPitchIdx));
            for (int p = kBassSplitPitchIdx; p < kNumPitches; ++p)
                upperRanked.push_back ({ getNormSal (f, p), p });

            const size_t topK = std::min<size_t> (4, upperRanked.size());
            std::partial_sort (upperRanked.begin(), upperRanked.begin() + static_cast<ptrdiff_t> (topK), upperRanked.end(),
                               [] (const auto& a, const auto& b) { return a.first > b.first; });
            for (size_t k = 0; k < topK; ++k)
            {
                if (upperRanked[k].first >= sustainThresh)
                    topMask[static_cast<size_t> (upperRanked[k].second)] = true;
            }
        }

        for (int p = 0; p < kNumPitches; ++p)
        {
            const float normSal = getNormSal (f, p);
            auto& tr = tracks[static_cast<size_t> (p)];
            if (! tr.active)
            {
                if (topMask[static_cast<size_t> (p)] && normSal >= onsetThresh)
                {
                    tr.active = true;
                    tr.startFrame = f;
                    tr.peakSal = normSal;
                    tr.quietFrames = 0;
                }
            }
            else
            {
                if (normSal >= sustainThresh && topMask[static_cast<size_t> (p)])
                {
                    tr.peakSal = std::max (tr.peakSal, normSal);
                    tr.quietFrames = 0;
                    if (f > tr.startFrame + minFrames && f > 0)
                    {
                        const float prevSal = getNormSal (f - 1, p);
                        if (normSal > prevSal * 1.85f && normSal > 0.35f)
                        {
                            closeTrack (p, f);
                            tr.active = true;
                            tr.startFrame = f;
                            tr.peakSal = normSal;
                        }
                    }
                }
                else
                {
                    ++tr.quietFrames;
                    if (tr.quietFrames >= 2)
                        closeTrack (p, f - 1);
                }
            }
        }
    }

    for (int p = 0; p < kNumPitches; ++p)
        closeTrack (p, numFrames);

    std::sort (result.begin(), result.end(), [] (const TranscribedMidiNote& a, const TranscribedMidiNote& b) {
        if (std::abs (a.startBeat - b.startBeat) > 1e-4)
            return a.startBeat < b.startBeat;
        return a.midiNote < b.midiNote;
    });

    return result;
}

std::vector<ChordVoicing> HarmonicMidiEngine::detectBarChords (const SampleData& sample,
                                                               double bpm,
                                                               const std::atomic<bool>* cancelFlag) const
{
    std::vector<ChordVoicing> chords;
    const int numSamples = sample.getNumSamples();
    const int numChannels = sample.getNumChannels();
    if (numSamples < 2048 || numChannels <= 0 || sample.sampleRate <= 0.0 || sample.analysis.isMostlySilent)
        return chords;

    const double clampedBpm = std::clamp (bpm, 40.0, 240.0);
    const double samplesPerBeat = (60.0 / clampedBpm) * sample.sampleRate;
    const double totalBeats = static_cast<double> (numSamples) / std::max (1.0, samplesPerBeat);

    // Choose chord window: 4 beats (1 bar) for >= 8-beat samples, or 2 beats for shorter loops
    const double windowBeats = (totalBeats >= 7.0) ? 4.0 : 2.0;
    const int numWindows = std::clamp (static_cast<int> (std::round (totalBeats / windowBeats)), 1, 16);

    constexpr int kFftOrder = 12;
    constexpr int kFftSize = 1 << kFftOrder;
    constexpr int kNumBins = kFftSize / 2 + 1;
    juce::dsp::FFT fft (kFftOrder);
    std::vector<float> window (kFftSize);
    for (int i = 0; i < kFftSize; ++i)
        window[static_cast<size_t> (i)] = 0.5f * (1.0f - std::cos (juce::MathConstants<float>::twoPi * static_cast<float> (i) / static_cast<float> (kFftSize)));

    const double binHz = sample.sampleRate / static_cast<double> (kFftSize);
    std::vector<float> fftBuf (static_cast<size_t> (kFftSize * 2), 0.0f);
    int prevTop = 67;

    for (int w = 0; w < numWindows; ++w)
    {
        if (cancelFlag != nullptr && cancelFlag->load (std::memory_order_relaxed))
            return chords;

        const int segStart = static_cast<int> (std::round (static_cast<double> (w) * windowBeats * samplesPerBeat));
        const int segEnd = std::min (numSamples, static_cast<int> (std::round (static_cast<double> (w + 1) * windowBeats * samplesPerBeat)));
        if (segEnd - segStart < 1024)
            break;

        std::array<double, 12> chroma {};
        std::array<double, 12> bassChroma {};

        const int hop = std::max (1024, (segEnd - segStart) / 10);
        for (int pos = segStart; pos + kFftSize <= segEnd; pos += hop)
        {
            std::fill (fftBuf.begin(), fftBuf.end(), 0.0f);
            for (int i = 0; i < kFftSize; ++i)
            {
                float s = 0.0f;
                for (int ch = 0; ch < numChannels; ++ch)
                    s += sample.buffer.getSample (ch, pos + i);
                fftBuf[static_cast<size_t> (i)] = (s / static_cast<float> (numChannels)) * window[static_cast<size_t> (i)];
            }
            fft.performFrequencyOnlyForwardTransform (fftBuf.data());

            for (int b = 2; b < kNumBins - 1; ++b)
            {
                const double freq = static_cast<double> (b) * binHz;
                if (freq < 55.0 || freq > 2600.0)
                    continue;
                const float m = fftBuf[static_cast<size_t> (b)];
                if (m < fftBuf[static_cast<size_t> (b - 1)] || m < fftBuf[static_cast<size_t> (b + 1)])
                    continue;
                const double midi = 69.0 + 12.0 * std::log2 (freq / 440.0);
                const int pc = ((static_cast<int> (std::round (midi)) % 12) + 12) % 12;
                const double e = static_cast<double> (m) * static_cast<double> (m);
                chroma[static_cast<size_t> (pc)] += e;
                if (freq < 210.0)
                    bassChroma[static_cast<size_t> (pc)] += e;
            }
        }

        double maxC = 0.0, maxB = 0.0;
        for (int i = 0; i < 12; ++i)
        {
            maxC = std::max (maxC, chroma[static_cast<size_t> (i)]);
            maxB = std::max (maxB, bassChroma[static_cast<size_t> (i)]);
        }

        if (maxC < 1.0e-6)
            continue;

        for (int i = 0; i < 12; ++i)
        {
            chroma[static_cast<size_t> (i)] /= maxC;
            if (maxB > 1.0e-6)
                bassChroma[static_cast<size_t> (i)] /= maxB;
        }

        // Match against all 12 roots x 11 chord qualities with bass-root reinforcement
        double bestScore = -1.0;
        double secondScore = -1.0;
        int bestRoot = 0;
        ChordQuality bestQual = ChordQuality::Minor;

        for (int root = 0; root < 12; ++root)
        {
            for (const auto& tmpl : kChordTemplates)
            {
                double dot = 0.0, normC = 0.0, normT = 0.0;
                for (int i = 0; i < 12; ++i)
                {
                    const double cVal = chroma[static_cast<size_t> ((root + i) % 12)];
                    const double tVal = static_cast<double> (tmpl.weights[static_cast<size_t> (i)]);
                    dot += cVal * tVal;
                    normC += cVal * cVal;
                    normT += tVal * tVal;
                }
                double cosSim = (normC > 1e-9 && normT > 1e-9) ? (dot / std::sqrt (normC * normT)) : 0.0;
                // Reward root present in bass register (resolves Cm7 vs Eb6 ambiguity!)
                cosSim += 0.22 * bassChroma[static_cast<size_t> (root)];
                // Slight parsimony preference for clean triads/7ths over overly exotic matches on ties
                if (tmpl.quality == ChordQuality::Major || tmpl.quality == ChordQuality::Minor
                    || tmpl.quality == ChordQuality::Min7 || tmpl.quality == ChordQuality::Maj7
                    || tmpl.quality == ChordQuality::Dom7 || tmpl.quality == ChordQuality::Min9)
                {
                    cosSim += 0.025;
                }

                if (cosSim > bestScore)
                {
                    secondScore = bestScore;
                    bestScore = cosSim;
                    bestRoot = root;
                    bestQual = tmpl.quality;
                }
                else if (cosSim > secondScore)
                {
                    secondScore = cosSim;
                }
            }
        }

        ChordVoicing cv;
        cv.rootPitchClass = bestRoot;
        cv.quality = bestQual;
        const bool useFlats = shouldUseFlatsForKey (sample.analysis.detectedKeyRoot, sample.analysis.detectedMode);
        cv.symbol = getChordSymbol (bestRoot, bestQual, useFlats);
        cv.startBeat = static_cast<double> (w) * windowBeats;
        cv.durationBeats = windowBeats;
        cv.confidence = static_cast<float> (std::clamp (0.45 * bestScore + 1.5 * std::max (0.0, bestScore - secondScore), 0.10, 0.96));
        cv.midiNotes = buildVoicing (bestRoot, bestQual, prevTop);
        if (! cv.midiNotes.empty())
            prevTop = cv.midiNotes.back();
        chords.push_back (std::move (cv));
    }

    return chords;
}

std::vector<SuggestedProgression> HarmonicMidiEngine::generateSuggestions (int keyRoot,
                                                                           MusicalMode mode,
                                                                           FlipStyle style,
                                                                           const std::vector<ChordVoicing>& detectedChords,
                                                                           double totalBeats) const
{
    const int root = ((keyRoot % 12) + 12) % 12;
    const bool useFlats = shouldUseFlatsForKey (root, mode);
    const double barBeats = std::max (2.0, totalBeats / 4.0);
    std::vector<SuggestedProgression> list;

    auto makeProg = [&] (const juce::String& name,
                         const juce::String& mood,
                         const std::array<std::pair<int, ChordQuality>, 4>& steps) -> SuggestedProgression
    {
        SuggestedProgression prog;
        prog.name = name;
        prog.moodTag = mood;
        prog.keyRoot = root;
        prog.mode = mode;
        int prevTop = 67;
        for (int i = 0; i < 4; ++i)
        {
            ChordVoicing cv;
            cv.rootPitchClass = (root + steps[static_cast<size_t> (i)].first + 12) % 12;
            cv.quality = steps[static_cast<size_t> (i)].second;
            cv.symbol = getChordSymbol (cv.rootPitchClass, cv.quality, useFlats);
            cv.startBeat = static_cast<double> (i) * barBeats;
            cv.durationBeats = barBeats;
            cv.confidence = 0.90f;
            cv.midiNotes = buildVoicing (cv.rootPitchClass, cv.quality, prevTop);
            if (! cv.midiNotes.empty())
                prevTop = cv.midiNotes.back();
            prog.chords.push_back (std::move (cv));
        }
        return prog;
    };

    // 1. Sample-Matched Harmonization (uses detected chords if present, else core diatonic)
    if (! detectedChords.empty())
    {
        SuggestedProgression match;
        match.name = "Sample Harmony Match";
        match.moodTag = "Detected Chords";
        match.keyRoot = root;
        match.mode = mode;
        match.chords = detectedChords;
        list.push_back (std::move (match));
    }
    else if (mode == MusicalMode::Minor)
    {
        list.push_back (makeProg ("Classic Minor Core", "i - iv - VI - V",
            {{ { 0, ChordQuality::Min7 }, { 5, ChordQuality::Min7 }, { 8, ChordQuality::Maj7 }, { 7, ChordQuality::Dom7 } }}));
    }
    else
    {
        list.push_back (makeProg ("Classic Major Core", "I - V - vi - IV",
            {{ { 0, ChordQuality::Maj7 }, { 7, ChordQuality::Major }, { 9, ChordQuality::Min7 }, { 5, ChordQuality::Maj7 } }}));
    }

    // 2. Soul / Boom Bap / R&B Lush 9ths
    if (mode == MusicalMode::Minor)
    {
        list.push_back (makeProg ("Soul & Neo-Soul 9ths", "im9 - iv9 - bVImaj9 - V7",
            {{ { 0, ChordQuality::Min9 }, { 5, ChordQuality::Min9 }, { 8, ChordQuality::Maj9 }, { 7, ChordQuality::Dom7 } }}));
    }
    else
    {
        list.push_back (makeProg ("Soul & Neo-Soul 9ths", "Imaj9 - vi9 - ii9 - V7",
            {{ { 0, ChordQuality::Maj9 }, { 9, ChordQuality::Min9 }, { 2, ChordQuality::Min9 }, { 7, ChordQuality::Dom7 } }}));
    }

    // 3. Dark Trap / Modern Minor Tension (or Uplifting House/Pop if Major)
    if (mode == MusicalMode::Minor || style == FlipStyle::Trap || style == FlipStyle::Experimental)
    {
        list.push_back (makeProg ("Dark Trap & Moody", "i - bVI - bVII - v7",
            {{ { 0, ChordQuality::Minor }, { 8, ChordQuality::Maj7 }, { 10, ChordQuality::Sus2 }, { 7, ChordQuality::Min7 } }}));
    }
    else
    {
        list.push_back (makeProg ("House / Dance Lift", "Imaj7 - iii7 - IVmaj9 - Vsus4",
            {{ { 0, ChordQuality::Maj7 }, { 4, ChordQuality::Min7 }, { 5, ChordQuality::Maj9 }, { 7, ChordQuality::Sus4 } }}));
    }

    // 4. Jazz / Lo-Fi 2-5-1 Turnaround
    if (mode == MusicalMode::Minor)
    {
        list.push_back (makeProg ("Jazz & Lo-Fi ii-V-i", "ii7b5 - V7 - im9 - bVImaj7",
            {{ { 2, ChordQuality::HalfDim7 }, { 7, ChordQuality::Dom7 }, { 0, ChordQuality::Min9 }, { 8, ChordQuality::Maj7 } }}));
    }
    else
    {
        list.push_back (makeProg ("Jazz & Lo-Fi ii-V-I", "ii9 - V7 - Imaj9 - vi9",
            {{ { 2, ChordQuality::Min9 }, { 7, ChordQuality::Dom7 }, { 0, ChordQuality::Maj9 }, { 9, ChordQuality::Min9 } }}));
    }

    return list;
}

HarmonicAnalysisOutput HarmonicMidiEngine::analyze (const SampleData& sample,
                                                    double bpm,
                                                    int targetKeyRoot,
                                                    MusicalMode targetMode,
                                                    FlipStyle style,
                                                    const std::atomic<bool>* cancelFlag) const
{
    HarmonicAnalysisOutput out;
    out.bpmUsed = std::clamp (bpm > 20.0 ? bpm : sample.analysis.detectedBpm, 40.0, 240.0);
    out.keyRootUsed = ((targetKeyRoot % 12) + 12) % 12;
    out.modeUsed = targetMode;

    if (sample.isEmpty() || sample.analysis.isMostlySilent)
    {
        out.suggestions = generateSuggestions (out.keyRootUsed, out.modeUsed, style, {}, 16.0);
        out.valid = true;
        return out;
    }

    out.transcribedNotes = transcribeAudio (sample, out.bpmUsed, cancelFlag);
    if (cancelFlag != nullptr && cancelFlag->load (std::memory_order_relaxed))
        return out;

    out.detectedChords = detectBarChords (sample, out.bpmUsed, cancelFlag);
    if (cancelFlag != nullptr && cancelFlag->load (std::memory_order_relaxed))
        return out;

    const double totalBeats = std::max (8.0, (sample.getDurationSeconds() * out.bpmUsed) / 60.0);
    out.suggestions = generateSuggestions (out.keyRootUsed, out.modeUsed, style, out.detectedChords, totalBeats);
    out.valid = true;
    return out;
}

juce::MidiFile HarmonicMidiEngine::buildTranscribedMidiFile (const std::vector<TranscribedMidiNote>& notes,
                                                             double bpm,
                                                             const juce::String& trackName)
{
    constexpr int kTpq = 960;
    juce::MidiFile mf;
    mf.setTicksPerQuarterNote (kTpq);

    juce::MidiMessageSequence track;
    const double clampedBpm = std::clamp (bpm, 40.0, 240.0);
    track.addEvent (juce::MidiMessage::tempoMetaEvent (static_cast<int> (std::round (60000000.0 / clampedBpm))), 0.0);
    track.addEvent (juce::MidiMessage::timeSignatureMetaEvent (4, 4), 0.0);
    track.addEvent (juce::MidiMessage::textMetaEvent (3, "PRATEEK FLIP DNA - " + trackName), 0.0);

    double maxTick = 16.0 * kTpq;
    for (const auto& n : notes)
    {
        const int noteNum = std::clamp (n.midiNote, 0, 127);
        const float vel = std::clamp (n.velocity, 0.1f, 1.0f);
        const double t0 = std::max (0.0, n.startBeat * static_cast<double> (kTpq));
        const double t1 = std::max (t0 + 40.0, (n.startBeat + std::max (0.08, n.durationBeats)) * static_cast<double> (kTpq));
        track.addEvent (juce::MidiMessage::noteOn (1, noteNum, vel), t0);
        track.addEvent (juce::MidiMessage::noteOff (1, noteNum, 0.0f), t1);
        maxTick = std::max (maxTick, t1);
    }

    track.addEvent (juce::MidiMessage::endOfTrack(), maxTick + 240.0);
    track.updateMatchedPairs();
    mf.addTrack (track);
    return mf;
}

juce::MidiFile HarmonicMidiEngine::buildChordProgressionMidiFile (const SuggestedProgression& progression,
                                                                  double bpm)
{
    constexpr int kTpq = 960;
    juce::MidiFile mf;
    mf.setTicksPerQuarterNote (kTpq);

    juce::MidiMessageSequence track;
    const double clampedBpm = std::clamp (bpm, 40.0, 240.0);
    track.addEvent (juce::MidiMessage::tempoMetaEvent (static_cast<int> (std::round (60000000.0 / clampedBpm))), 0.0);
    track.addEvent (juce::MidiMessage::timeSignatureMetaEvent (4, 4), 0.0);
    track.addEvent (juce::MidiMessage::textMetaEvent (3, "PRATEEK FLIP DNA Chords - " + progression.name), 0.0);

    double maxTick = 16.0 * kTpq;
    for (const auto& ch : progression.chords)
    {
        const double t0 = std::max (0.0, ch.startBeat * static_cast<double> (kTpq));
        const double t1 = std::max (t0 + 120.0, (ch.startBeat + std::max (0.5, ch.durationBeats) - 0.04) * static_cast<double> (kTpq));
        track.addEvent (juce::MidiMessage::textMetaEvent (1, ch.symbol), t0);

        for (size_t i = 0; i < ch.midiNotes.size(); ++i)
        {
            const int note = std::clamp (ch.midiNotes[i], 0, 127);
            // Gentle human strum spread (+10 ticks per voice) & warm velocity balance
            const double strumOffset = static_cast<double> (i) * 10.0;
            const float vel = (i == 0) ? 0.86f : 0.76f;
            track.addEvent (juce::MidiMessage::noteOn (1, note, vel), t0 + strumOffset);
            track.addEvent (juce::MidiMessage::noteOff (1, note, 0.0f), t1);
        }
        maxTick = std::max (maxTick, t1);
    }

    track.addEvent (juce::MidiMessage::endOfTrack(), maxTick + 240.0);
    track.updateMatchedPairs();
    mf.addTrack (track);
    return mf;
}

bool HarmonicMidiEngine::exportTranscribedMidi (const std::vector<TranscribedMidiNote>& notes,
                                                double bpm,
                                                const juce::File& targetFile,
                                                const juce::String& trackName)
{
    return writeMidiFileToDisk (buildTranscribedMidiFile (notes, bpm, trackName), targetFile);
}

bool HarmonicMidiEngine::exportChordProgressionMidi (const SuggestedProgression& progression,
                                                     double bpm,
                                                     const juce::File& targetFile)
{
    return writeMidiFileToDisk (buildChordProgressionMidiFile (progression, bpm), targetFile);
}

} // namespace flipdna
