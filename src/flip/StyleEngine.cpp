#include "StyleEngine.h"

namespace flipdna
{

std::vector<FlipStyle> StyleEngine::getAllStyles()
{
    return {
        FlipStyle::BoomBap,
        FlipStyle::Trap,
        FlipStyle::LoFi,
        FlipStyle::House,
        FlipStyle::SoulFlip,
        FlipStyle::JazzFlip,
        FlipStyle::RnB,
        FlipStyle::Experimental
    };
}

StyleProfile StyleEngine::getProfile (FlipStyle style)
{
    StyleProfile p;
    p.style = style;
    p.name = getStyleName (style);

    switch (style)
    {
        case FlipStyle::BoomBap:
            // Classic 90s MPC boom-bap: punchy beat 1, pushed 2&, heavy 3, pickup 4&
            p.barAWeights = { 1.00f, 0.05f, 0.45f, 0.15f,  0.75f, 0.10f, 0.55f, 0.28f,
                              0.92f, 0.08f, 0.62f, 0.20f,  0.72f, 0.12f, 0.65f, 0.35f };
            p.barBWeights = { 0.96f, 0.08f, 0.50f, 0.25f,  0.70f, 0.12f, 0.60f, 0.22f,
                              0.88f, 0.18f, 0.45f, 0.38f,  0.78f, 0.25f, 0.72f, 0.48f };
            p.defaultSwing = 0.60f;
            p.restProbability = 0.22f;
            p.repeatPhraseProb = 0.76f;
            p.reverseProb = 0.07f;
            p.stutterProb = 0.08f;
            p.pitchVariationProb = 0.22f;
            p.filterMotionAmount = 0.24f;
            p.panSpread = 0.12f;
            p.microTimingBiasMs = 8.0f;
            p.velocityDynamicRange = 0.32f;
            p.preferredPitchOffsets = { 0, 0, 0, -2, -5, 5, 7, -12 };
            p.minStepsPerBar = 5;
            p.maxStepsPerBar = 9;
            break;

        case FlipStyle::Trap:
            // Half-time dramatic anchors + bar-end 1/32 ratchets + dark minor pitch drops
            p.barAWeights = { 1.00f, 0.04f, 0.22f, 0.35f,  0.42f, 0.05f, 0.65f, 0.12f,
                              0.88f, 0.05f, 0.38f, 0.18f,  0.52f, 0.20f, 0.48f, 0.45f };
            p.barBWeights = { 0.96f, 0.05f, 0.30f, 0.42f,  0.35f, 0.08f, 0.62f, 0.15f,
                              0.85f, 0.10f, 0.32f, 0.45f,  0.65f, 0.55f, 0.72f, 0.68f };
            p.defaultSwing = 0.51f;
            p.restProbability = 0.34f;
            p.repeatPhraseProb = 0.68f;
            p.reverseProb = 0.16f;
            p.stutterProb = 0.36f;
            p.pitchVariationProb = 0.42f;
            p.filterMotionAmount = 0.34f;
            p.panSpread = 0.22f;
            p.microTimingBiasMs = 0.0f;
            p.velocityDynamicRange = 0.38f;
            p.preferHalfTime = true;
            p.preferTriplets = true;
            p.preferredPitchOffsets = { 0, 0, -12, -5, -2, 1, 7, -7 };
            p.minStepsPerBar = 4;
            p.maxStepsPerBar = 9;
            break;

        case FlipStyle::LoFi:
            // Laid-back pocket, generous space, warm filtered nostalgia, subtle harmonic drift
            p.barAWeights = { 0.95f, 0.02f, 0.35f, 0.08f,  0.60f, 0.04f, 0.42f, 0.25f,
                              0.82f, 0.03f, 0.48f, 0.10f,  0.55f, 0.06f, 0.46f, 0.18f };
            p.barBWeights = { 0.92f, 0.04f, 0.30f, 0.12f,  0.58f, 0.06f, 0.50f, 0.28f,
                              0.75f, 0.08f, 0.40f, 0.16f,  0.62f, 0.10f, 0.52f, 0.24f };
            p.defaultSwing = 0.59f;
            p.restProbability = 0.36f;
            p.repeatPhraseProb = 0.80f;
            p.reverseProb = 0.10f;
            p.stutterProb = 0.04f;
            p.pitchVariationProb = 0.18f;
            p.filterMotionAmount = 0.42f;
            p.panSpread = 0.18f;
            p.microTimingBiasMs = 16.0f;
            p.velocityDynamicRange = 0.34f;
            p.preferLongPhrases = true;
            p.preferredPitchOffsets = { 0, 0, 0, -2, 3, -5, 7 };
            p.minStepsPerBar = 3;
            p.maxStepsPerBar = 7;
            break;

        case FlipStyle::House:
            // Four-on-the-floor compatible French/disco-house offbeat syncopation + hypnotic hooks
            p.barAWeights = { 0.95f, 0.10f, 0.82f, 0.35f,  0.62f, 0.15f, 0.86f, 0.42f,
                              0.92f, 0.12f, 0.80f, 0.38f,  0.68f, 0.18f, 0.88f, 0.48f };
            p.barBWeights = { 0.95f, 0.15f, 0.84f, 0.45f,  0.66f, 0.18f, 0.88f, 0.44f,
                              0.90f, 0.22f, 0.78f, 0.50f,  0.74f, 0.32f, 0.92f, 0.58f };
            p.defaultSwing = 0.55f;
            p.restProbability = 0.14f;
            p.repeatPhraseProb = 0.84f;
            p.reverseProb = 0.06f;
            p.stutterProb = 0.14f;
            p.pitchVariationProb = 0.24f;
            p.filterMotionAmount = 0.48f;
            p.panSpread = 0.24f;
            p.microTimingBiasMs = -2.0f;
            p.velocityDynamicRange = 0.24f;
            p.fourOnFloorSyncopation = true;
            p.preferredPitchOffsets = { 0, 0, 0, 5, 7, 12, -5 };
            p.minStepsPerBar = 6;
            p.maxStepsPerBar = 12;
            break;

        case FlipStyle::SoulFlip:
            // Expressive phrase-preserving soul chops, pushed anticipations, uplifting pitch lifts
            p.barAWeights = { 1.00f, 0.04f, 0.32f, 0.18f,  0.72f, 0.08f, 0.62f, 0.34f,
                              0.86f, 0.06f, 0.52f, 0.22f,  0.64f, 0.10f, 0.58f, 0.42f };
            p.barBWeights = { 0.94f, 0.06f, 0.40f, 0.26f,  0.76f, 0.10f, 0.58f, 0.30f,
                              0.84f, 0.12f, 0.56f, 0.28f,  0.70f, 0.18f, 0.66f, 0.52f };
            p.defaultSwing = 0.57f;
            p.restProbability = 0.24f;
            p.repeatPhraseProb = 0.62f;
            p.reverseProb = 0.08f;
            p.stutterProb = 0.06f;
            p.pitchVariationProb = 0.36f;
            p.filterMotionAmount = 0.18f;
            p.panSpread = 0.14f;
            p.microTimingBiasMs = 6.0f;
            p.velocityDynamicRange = 0.36f;
            p.preferLongPhrases = true;
            p.preferredPitchOffsets = { 0, 0, 2, 5, 7, 12, -2, -5 };
            p.minStepsPerBar = 4;
            p.maxStepsPerBar = 8;
            break;

        case FlipStyle::JazzFlip:
            // Complex swing accents, asymmetrical phrasing, walking harmonic pitch offsets
            p.barAWeights = { 0.92f, 0.08f, 0.58f, 0.36f,  0.54f, 0.24f, 0.74f, 0.30f,
                              0.78f, 0.18f, 0.66f, 0.42f,  0.58f, 0.26f, 0.72f, 0.44f };
            p.barBWeights = { 0.86f, 0.16f, 0.62f, 0.40f,  0.60f, 0.30f, 0.68f, 0.46f,
                              0.72f, 0.28f, 0.58f, 0.48f,  0.64f, 0.36f, 0.76f, 0.52f };
            p.defaultSwing = 0.65f;
            p.restProbability = 0.28f;
            p.repeatPhraseProb = 0.42f;
            p.reverseProb = 0.10f;
            p.stutterProb = 0.12f;
            p.pitchVariationProb = 0.45f;
            p.filterMotionAmount = 0.26f;
            p.panSpread = 0.30f;
            p.microTimingBiasMs = 11.0f;
            p.velocityDynamicRange = 0.46f;
            p.preferTriplets = true;
            p.preferredPitchOffsets = { 0, 2, 3, 5, 7, 10, -2, -5, 12 };
            p.minStepsPerBar = 5;
            p.maxStepsPerBar = 10;
            break;

        case FlipStyle::RnB:
            // Smooth, spacious neo-soul half-time grooves, lush melodic chop combos
            p.barAWeights = { 0.98f, 0.02f, 0.24f, 0.14f,  0.52f, 0.05f, 0.58f, 0.16f,
                              0.84f, 0.04f, 0.36f, 0.22f,  0.48f, 0.08f, 0.54f, 0.26f };
            p.barBWeights = { 0.94f, 0.04f, 0.30f, 0.18f,  0.56f, 0.08f, 0.62f, 0.24f,
                              0.80f, 0.08f, 0.44f, 0.26f,  0.52f, 0.16f, 0.60f, 0.36f };
            p.defaultSwing = 0.56f;
            p.restProbability = 0.38f;
            p.repeatPhraseProb = 0.72f;
            p.reverseProb = 0.12f;
            p.stutterProb = 0.06f;
            p.pitchVariationProb = 0.32f;
            p.filterMotionAmount = 0.28f;
            p.panSpread = 0.22f;
            p.microTimingBiasMs = 10.0f;
            p.velocityDynamicRange = 0.34f;
            p.preferHalfTime = true;
            p.preferLongPhrases = true;
            p.preferredPitchOffsets = { 0, 0, -2, 3, 5, 7, -5, -7 };
            p.minStepsPerBar = 3;
            p.maxStepsPerBar = 7;
            break;

        case FlipStyle::Experimental:
            // Unconventional rhythmic structures, reverse textures, glitch bursts, wide pitch & pan leaps
            p.barAWeights = { 0.88f, 0.32f, 0.44f, 0.62f,  0.40f, 0.48f, 0.72f, 0.38f,
                              0.68f, 0.42f, 0.56f, 0.64f,  0.50f, 0.46f, 0.70f, 0.58f };
            p.barBWeights = { 0.82f, 0.40f, 0.58f, 0.52f,  0.64f, 0.36f, 0.60f, 0.68f,
                              0.74f, 0.48f, 0.62f, 0.56f,  0.66f, 0.62f, 0.78f, 0.74f };
            p.defaultSwing = 0.53f;
            p.restProbability = 0.24f;
            p.repeatPhraseProb = 0.32f;
            p.reverseProb = 0.34f;
            p.stutterProb = 0.34f;
            p.pitchVariationProb = 0.58f;
            p.filterMotionAmount = 0.55f;
            p.panSpread = 0.62f;
            p.microTimingBiasMs = 0.0f;
            p.velocityDynamicRange = 0.48f;
            p.preferredPitchOffsets = { 0, -12, 12, 7, -7, 5, -5, 3, -2, 10 };
            p.minStepsPerBar = 5;
            p.maxStepsPerBar = 12;
            break;
    }

    return p;
}

} // namespace flipdna
