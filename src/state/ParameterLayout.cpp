#include "ParameterLayout.h"

namespace flipdna
{

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    using APF = juce::AudioParameterFloat;
    using API = juce::AudioParameterInt;
    using APB = juce::AudioParameterBool;
    using APC = juce::AudioParameterChoice;

    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // Core Flip (musical, human MPC sweet-spot defaults!)
    layout.add (std::make_unique<APC> (ParamIDs::style, "Flip Style",
        juce::StringArray { "Boom Bap", "Trap", "Lo-Fi", "House", "Soul Flip", "Jazz Flip", "R&B", "Experimental" }, 0));
    layout.add (std::make_unique<APF> (ParamIDs::variation, "Variation", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.45f));
    layout.add (std::make_unique<APF> (ParamIDs::complexity, "Complexity", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.42f));
    layout.add (std::make_unique<APF> (ParamIDs::swing, "Swing", juce::NormalisableRange<float> (0.50f, 0.74f, 0.005f), 0.56f));
    layout.add (std::make_unique<APF> (ParamIDs::intensity, "Intensity", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.45f));
    layout.add (std::make_unique<APF> (ParamIDs::humanize, "Humanize", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.10f));
    layout.add (std::make_unique<APB> (ParamIDs::halfTime, "Half-Time", false));
    layout.add (std::make_unique<APB> (ParamIDs::doubleTime, "Double-Time", false));
    layout.add (std::make_unique<APB> (ParamIDs::lockRhythm, "Lock Rhythm", false));
    layout.add (std::make_unique<APB> (ParamIDs::lockMelody, "Lock Melody", false));
    layout.add (std::make_unique<APB> (ParamIDs::originalAudition, "Original / Flipped", false));
    layout.add (std::make_unique<APB> (ParamIDs::autoFade, "Auto Fade", true));

