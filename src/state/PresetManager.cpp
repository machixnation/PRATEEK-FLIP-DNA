#include "PresetManager.h"
#include "ParameterLayout.h"

namespace flipdna
{

PresetManager::PresetManager()
{
    presets = {
        { "J Dilla - MPC 3000 Donuts",      FlipStyle::BoomBap,      0.44f, 0.45f, 0.61f, 0.42f, 0.16f, true,  0.26f, 0.08f, true,  false, 0.10f, false, 0.12f, false },
        { "DJ Premier - NYC Chop & Stab",   FlipStyle::BoomBap,      0.42f, 0.62f, 0.57f, 0.46f, 0.08f, true,  0.22f, 0.03f, true,  false, 0.08f, false, 0.10f, false },
        { "No I.D. - 4:44 Soul Narrative",  FlipStyle::SoulFlip,     0.42f, 0.35f, 0.57f, 0.40f, 0.12f, true,  0.20f, 0.04f, true,  true,  0.16f, false, 0.12f, false },
        { "Dr. Dre - West Coast Bounce",    FlipStyle::BoomBap,      0.40f, 0.48f, 0.54f, 0.42f, 0.05f, true,  0.14f, 0.02f, true,  false, 0.10f, false, 0.10f, false },
        { "Metro Boomin - Dark Trap",       FlipStyle::Trap,         0.48f, 0.42f, 0.50f, 0.58f, 0.04f, true,  0.16f, 0.03f, true,  true,  0.22f, true,  0.18f, true  },
        { "Nujabes / Knxwledge - Lo-Fi",    FlipStyle::LoFi,         0.38f, 0.35f, 0.62f, 0.40f, 0.18f, true,  0.34f, 0.14f, true,  true,  0.20f, false, 0.10f, false },
        { "French Touch - Filter House",    FlipStyle::House,        0.42f, 0.55f, 0.55f, 0.50f, 0.04f, false, 0.10f, 0.02f, true,  false, 0.12f, true,  0.16f, false },
        { "Madlib - Blue Note Jazz Flip",   FlipStyle::JazzFlip,     0.50f, 0.48f, 0.65f, 0.46f, 0.16f, true,  0.18f, 0.06f, true,  true,  0.18f, false, 0.12f, false },
        { "40 / Drake - Velvet Neo-R&B",    FlipStyle::RnB,          0.40f, 0.36f, 0.56f, 0.42f, 0.10f, true,  0.18f, 0.05f, true,  true,  0.24f, true,  0.14f, true  },
        { "Glitch Lab - Experimental",      FlipStyle::Experimental, 0.72f, 0.68f, 0.53f, 0.78f, 0.08f, true,  0.24f, 0.08f, true,  true,  0.22f, true,  0.24f, false }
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
