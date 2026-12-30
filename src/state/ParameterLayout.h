#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace flipdna::ParamIDs
{
    // Core Flip Controls
    inline constexpr const char* style            = "style";
    inline constexpr const char* variation        = "variation";
    inline constexpr const char* complexity       = "complexity";
    inline constexpr const char* swing            = "swing";
    inline constexpr const char* intensity        = "intensity";
    inline constexpr const char* humanize         = "humanize";
    inline constexpr const char* halfTime         = "halfTime";
    inline constexpr const char* doubleTime       = "doubleTime";
    inline constexpr const char* lockRhythm       = "lockRhythm";
    inline constexpr const char* lockMelody       = "lockMelody";
    inline constexpr const char* originalAudition = "originalAudition";
    inline constexpr const char* autoFade         = "autoFade";

    // Chopping & Key/Pitch
    inline constexpr const char* chopMode         = "chopMode";
    inline constexpr const char* gridDivision     = "gridDivision";
    inline constexpr const char* transientSens    = "transientSens";
    inline constexpr const char* maxSlices        = "maxSlices";
    inline constexpr const char* targetKey        = "targetKey";
    inline constexpr const char* targetMode       = "targetMode";
    inline constexpr const char* globalPitch      = "globalPitch";
    inline constexpr const char* pitchScaleMode   = "pitchScaleMode";
    inline constexpr const char* formantPreserve  = "formantPreserve";
    inline constexpr const char* tempoSyncMode    = "tempoSyncMode";
    inline constexpr const char* stretchQuality   = "stretchQuality";

    // Synth / Voices / Master Envelope
    inline constexpr const char* maxVoices        = "maxVoices";
    inline constexpr const char* polyMode         = "polyMode";
    inline constexpr const char* envAttackScale   = "envAttackScale";
    inline constexpr const char* envReleaseScale  = "envReleaseScale";

    // FX: Filter
    inline constexpr const char* fxFilterEnable   = "fxFilterEnable";
    inline constexpr const char* fxFilterMode     = "fxFilterMode";
    inline constexpr const char* fxFilterCutoff   = "fxFilterCutoff";
    inline constexpr const char* fxFilterReso     = "fxFilterReso";
    inline constexpr const char* fxFilterDrive    = "fxFilterDrive";

    // FX: Tape
    inline constexpr const char* fxTapeEnable     = "fxTapeEnable";
    inline constexpr const char* fxTapeSat        = "fxTapeSat";
    inline constexpr const char* fxTapeWow        = "fxTapeWow";
    inline constexpr const char* fxTapeFlutter    = "fxTapeFlutter";
    inline constexpr const char* fxTapeNoise      = "fxTapeNoise";

    // FX: Dynamics
    inline constexpr const char* fxCompEnable     = "fxCompEnable";
    inline constexpr const char* fxCompThresh     = "fxCompThresh";
    inline constexpr const char* fxCompRatio      = "fxCompRatio";
    inline constexpr const char* fxCompAttack     = "fxCompAttack";
    inline constexpr const char* fxCompRelease    = "fxCompRelease";
    inline constexpr const char* fxTransAttack    = "fxTransAttack";
    inline constexpr const char* fxTransSustain   = "fxTransSustain";
    inline constexpr const char* fxLimiterEnable  = "fxLimiterEnable";

    // FX: Space & Master
    inline constexpr const char* fxReverbEnable   = "fxReverbEnable";
    inline constexpr const char* fxReverbMix      = "fxReverbMix";
    inline constexpr const char* fxReverbSize     = "fxReverbSize";
    inline constexpr const char* fxReverbDamp     = "fxReverbDamp";
    inline constexpr const char* fxDelayEnable    = "fxDelayEnable";
    inline constexpr const char* fxDelayMix       = "fxDelayMix";
    inline constexpr const char* fxDelayFeedback  = "fxDelayFeedback";
    inline constexpr const char* fxDelayDivision  = "fxDelayDivision";
    inline constexpr const char* stereoWidth      = "stereoWidth";
    inline constexpr const char* outputGainDb     = "outputGainDb";
}

namespace flipdna
{
    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
}