    // Chopping & Key/Pitch (Smart beat-locked 1/4 chops across 16 MPC pads by default!)
    layout.add (std::make_unique<APC> (ParamIDs::chopMode, "Chop Mode",
        juce::StringArray { "Transient", "Grid", "Smart", "Phrase", "Manual" }, 2));
    layout.add (std::make_unique<APC> (ParamIDs::gridDivision, "Grid Division",
        juce::StringArray { "1/4", "1/8", "1/16", "1/32", "1/8T", "1/16T" }, 0));
    layout.add (std::make_unique<APF> (ParamIDs::transientSens, "Transient Sensitivity", juce::NormalisableRange<float> (0.1f, 0.95f, 0.01f), 0.55f));
    layout.add (std::make_unique<API> (ParamIDs::maxSlices, "Max Slices", 4, 32, 16));
    layout.add (std::make_unique<APC> (ParamIDs::targetKey, "Target Key",
        juce::StringArray { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0));
    layout.add (std::make_unique<APC> (ParamIDs::targetMode, "Target Mode",
        juce::StringArray { "Major", "Minor" }, 1));
    layout.add (std::make_unique<APF> (ParamIDs::globalPitch, "Global Pitch", juce::NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f));
    layout.add (std::make_unique<APC> (ParamIDs::pitchScaleMode, "Pitch Scale Mode",
        juce::StringArray { "Scale", "Chromatic" }, 0));
    layout.add (std::make_unique<APB> (ParamIDs::formantPreserve, "Preserve Formants", true));
    layout.add (std::make_unique<APC> (ParamIDs::tempoSyncMode, "Tempo Sync",
        juce::StringArray { "Host Sync", "Original", "Half-Time", "Double-Time" }, 0));
    layout.add (std::make_unique<APC> (ParamIDs::stretchQuality, "Stretch Quality",
        juce::StringArray { "Realtime", "High Quality" }, 0));

    // Synth / Voices
    layout.add (std::make_unique<API> (ParamIDs::maxVoices, "Max Voices", 1, 32, 8));
    layout.add (std::make_unique<APB> (ParamIDs::polyMode, "Polyphonic", true));
    layout.add (std::make_unique<APF> (ParamIDs::envAttackScale, "Env Attack Scale", juce::NormalisableRange<float> (0.25f, 3.0f, 0.01f), 1.0f));
    layout.add (std::make_unique<APF> (ParamIDs::envReleaseScale, "Env Release Scale", juce::NormalisableRange<float> (0.25f, 3.0f, 0.01f), 1.0f));

    // FX: Filter
    layout.add (std::make_unique<APB> (ParamIDs::fxFilterEnable, "Master Filter Enable", false));
    layout.add (std::make_unique<APC> (ParamIDs::fxFilterMode, "Master Filter Mode",
        juce::StringArray { "LP", "HP", "BP" }, 0));
    layout.add (std::make_unique<APF> (ParamIDs::fxFilterCutoff, "Master Filter Cutoff",
        juce::NormalisableRange<float> (40.0f, 20000.0f, 1.0f, 0.25f), 18000.0f));
    layout.add (std::make_unique<APF> (ParamIDs::fxFilterReso, "Master Filter Resonance",
        juce::NormalisableRange<float> (0.5f, 6.0f, 0.01f), 0.707f));
    layout.add (std::make_unique<APF> (ParamIDs::fxFilterDrive, "Master Filter Drive",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.1f));

    // FX: Tape (clean studio warmth by default — subtle sat, zero intrusive pitch wobble!)
    layout.add (std::make_unique<APB> (ParamIDs::fxTapeEnable, "Tape Enable", true));
    layout.add (std::make_unique<APF> (ParamIDs::fxTapeSat, "Tape Saturation", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.18f));
    layout.add (std::make_unique<APF> (ParamIDs::fxTapeWow, "Tape Wow", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.04f));
    layout.add (std::make_unique<APF> (ParamIDs::fxTapeFlutter, "Tape Flutter", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.02f));
    layout.add (std::make_unique<APF> (ParamIDs::fxTapeNoise, "Tape Noise", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.00f));

    // FX: Dynamics
    layout.add (std::make_unique<APB> (ParamIDs::fxCompEnable, "Compressor Enable", true));
    layout.add (std::make_unique<APF> (ParamIDs::fxCompThresh, "Compressor Threshold", juce::NormalisableRange<float> (-36.0f, 0.0f, 0.1f), -14.0f));
    layout.add (std::make_unique<APF> (ParamIDs::fxCompRatio, "Compressor Ratio", juce::NormalisableRange<float> (1.0f, 10.0f, 0.1f), 3.0f));
    layout.add (std::make_unique<APF> (ParamIDs::fxCompAttack, "Compressor Attack", juce::NormalisableRange<float> (1.0f, 100.0f, 0.5f), 12.0f));
    layout.add (std::make_unique<APF> (ParamIDs::fxCompRelease, "Compressor Release", juce::NormalisableRange<float> (20.0f, 500.0f, 1.0f), 110.0f));
    layout.add (std::make_unique<APF> (ParamIDs::fxTransAttack, "Transient Attack", juce::NormalisableRange<float> (-1.0f, 1.0f, 0.01f), 0.0f));
    layout.add (std::make_unique<APF> (ParamIDs::fxTransSustain, "Transient Sustain", juce::NormalisableRange<float> (-1.0f, 1.0f, 0.01f), 0.0f));
    layout.add (std::make_unique<APB> (ParamIDs::fxLimiterEnable, "Output Limiter", true));

    // FX: Space & Master
    layout.add (std::make_unique<APB> (ParamIDs::fxReverbEnable, "Reverb Enable", false));
    layout.add (std::make_unique<APF> (ParamIDs::fxReverbMix, "Reverb Mix", juce::NormalisableRange<float> (0.0f, 0.85f, 0.01f), 0.18f));
    layout.add (std::make_unique<APF> (ParamIDs::fxReverbSize, "Reverb Size", juce::NormalisableRange<float> (0.05f, 0.95f, 0.01f), 0.45f));
    layout.add (std::make_unique<APF> (ParamIDs::fxReverbDamp, "Reverb Damping", juce::NormalisableRange<float> (0.05f, 0.95f, 0.01f), 0.55f));
    layout.add (std::make_unique<APB> (ParamIDs::fxDelayEnable, "Delay Enable", false));
    layout.add (std::make_unique<APF> (ParamIDs::fxDelayMix, "Delay Mix", juce::NormalisableRange<float> (0.0f, 0.85f, 0.01f), 0.18f));
    layout.add (std::make_unique<APF> (ParamIDs::fxDelayFeedback, "Delay Feedback", juce::NormalisableRange<float> (0.0f, 0.80f, 0.01f), 0.32f));
    layout.add (std::make_unique<APC> (ParamIDs::fxDelayDivision, "Delay Division",
        juce::StringArray { "1/4", "1/8D", "1/8", "1/16" }, 1));
    layout.add (std::make_unique<APF> (ParamIDs::stereoWidth, "Stereo Width", juce::NormalisableRange<float> (0.0f, 1.8f, 0.01f), 1.0f));
    layout.add (std::make_unique<APF> (ParamIDs::outputGainDb, "Output Gain", juce::NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f));

    return layout;
}

} // namespace flipdna
