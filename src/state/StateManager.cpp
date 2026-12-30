#include "StateManager.h"

namespace flipdna
{

namespace
{
const juce::Identifier kRootId ("PRATEEK_FLIP_DNA_STATE");
const juce::Identifier kMetaId ("META");
const juce::Identifier kSlicesId ("SLICES");
const juce::Identifier kSliceId ("SLICE");
const juce::Identifier kPatternId ("PATTERN");
const juce::Identifier kSlotAId ("SLOT_A");
const juce::Identifier kSlotBId ("SLOT_B");
const juce::Identifier kEventId ("EVENT");
}

juce::ValueTree StateManager::serializePattern (const FlipPattern& pat, const juce::Identifier& tag)
{
    juce::ValueTree t (tag);
    t.setProperty ("name", pat.name, nullptr);
    t.setProperty ("style", static_cast<int> (pat.style), nullptr);
    t.setProperty ("seed", static_cast<juce::int64> (pat.seed), nullptr);
    t.setProperty ("bpm", pat.bpm, nullptr);
    t.setProperty ("lengthBars", pat.lengthBars, nullptr);
    t.setProperty ("beatsPerBar", pat.beatsPerBar, nullptr);
    t.setProperty ("swing", pat.swingAmount, nullptr);
    t.setProperty ("variation", pat.variationAmount, nullptr);
    t.setProperty ("complexity", pat.complexityAmount, nullptr);
    t.setProperty ("intensity", pat.intensityAmount, nullptr);
    t.setProperty ("humanize", pat.humanizeAmount, nullptr);
    t.setProperty ("halfTime", pat.halfTime, nullptr);
    t.setProperty ("doubleTime", pat.doubleTime, nullptr);

    for (const auto& ev : pat.events)
    {
        juce::ValueTree et (kEventId);
        et.setProperty ("sliceIndex", ev.sliceIndex, nullptr);
        et.setProperty ("midiNote", ev.triggerMidiNote, nullptr);
        et.setProperty ("channel", ev.midiChannel, nullptr);
        et.setProperty ("startBeat", ev.startBeat, nullptr);
        et.setProperty ("durBeats", ev.durationBeats, nullptr);
        et.setProperty ("velocity", ev.velocity, nullptr);
        et.setProperty ("pitchOffset", ev.pitchOffsetSemitones, nullptr);
        et.setProperty ("cutoffMod", ev.filterCutoffMod, nullptr);
        et.setProperty ("panOffset", ev.panOffset, nullptr);
        et.setProperty ("microTiming", ev.microTimingBeats, nullptr);
        et.setProperty ("reverse", ev.reverse, nullptr);
        et.setProperty ("stutter", ev.isStutter, nullptr);
        et.setProperty ("locked", ev.locked, nullptr);
        t.appendChild (et, nullptr);
    }
    return t;
}

bool StateManager::deserializePattern (const juce::ValueTree& t, FlipPattern& pat)
{
    if (! t.isValid())
        return false;

    pat.name = t.getProperty ("name", "Restored Flip").toString();
    pat.style = static_cast<FlipStyle> (static_cast<int> (t.getProperty ("style", 0)));
    pat.seed = static_cast<uint64_t> (static_cast<juce::int64> (t.getProperty ("seed", 429187)));
    pat.bpm = static_cast<double> (t.getProperty ("bpm", 90.0));
    pat.lengthBars = static_cast<int> (t.getProperty ("lengthBars", 4));
    pat.beatsPerBar = static_cast<int> (t.getProperty ("beatsPerBar", 4));
    pat.swingAmount = static_cast<float> (t.getProperty ("swing", 0.58f));
    pat.variationAmount = static_cast<float> (t.getProperty ("variation", 0.65f));
    pat.complexityAmount = static_cast<float> (t.getProperty ("complexity", 0.70f));
    pat.intensityAmount = static_cast<float> (t.getProperty ("intensity", 0.80f));
    pat.humanizeAmount = static_cast<float> (t.getProperty ("humanize", 0.15f));
    pat.halfTime = static_cast<bool> (t.getProperty ("halfTime", false));
    pat.doubleTime = static_cast<bool> (t.getProperty ("doubleTime", false));

    pat.events.clear();
    for (int i = 0; i < t.getNumChildren(); ++i)
    {
        const auto et = t.getChild (i);
        if (! et.hasType (kEventId))
            continue;
        PatternEvent ev;
        ev.sliceIndex = static_cast<int> (et.getProperty ("sliceIndex", 0));
        ev.triggerMidiNote = static_cast<int> (et.getProperty ("midiNote", kBaseMidiNote + ev.sliceIndex));
        ev.midiChannel = static_cast<int> (et.getProperty ("channel", 1));
        ev.startBeat = static_cast<double> (et.getProperty ("startBeat", 0.0));
        ev.durationBeats = static_cast<double> (et.getProperty ("durBeats", 0.5));
        ev.velocity = static_cast<float> (et.getProperty ("velocity", 0.85f));
        ev.pitchOffsetSemitones = static_cast<float> (et.getProperty ("pitchOffset", 0.0f));
        ev.filterCutoffMod = static_cast<float> (et.getProperty ("cutoffMod", 1.0f));
        ev.panOffset = static_cast<float> (et.getProperty ("panOffset", 0.0f));
        ev.microTimingBeats = static_cast<float> (et.getProperty ("microTiming", 0.0f));
        ev.reverse = static_cast<bool> (et.getProperty ("reverse", false));
        ev.isStutter = static_cast<bool> (et.getProperty ("stutter", false));
        ev.locked = static_cast<bool> (et.getProperty ("locked", false));
        pat.events.push_back (ev);
    }
    return true;
}

juce::ValueTree StateManager::serialize (juce::AudioProcessorValueTreeState& apvts,
                                         const SampleData* sample,
                                         const SliceBank* slices,
                                         const FlipPattern* pattern,
                                         const FlipPattern* slotA,
                                         const FlipPattern* slotB,
                                         int activeSlot,
                                         uint64_t seed,
                                         bool bpmOverrideActive,
                                         double bpmOverride,
                                         bool keyOverrideActive,
                                         int keyOverrideRoot,
                                         MusicalMode keyOverrideMode)
{
    juce::ValueTree root (kRootId);
    root.setProperty ("version", 1, nullptr);

    // APVTS state
    root.appendChild (apvts.copyState(), nullptr);

    // Metadata
    juce::ValueTree meta (kMetaId);
    meta.setProperty ("samplePath", sample != nullptr ? sample->sourceFile.getFullPathName() : juce::String(), nullptr);
    meta.setProperty ("seed", static_cast<juce::int64> (seed), nullptr);
    meta.setProperty ("activeSlot", activeSlot, nullptr);
    meta.setProperty ("bpmOverrideActive", bpmOverrideActive, nullptr);
    meta.setProperty ("bpmOverride", bpmOverride, nullptr);
    meta.setProperty ("keyOverrideActive", keyOverrideActive, nullptr);
    meta.setProperty ("keyOverrideRoot", keyOverrideRoot, nullptr);
    meta.setProperty ("keyOverrideMode", static_cast<int> (keyOverrideMode), nullptr);
    root.appendChild (meta, nullptr);

    // Slices
    if (slices != nullptr && ! slices->empty())
    {
        juce::ValueTree st (kSlicesId);
        st.setProperty ("mode", static_cast<int> (slices->mode), nullptr);
        st.setProperty ("gridDivision", static_cast<int> (slices->gridDivision), nullptr);
        for (const auto& s : slices->slices)
        {
            juce::ValueTree item (kSliceId);
            item.setProperty ("id", s.id, nullptr);
            item.setProperty ("start", s.startSample, nullptr);
            item.setProperty ("end", s.endSample, nullptr);
            item.setProperty ("pitch", s.pitchSemitones, nullptr);
            item.setProperty ("gainDb", s.gainDb, nullptr);
            item.setProperty ("pan", s.pan, nullptr);
            item.setProperty ("stretch", s.timeStretchRatio, nullptr);
            item.setProperty ("attackMs", s.attackMs, nullptr);
            item.setProperty ("decayMs", s.decayMs, nullptr);
            item.setProperty ("sustain", s.sustain, nullptr);
            item.setProperty ("releaseMs", s.releaseMs, nullptr);
            item.setProperty ("filterMode", static_cast<int> (s.filterMode), nullptr);
            item.setProperty ("filterCutoff", s.filterCutoffHz, nullptr);
            item.setProperty ("filterReso", s.filterResonance, nullptr);
            item.setProperty ("direction", static_cast<int> (s.direction), nullptr);
            item.setProperty ("reverse", s.reverse, nullptr);
            item.setProperty ("loop", s.loop, nullptr);
            item.setProperty ("midiNote", s.midiNote, nullptr);
            item.setProperty ("muted", s.muted, nullptr);
            item.setProperty ("solo", s.solo, nullptr);
            item.setProperty ("locked", s.locked, nullptr);
            item.setProperty ("chokeGroup", s.chokeGroup, nullptr);
            st.appendChild (item, nullptr);
        }
        root.appendChild (st, nullptr);
    }

    if (pattern != nullptr)
        root.appendChild (serializePattern (*pattern, kPatternId), nullptr);
    if (slotA != nullptr)
        root.appendChild (serializePattern (*slotA, kSlotAId), nullptr);
    if (slotB != nullptr)
        root.appendChild (serializePattern (*slotB, kSlotBId), nullptr);

    return root;
}

bool StateManager::deserialize (const juce::ValueTree& root,
                                juce::AudioProcessorValueTreeState& apvts,
                                RestoredSessionState& outState)
{
    if (! root.isValid() || ! root.hasType (kRootId))
        return false;

    const auto apvtsTree = root.getChildWithName (apvts.state.getType());
    if (apvtsTree.isValid())
        apvts.replaceState (apvtsTree);

    const auto meta = root.getChildWithName (kMetaId);
    if (meta.isValid())
    {
        outState.sampleFilePath = meta.getProperty ("samplePath", "").toString();
        outState.seed = static_cast<uint64_t> (static_cast<juce::int64> (meta.getProperty ("seed", 429187)));
        outState.activeSlot = static_cast<int> (meta.getProperty ("activeSlot", 0));
        outState.bpmOverrideActive = static_cast<bool> (meta.getProperty ("bpmOverrideActive", false));
        outState.bpmOverride = static_cast<double> (meta.getProperty ("bpmOverride", 90.0));
        outState.keyOverrideActive = static_cast<bool> (meta.getProperty ("keyOverrideActive", false));
        outState.keyOverrideRoot = static_cast<int> (meta.getProperty ("keyOverrideRoot", 0));
        outState.keyOverrideMode = static_cast<MusicalMode> (static_cast<int> (meta.getProperty ("keyOverrideMode", 1)));
    }

    const auto st = root.getChildWithName (kSlicesId);
    if (st.isValid() && st.getNumChildren() > 0)
    {
        outState.hasSlices = true;
        outState.slices.mode = static_cast<ChopMode> (static_cast<int> (st.getProperty ("mode", 0)));
        outState.slices.gridDivision = static_cast<GridDivision> (static_cast<int> (st.getProperty ("gridDivision", 2)));
        outState.slices.slices.clear();
        for (int i = 0; i < st.getNumChildren(); ++i)
        {
            const auto item = st.getChild (i);
            if (! item.hasType (kSliceId))
                continue;
            Slice s;
            s.id = static_cast<int> (item.getProperty ("id", i));
            s.startSample = static_cast<int> (item.getProperty ("start", 0));
            s.endSample = static_cast<int> (item.getProperty ("end", 0));
            s.pitchSemitones = static_cast<float> (item.getProperty ("pitch", 0.0f));
            s.gainDb = static_cast<float> (item.getProperty ("gainDb", 0.0f));
            s.pan = static_cast<float> (item.getProperty ("pan", 0.0f));
            s.timeStretchRatio = static_cast<float> (item.getProperty ("stretch", 1.0f));
            s.attackMs = static_cast<float> (item.getProperty ("attackMs", 4.0f));
            s.decayMs = static_cast<float> (item.getProperty ("decayMs", 120.0f));
            s.sustain = static_cast<float> (item.getProperty ("sustain", 1.0f));
            s.releaseMs = static_cast<float> (item.getProperty ("releaseMs", 80.0f));
            s.filterMode = static_cast<FilterMode> (static_cast<int> (item.getProperty ("filterMode", 0)));
            s.filterCutoffHz = static_cast<float> (item.getProperty ("filterCutoff", 18000.0f));
            s.filterResonance = static_cast<float> (item.getProperty ("filterReso", 0.707f));
            s.direction = static_cast<PlaybackDirection> (static_cast<int> (item.getProperty ("direction", 0)));
            s.reverse = static_cast<bool> (item.getProperty ("reverse", false));
            s.loop = static_cast<bool> (item.getProperty ("loop", false));
            s.midiNote = static_cast<int> (item.getProperty ("midiNote", kBaseMidiNote + i));
            s.muted = static_cast<bool> (item.getProperty ("muted", false));
            s.solo = static_cast<bool> (item.getProperty ("solo", false));
            s.locked = static_cast<bool> (item.getProperty ("locked", false));
            s.chokeGroup = static_cast<int> (item.getProperty ("chokeGroup", 1));
            outState.slices.slices.push_back (s);
        }
    }

    if (const auto pt = root.getChildWithName (kPatternId); pt.isValid())
        outState.hasPattern = deserializePattern (pt, outState.pattern);
    if (const auto pa = root.getChildWithName (kSlotAId); pa.isValid())
        outState.hasSlotA = deserializePattern (pa, outState.slotA);
    if (const auto pb = root.getChildWithName (kSlotBId); pb.isValid())
        outState.hasSlotB = deserializePattern (pb, outState.slotB);

    return true;
}

} // namespace flipdna
