#include "ChordAuditionSynth.h"
#include <algorithm>
#include <cmath>

namespace flipdna
{

void ChordAuditionSynth::prepare (double sr)
{
    sampleRate = sr > 0.0 ? sr : 44100.0;
    reset();
}

void ChordAuditionSynth::reset()
{
    for (auto& v : voices)
        v = {};
    playCursorSample = 0;
    noteCursor = 0;
    activePlaying.store (false, std::memory_order_relaxed);
}

void ChordAuditionSynth::publishSequence (std::shared_ptr<const SequenceSnapshot> seq)
{
    std::lock_guard<std::mutex> lock (writeMutex);
    const uint32_t next = (seqIndex.load (std::memory_order_relaxed) + 1u) % kSlots;
    seqSlots[next] = std::move (seq);
    seqIndex.store (next, std::memory_order_release);
}

void ChordAuditionSynth::playChord (const std::vector<int>& midiNotes, float durationSeconds)
{
    auto seq = std::make_shared<SequenceSnapshot>();
    seq->id = ++nextSeqId;
    const int durSmps = std::max (2048, static_cast<int> (std::round (durationSeconds * sampleRate)));
    const int strumSmps = static_cast<int> (0.014 * sampleRate);

    for (size_t i = 0; i < midiNotes.size(); ++i)
    {
        ScheduledNote n;
        n.startSample = static_cast<int> (i) * strumSmps;
        n.endSample = n.startSample + durSmps;
        n.midiNote = std::clamp (midiNotes[i], 24, 108);
        n.velocity = (i == 0) ? 0.84f : 0.72f;
        seq->notes.push_back (n);
    }
    seq->totalSamples = durSmps + static_cast<int> (midiNotes.size()) * strumSmps + static_cast<int> (0.4 * sampleRate);
    publishSequence (std::move (seq));
}

void ChordAuditionSynth::playProgression (const SuggestedProgression& prog, double bpm)
{
    auto seq = std::make_shared<SequenceSnapshot>();
    seq->id = ++nextSeqId;
    const double spb = (60.0 / std::clamp (bpm, 40.0, 240.0)) * sampleRate;
    const int strumSmps = static_cast<int> (0.012 * sampleRate);

    int maxEnd = 0;
    for (const auto& ch : prog.chords)
    {
        const int baseStart = std::max (0, static_cast<int> (std::round (ch.startBeat * spb)));
        const int durSmps = std::max (2048, static_cast<int> (std::round ((ch.durationBeats - 0.08) * spb)));
        for (size_t i = 0; i < ch.midiNotes.size(); ++i)
        {
            ScheduledNote n;
            n.startSample = baseStart + static_cast<int> (i) * strumSmps;
            n.endSample = baseStart + durSmps;
            n.midiNote = std::clamp (ch.midiNotes[i], 24, 108);
            n.velocity = (i == 0) ? 0.82f : 0.68f;
            maxEnd = std::max (maxEnd, n.endSample);
            seq->notes.push_back (n);
        }
    }
    std::sort (seq->notes.begin(), seq->notes.end(), [] (const ScheduledNote& a, const ScheduledNote& b) {
        return a.startSample < b.startSample;
    });
    seq->totalSamples = maxEnd + static_cast<int> (0.5 * sampleRate);
    publishSequence (std::move (seq));
}

void ChordAuditionSynth::playTranscribedNotes (const std::vector<TranscribedMidiNote>& notes, double bpm)
{
    auto seq = std::make_shared<SequenceSnapshot>();
    seq->id = ++nextSeqId;
    const double spb = (60.0 / std::clamp (bpm, 40.0, 240.0)) * sampleRate;

    int maxEnd = 0;
    for (const auto& tn : notes)
    {
        ScheduledNote n;
        n.startSample = std::max (0, static_cast<int> (std::round (tn.startBeat * spb)));
        n.endSample = n.startSample + std::max (1024, static_cast<int> (std::round (tn.durationBeats * spb)));
        n.midiNote = std::clamp (tn.midiNote, 24, 108);
        n.velocity = std::clamp (tn.velocity, 0.25f, 0.95f);
        maxEnd = std::max (maxEnd, n.endSample);
        seq->notes.push_back (n);
    }
    std::sort (seq->notes.begin(), seq->notes.end(), [] (const ScheduledNote& a, const ScheduledNote& b) {
        return a.startSample < b.startSample;
    });
    seq->totalSamples = maxEnd + static_cast<int> (0.5 * sampleRate);
    publishSequence (std::move (seq));
}

void ChordAuditionSynth::stop()
{
    auto empty = std::make_shared<SequenceSnapshot>();
    empty->id = ++nextSeqId;
    empty->totalSamples = 0;
    publishSequence (std::move (empty));
}

void ChordAuditionSynth::triggerVoice (int midiNote, float velocity, int durationSamples)
{
    EpVoice* slot = nullptr;
    for (auto& v : voices)
    {
        if (! v.active)
        {
            slot = &v;
            break;
        }
    }
    if (slot == nullptr)
        slot = &voices[0];

    const double freq = 440.0 * std::pow (2.0, (static_cast<double> (midiNote) - 69.0) / 12.0);
    slot->active = true;
    slot->midiNote = midiNote;
    slot->phase = 0.0;
    slot->phaseInc = juce::MathConstants<double>::twoPi * freq / std::max (1.0, sampleRate);
    slot->timeSec = 0.0;
    slot->velocity = velocity;
    slot->remainingSamples = std::max (512, durationSamples);
    slot->releasing = false;
    slot->env = 0.0f;

    // Subtle piano stereo spread (lower notes slightly left, upper notes slightly right)
    const float pan = std::clamp ((static_cast<float> (midiNote) - 60.0f) / 36.0f, -0.5f, 0.5f);
    const float angle = (pan + 1.0f) * 0.25f * juce::MathConstants<float>::pi;
    slot->panL = std::cos (angle);
    slot->panR = std::sin (angle);
}

void ChordAuditionSynth::renderBlock (juce::AudioBuffer<float>& buffer)
{
    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0 || buffer.getNumChannels() <= 0)
        return;

