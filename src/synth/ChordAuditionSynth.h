#pragma once

#include "../analysis/HarmonicMidiEngine.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include <mutex>
#include <vector>

namespace flipdna
{

// Lightweight, zero-allocation real-time Rhodes/EP audition synthesizer for previewing
// individual chords, full suggested progressions, and transcribed Sample MIDI notes.
class ChordAuditionSynth
{
public:
    ChordAuditionSynth() = default;

    void prepare (double sampleRate);
    void reset();

    // Thread-safe triggers callable from UI thread (never blocks audio thread)
    void playChord (const std::vector<int>& midiNotes, float durationSeconds = 1.4f);
    void playProgression (const SuggestedProgression& prog, double bpm);
    void playTranscribedNotes (const std::vector<TranscribedMidiNote>& notes, double bpm);
    void stop();

    bool isPlaying() const noexcept { return activePlaying.load (std::memory_order_relaxed); }

    // Adds audition audio into stereo buffer (lock-free, zero allocations).
    void renderBlock (juce::AudioBuffer<float>& buffer);

private:
    struct ScheduledNote
    {
        int startSample = 0;
        int endSample = 0;
        int midiNote = 60;
        float velocity = 0.78f;
    };

    struct SequenceSnapshot
    {
        std::vector<ScheduledNote> notes;
        int totalSamples = 0;
        uint64_t id = 0;
    };

    struct EpVoice
    {
        bool active = false;
        int midiNote = 60;
        double phase = 0.0;
        double phaseInc = 0.0;
        double timeSec = 0.0;
        float velocity = 0.8f;
        float panL = 0.707f;
        float panR = 0.707f;
        int remainingSamples = 0;
        bool releasing = false;
        float env = 0.0f;
    };

    void publishSequence (std::shared_ptr<const SequenceSnapshot> seq);
    void triggerVoice (int midiNote, float velocity, int durationSamples);

    double sampleRate = 44100.0;
    static constexpr int kMaxEpVoices = 16;
    std::array<EpVoice, kMaxEpVoices> voices {};

    // Wait-free 8-slot snapshot ring for sequence publication
    static constexpr uint32_t kSlots = 8;
    std::array<std::shared_ptr<const SequenceSnapshot>, kSlots> seqSlots;
    std::atomic<uint32_t> seqIndex { 0 };
    std::atomic<uint64_t> nextSeqId { 1 };
    mutable std::mutex writeMutex;

    uint64_t audioSeqId = 0;
    int playCursorSample = 0;
    size_t noteCursor = 0;
    std::atomic<bool> activePlaying { false };
};

} // namespace flipdna
