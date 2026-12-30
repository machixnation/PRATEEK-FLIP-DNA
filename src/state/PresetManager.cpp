#include "PresetManager.h"
#include "ParameterLayout.h"

namespace flipdna
{

PresetManager::PresetManager()
{
    presets = {
        { "90s MPC Boom Bap",   FlipStyle::BoomBap,      0.45f, 0.45f, 0.58f, 0.45f, 0.12f, true,  0.22f, 0.05f, true,  false, 0.12f, false, 0.14f, false },
        { "Dark Half-Time Trap",FlipStyle::Trap,         0.48f, 0.42f, 0.50f, 0.52f, 0.04f, true,  0.16f, 0.03f, true,  true,  0.18f, true,  0.16f, true  },
        { "Dusty Lo-Fi Tape",   FlipStyle::LoFi,         0.38f, 0.35f, 0.59f, 0.40f, 0.18f, true,  0.34f, 0.14f, true,  true,  0.20f, false, 0.10f, false },
        { "French Filter House",FlipStyle::House,        0.42f, 0.55f, 0.54f, 0.50f, 0.04f, false, 0.10f, 0.02f, true,  false, 0.12f, true,  0.16f, false },
        { "Golden Soul Chop",   FlipStyle::SoulFlip,     0.45f, 0.42f, 0.57f, 0.45f, 0.10f, true,  0.20f, 0.04f, true,  true,  0.14f, false, 0.12f, false },
        { "Blue Note Jazz Flip",FlipStyle::JazzFlip,     0.52f, 0.48f, 0.63f, 0.48f, 0.16f, true,  0.18f, 0.06f, true,  true,  0.18f, false, 0.12f, false },
        { "Velvet Neo-R&B",     FlipStyle::RnB,          0.40f, 0.36f, 0.55f, 0.42f, 0.10f, true,  0.18f, 0.05f, true,  true,  0.22f, true,  0.14f, true  },
        { "Glitch Lab Exp.",    FlipStyle::Experimental, 0.72f, 0.68f, 0.53f, 0.78f, 0.08f, true,  0.24f, 0.08f, true,  true,  0.22f, true,  0.24f, false }
    };
}

void PresetManager::applyPreset (int index, juce::AudioProcessorValueTreeState& apvts) const
{
    if (index < 0 || index >= static_cast<int> (presets.size()))
        return;

    const auto& p = presets[static_cast<size_t> (index)];
    auto setParam = [&] (const char* id, float rawVal)
    {
        if (auto* param = apvts.getParameter (id))
            param->setValueNotifyingHost (param->convertTo0to1 (rawVal));
    };

    setParam (ParamIDs::style, static_cast<float> (p.style));
    setParam (ParamIDs::variation, p.variation);
    setParam (ParamIDs::complexity, p.complexity);
    setParam (ParamIDs::swing, p.swing);
    setParam (ParamIDs::intensity, p.intensity);
    setParam (ParamIDs::humanize, p.humanize);
    setParam (ParamIDs::halfTime, p.halfTime ? 1.0f : 0.0f);
    setParam (ParamIDs::fxTapeEnable, p.tapeOn ? 1.0f : 0.0f);
    setParam (ParamIDs::fxTapeSat, p.tapeSat);
    setParam (ParamIDs::fxTapeWow, p.tapeWow);
    setParam (ParamIDs::fxCompEnable, p.compOn ? 1.0f : 0.0f);
    setParam (ParamIDs::fxReverbEnable, p.reverbOn ? 1.0f : 0.0f);
    setParam (ParamIDs::fxReverbMix, p.reverbMix);
    setParam (ParamIDs::fxDelayEnable, p.delayOn ? 1.0f : 0.0f);
    setParam (ParamIDs::fxDelayMix, p.delayMix);
}

} // namespace flipdna