    const auto* seq = seqSlots[seqIndex.load (std::memory_order_acquire)].get();
    if (seq != nullptr && seq->id != audioSeqId)
    {
        audioSeqId = seq->id;
        playCursorSample = 0;
        noteCursor = 0;
        for (auto& v : voices)
            v.releasing = true;
        if (seq->notes.empty())
            activePlaying.store (false, std::memory_order_relaxed);
    }

    const bool hasSeq = (seq != nullptr && ! seq->notes.empty() && playCursorSample < seq->totalSamples);
    bool anyVoiceActive = false;
    for (const auto& v : voices)
        if (v.active) { anyVoiceActive = true; break; }

    if (! hasSeq && ! anyVoiceActive)
    {
        activePlaying.store (false, std::memory_order_relaxed);
        return;
    }

    activePlaying.store (true, std::memory_order_relaxed);

    auto* outL = buffer.getWritePointer (0);
    auto* outR = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : outL;
    const double dt = 1.0 / std::max (1.0, sampleRate);
    const float attStep = static_cast<float> (dt / 0.008); // 8 ms smooth attack
    const float relMult = std::exp (-1.0f / static_cast<float> (0.14 * sampleRate));

    for (int i = 0; i < numSamples; ++i)
    {
        if (hasSeq)
        {
            while (noteCursor < seq->notes.size() && seq->notes[noteCursor].startSample <= playCursorSample)
            {
                const auto& sn = seq->notes[noteCursor];
                triggerVoice (sn.midiNote, sn.velocity, std::max (512, sn.endSample - sn.startSample));
                ++noteCursor;
            }
            ++playCursorSample;
        }

        float mixL = 0.0f;
        float mixR = 0.0f;
        for (auto& v : voices)
        {
            if (! v.active)
                continue;

            if (! v.releasing)
            {
                v.env = std::min (1.0f, v.env + attStep);
                if (--v.remainingSamples <= 0)
                    v.releasing = true;
            }
            else
            {
                v.env *= relMult;
                if (v.env < 1.0e-4f)
                {
                    v.active = false;
                    continue;
                }
            }

            // Warm Rhodes electric piano timbre (fundamental + gentle 2nd harmonic + soft bell tine)
            const double decay = std::exp (-v.timeSec * 1.15);
            const double tine = std::exp (-v.timeSec * 12.0);
            const float sig = static_cast<float> (
                (0.75 * std::sin (v.phase)
                 + 0.18 * std::sin (2.0 * v.phase) * std::exp (-v.timeSec * 2.5)
                 + 0.12 * std::sin (4.0 * v.phase) * tine) * decay) * v.env * v.velocity * 0.22f;

            mixL += sig * v.panL;
            mixR += sig * v.panR;
            v.phase += v.phaseInc;
            if (v.phase > juce::MathConstants<double>::twoPi)
                v.phase -= juce::MathConstants<double>::twoPi;
            v.timeSec += dt;
        }

        outL[i] += mixL;
        if (buffer.getNumChannels() > 1)
            outR[i] += mixR;
    }
}

} // namespace flipdna
