#pragma once

#include "../core/Types.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <vector>

namespace flipdna
{

struct FactoryPreset
{
    juce::String name;
    FlipStyle style;
    float variation;
    float complexity;
    float swing;
    float intensity;
    float humanize;
    bool tapeOn;
    float tapeSat;
    float tapeWow;
    bool compOn;
    bool reverbOn;
    float reverbMix;
    bool delayOn;
    float delayMix;
    bool halfTime;
};

class PresetManager
{
public:
    PresetManager();

    const std::vector<FactoryPreset>& getFactoryPresets() const noexcept { return presets; }
    void applyPreset (int index, juce::AudioProcessorValueTreeState& apvts) const;

private:
    std::vector<FactoryPreset> presets;
};

} // namespace flipdna
