#include "PresetManager.h"
#include "ParameterLayout.h"

namespace flipdna
{

PresetManager::PresetManager()
{
    presets = {
        { "90s MPC Boom Bap",   FlipStyle::BoomBap,      0.65f, 0.70f, 0.60f, 0.80f, 0.22f, true,  0.28f, 0.14f, true,  false, 0.12f, false, 0.15f, false },
        { "Dark Half-Time Trap",FlipStyle::Trap,         0.72f, 0.75f, 0.51f, 0.85f, 0.08f, true,  0.18f, 0.05f, true,  true,  0.20f, true,  0.18f, true  },
        { "Dusty Lo-Fi Tape",   FlipStyle::LoFi,         0.52f, 0.50f, 0.59f, 0.65f, 0.35f, true,  0.42f, 0.34f, true,  true,  0.24f, false, 0.12f, false },
        { "French Filter House",FlipStyle::House,        0.60f, 0.80f, 0.55f, 0.82f, 0.06f, false, 0.12f, 0.04f, true,  false, 0.14f, true,  0.20f, false },
        { "Golden Soul Chop",   FlipStyle::SoulFlip,     0.68f, 0.64f, 0.57f, 0.76f, 0.20f, true,  0.25f, 0.12f, true,  true,  0.16f, false, 0.14f, false },
        { "Blue Note Jazz Flip",FlipStyle::JazzFlip,     0.78f, 0.76f, 0.65f, 0.78f, 0.30f, true,  0.20f, 0.15f, true,  true,  0.22f, false, 0.15f, false },
        { "Velvet Neo-R&B",     FlipStyle::RnB,          0.58f, 0.55f, 0.56f, 0.70f, 0.24f, true,  0.22f, 0.16f, true,  true,  0.28f, true,  0.16f, true  },
        { "Glitch Lab Exp.",    FlipStyle::Experimental, 0.90f, 0.88f, 0.53f, 0.95f, 0.12f, true,  0.30f, 0.20f, true,  true,  0.25f, true,  0.28f, false }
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
