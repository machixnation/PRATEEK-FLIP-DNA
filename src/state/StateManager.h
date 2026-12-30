#pragma once

#include "../core/SampleData.h"
#include "../core/Slice.h"
#include "../core/Pattern.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace flipdna
{

struct RestoredSessionState
{
    juce::String sampleFilePath;
    bool bpmOverrideActive = false;
    double bpmOverride = 90.0;
    bool keyOverrideActive = false;
    int keyOverrideRoot = 0;
    MusicalMode keyOverrideMode = MusicalMode::Minor;
    uint64_t seed = 429187ULL;
    bool hasSlices = false;
    SliceBank slices;
    bool hasPattern = false;
    FlipPattern pattern;
    bool hasSlotA = false;
    FlipPattern slotA;
    bool hasSlotB = false;
    FlipPattern slotB;
    int activeSlot = 0;
};

class StateManager
{
public:
    static juce::ValueTree serialize (juce::AudioProcessorValueTreeState& apvts,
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
                                      MusicalMode keyOverrideMode);

    static bool deserialize (const juce::ValueTree& root,
                             juce::AudioProcessorValueTreeState& apvts,
                             RestoredSessionState& outState);

private:
    static juce::ValueTree serializePattern (const FlipPattern& pat, const juce::Identifier& tag);
    static bool deserializePattern (const juce::ValueTree& tree, FlipPattern& pat);
};

} // namespace flipdna
