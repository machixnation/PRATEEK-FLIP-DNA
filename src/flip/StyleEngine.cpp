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
            // Authentic 90s MPC 2000XL / J Dilla / 9th Wonder / DJ Premier sample chopping:
            // Strong beat-1 anchor, iconic 2& / 4& pushes, repeating hook chops, seamless choke flow!
            p.grooveTemplates = {
                // Tier 0 (Spacious / Classic 2-3 chop head-nod)
                { { 0.0, 2.0, 3.5 },           { 0.0, 1.5, 2.0 },           { 0.0, 1.5, 2.0, 3.5 },       0.995f, 0 },
                { { 0.0, 1.5, 2.0 },           { 0.0, 2.0, 3.0 },           { 0.0, 1.5, 2.0, 3.5 },       0.995f, 0 },
                // Tier 1 (Golden Era MPC Sweet Spot — 4 chops per bar)
                { { 0.0, 1.5, 2.0, 3.5 },      { 0.0, 1.0, 2.0, 3.5 },      { 0.0, 1.5, 2.0, 3.0, 3.5 },  0.995f, 1 },
                { { 0.0, 1.0, 2.0, 3.0 },      { 0.0, 1.0, 2.5, 3.0 },      { 0.0, 1.0, 2.0, 3.0, 3.5 },  0.995f, 1 },
                { { 0.0, 1.0, 2.5, 3.0 },      { 0.0, 1.5, 2.0, 3.0 },      { 0.0, 1.0, 2.5, 3.5 },       0.995f, 1 },
                // Tier 2 (Active MPC finger-drumming — 5 chops per bar)
                { { 0.0, 0.5, 1.0, 2.0, 3.5 }, { 0.0, 1.5, 2.0, 3.0, 3.5 }, { 0.0, 0.5, 1.0, 2.0, 3.0, 3.5 }, 0.995f, 2 },
                { { 0.0, 1.0, 1.5, 2.5, 3.0 }, { 0.0, 1.0, 2.0, 2.5, 3.5 }, { 0.0, 1.0, 1.5, 2.0, 3.5 },  0.995f, 2 }
            };
            p.defaultSwing = 0.58f;
            p.restProbability = 0.06f;
            p.repeatPhraseProb = 0.90f;
            p.reverseProb = 0.03f;       // Bar 4 pre-drop swell only when intensity > 0.65
            p.stutterProb = 0.05f;       // Clean Bar 4 beat-4 double-tap pickup
            p.pitchVariationProb = 0.04f;// Keep harmony pure & authentic!
            p.filterMotionAmount = 0.14f;
            p.panSpread = 0.04f;
            p.microTimingBiasMs = 4.0f;  // Subtle offbeat pocket ONLY (Beat 1 stays 0.000!)
            p.velocityDynamicRange = 0.16f;
            p.preferredPitchOffsets = { 0, 0, 0, -12 };
            p.minStepsPerBar = 3;
            p.maxStepsPerBar = 5;
            break;

        case FlipStyle::Trap:
            // Modern Metro Boomin / Southside / Cubeatz dark hypnotic sample flips:
            // Spacious half-time 2-beat & dotted-quarter anchors + crisp Bar 4 turnaround double-tap!
            p.grooveTemplates = {
                // Tier 0 (Ultra-spacious dark loop — lets 808s and hi-hats own the pocket)
                { { 0.0, 2.0 },                { 0.0, 2.0 },                { 0.0, 2.0, 3.5 },            0.995f, 0 },
                { { 0.0, 1.5, 3.0 },           { 0.0, 2.0 },                { 0.0, 1.5, 3.0, 3.5 },       0.995f, 0 },
                // Tier 1 (Classic Dark Trap Chop Bounce)
                { { 0.0, 2.0, 3.5 },           { 0.0, 1.5, 2.0 },           { 0.0, 2.0, 3.0, 3.5 },       0.995f, 1 },
                { { 0.0, 1.5, 2.0, 3.0 },      { 0.0, 2.0, 3.5 },           { 0.0, 1.5, 2.0, 3.5 },       0.995f, 1 },
                // Tier 2 (Energetic Trap Chop with tight bar-end pickup)
                { { 0.0, 0.75, 2.0, 3.5 },     { 0.0, 1.5, 2.0, 3.0 },      { 0.0, 0.75, 2.0, 3.0, 3.5 }, 0.995f, 2 }
            };
            p.defaultSwing = 0.50f; // Crisp straight Trap grid!
            p.restProbability = 0.08f;
            p.repeatPhraseProb = 0.88f;
            p.reverseProb = 0.14f;  // Iconic dark Trap Bar-4 reverse swell into Beat 1!
            p.stutterProb = 0.28f;  // Clean bar-end triplet/16th trap chop repeat
            p.pitchVariationProb = 0.22f; // Cohesive -12 octave dark bar drops
            p.filterMotionAmount = 0.22f;
            p.panSpread = 0.08f;
            p.microTimingBiasMs = 0.0f;
            p.velocityDynamicRange = 0.18f;
            p.preferHalfTime = true;
            p.preferTriplets = true;
            p.preferredPitchOffsets = { 0, -12, -12, 12 };
            p.minStepsPerBar = 2;
            p.maxStepsPerBar = 4;
            break;

        case FlipStyle::LoFi:
            // Nujabes / Jinsang / Knxwledge warm, unhurried, lush chord-holding flips:
            // Generous 1.5–2 beat holds so vinyl chords bloom naturally!
            p.grooveTemplates = {
                { { 0.0, 2.0 },                { 0.0, 2.0 },                { 0.0, 1.5, 2.5 },            0.995f, 0 },
                { { 0.0, 1.5, 2.5 },           { 0.0, 2.0 },                { 0.0, 1.5, 2.5, 3.5 },       0.995f, 1 },
                { { 0.0, 1.0, 2.5 },           { 0.0, 2.0, 3.5 },           { 0.0, 1.0, 2.0, 3.5 },       0.995f, 1 },
                { { 0.0, 1.5, 2.0, 3.5 },      { 0.0, 1.5, 2.5 },           { 0.0, 1.0, 2.5, 3.5 },       0.995f, 2 }
            };
            p.defaultSwing = 0.59f;
            p.restProbability = 0.05f;
            p.repeatPhraseProb = 0.92f;
            p.reverseProb = 0.04f;
            p.stutterProb = 0.02f;
            p.pitchVariationProb = 0.04f;
            p.filterMotionAmount = 0.26f;
            p.panSpread = 0.06f;
            p.microTimingBiasMs = 7.0f; // Warm lazy pocket on offbeats ONLY (Beat 1 stays 0.000!)
            p.velocityDynamicRange = 0.16f;
            p.preferLongPhrases = true;
            p.preferredPitchOffsets = { 0, 0, -12 };
            p.minStepsPerBar = 2;
            p.maxStepsPerBar = 4;
            break;

        case FlipStyle::House:
            // Daft Punk / French Touch / Kaytranada / Disclosure sample-house hooks:
            // Tight pumping offbeat groove that locks like glue to a 4-on-the-floor kick!
            p.grooveTemplates = {
                { { 0.0, 1.5, 2.0, 3.5 },           { 0.0, 1.5, 2.0, 3.0 },           { 0.0, 1.5, 2.0, 3.0, 3.5 },      0.92f, 0 },
                { { 0.0, 0.75, 1.5, 2.0, 3.0, 3.5 },{ 0.0, 1.0, 2.0, 2.75, 3.5 },     { 0.0, 0.75, 1.5, 2.0, 3.0, 3.5 },0.90f, 1 },
                { { 0.0, 1.0, 2.0, 2.75, 3.5 },     { 0.0, 0.75, 1.5, 2.5, 3.5 },     { 0.0, 1.0, 2.0, 3.0, 3.5 },      0.90f, 1 },
                { { 0.0, 0.5, 1.5, 2.0, 2.5, 3.5 }, { 0.0, 0.75, 1.5, 2.0, 3.0, 3.5 },{ 0.0, 0.5, 1.0, 2.0, 3.0, 3.5 }, 0.88f, 2 }
            };
            p.defaultSwing = 0.54f;
            p.restProbability = 0.04f;
            p.repeatPhraseProb = 0.92f;
            p.reverseProb = 0.04f;
            p.stutterProb = 0.14f; // Classic French-House Bar-4 disco repeat!
            p.pitchVariationProb = 0.08f;
            p.filterMotionAmount = 0.42f; // Iconic Bar-4 low-pass filter sweep open!
            p.panSpread = 0.10f;
            p.microTimingBiasMs = 0.0f;
            p.velocityDynamicRange = 0.14f;
            p.fourOnFloorSyncopation = true;
            p.preferredPitchOffsets = { 0, 0, 12, -12 };
            p.minStepsPerBar = 4;
            p.maxStepsPerBar = 6;
            break;

        case FlipStyle::SoulFlip:
            // Kanye West / Just Blaze / Alchemist / Heatmakerz chipmunk & classic soul flips:
            // Singing vocal/horn phrases with iconic "chop-chop-HOLD" hooks!
            p.grooveTemplates = {
                { { 0.0, 2.0 },                { 0.0, 1.5, 2.0 },           { 0.0, 2.0, 3.5 },            0.995f, 0 },
                { { 0.0, 0.5, 1.0, 2.0 },      { 0.0, 1.5, 2.0, 3.0 },      { 0.0, 0.5, 1.0, 2.0, 3.5 },  0.995f, 1 },
                { { 0.0, 1.0, 2.0, 3.5 },      { 0.0, 1.5, 2.0, 3.0 },      { 0.0, 1.0, 2.0, 3.0, 3.5 },  0.995f, 1 },
                { { 0.0, 1.5, 2.0, 3.0 },      { 0.0, 1.0, 2.0, 3.0 },      { 0.0, 1.5, 2.0, 3.5 },       0.995f, 1 },
                { { 0.0, 0.5, 1.0, 2.0, 3.0 }, { 0.0, 1.0, 2.0, 2.5, 3.5 }, { 0.0, 0.5, 1.0, 2.0, 3.5 },  0.995f, 2 }
            };
            p.defaultSwing = 0.57f;
            p.restProbability = 0.05f;
            p.repeatPhraseProb = 0.88f;
            p.reverseProb = 0.04f;
            p.stutterProb = 0.04f;
            p.pitchVariationProb = 0.12f; // Subtle uplifting octave/5th hook accent at high intensity
            p.filterMotionAmount = 0.12f;
            p.panSpread = 0.05f;
            p.microTimingBiasMs = 3.0f;
            p.velocityDynamicRange = 0.18f;
            p.preferLongPhrases = true;
            p.preferredPitchOffsets = { 0, 0, 12, 5, 7 };
            p.minStepsPerBar = 2;
            p.maxStepsPerBar = 5;
            break;

        case FlipStyle::JazzFlip:
            // Madlib / Robert Glasper / Flying Lotus:
            // Expressive swung phrasing with musical triplets and cohesive walking slice motion!
            p.grooveTemplates = {
                { { 0.0, 1.5, 3.0 },           { 0.0, 1.5, 2.5 },           { 0.0, 1.5, 2.5, 3.5 },       0.995f, 0 },
                { { 0.0, 1.0, 2.5, 3.5 },      { 0.0, 1.5, 2.0, 3.0 },      { 0.0, 1.0, 2.5, 3.5 },       0.995f, 1 },
                { { 0.0, 1.5, 2.0, 3.0, 3.5 }, { 0.0, 1.0, 2.5, 3.0 },      { 0.0, 1.5, 2.0, 3.5 },       0.995f, 1 },
                { { 0.0, 0.5, 1.5, 2.5, 3.0 }, { 0.0, 1.5, 2.0, 3.0, 3.5 }, { 0.0, 0.5, 1.5, 2.5, 3.5 },  0.995f, 2 }
            };
            p.defaultSwing = 0.63f; // Authentic jazz triplet swing on offbeats!
            p.restProbability = 0.08f;
            p.repeatPhraseProb = 0.72f;
            p.reverseProb = 0.05f;
            p.stutterProb = 0.06f;
            p.pitchVariationProb = 0.16f;
            p.filterMotionAmount = 0.18f;
            p.panSpread = 0.12f;
            p.microTimingBiasMs = 5.0f;
            p.velocityDynamicRange = 0.24f;
            p.preferTriplets = true;
            p.preferredPitchOffsets = { 0, 0, 5, 7, -5, 12 };
            p.minStepsPerBar = 3;
            p.maxStepsPerBar = 5;
            break;

        case FlipStyle::RnB:
            // Drake / 40 / Bryson Tiller / Timbaland lush modern R&B flips:
            // Wide, dreamy 2-beat & 1.5-beat melodic phrases that leave huge room for vocals & 808s!
            p.grooveTemplates = {
                { { 0.0, 2.0 },                { 0.0, 2.0 },                { 0.0, 2.0, 3.5 },            0.995f, 0 },
                { { 0.0, 1.5, 2.0 },           { 0.0, 2.0, 3.5 },           { 0.0, 1.5, 2.0, 3.5 },       0.995f, 1 },
                { { 0.0, 2.0, 3.5 },           { 0.0, 1.5, 3.0 },           { 0.0, 2.0, 3.0, 3.5 },       0.995f, 1 },
                { { 0.0, 1.0, 2.5 },           { 0.0, 1.5, 2.0, 3.5 },      { 0.0, 1.0, 2.0, 3.5 },       0.995f, 2 }
            };
            p.defaultSwing = 0.55f;
            p.restProbability = 0.06f;
            p.repeatPhraseProb = 0.88f;
            p.reverseProb = 0.08f; // Dreamy Bar-4 reverse swell!
            p.stutterProb = 0.03f;
            p.pitchVariationProb = 0.10f;
            p.filterMotionAmount = 0.22f;
            p.panSpread = 0.08f;
            p.microTimingBiasMs = 4.0f;
            p.velocityDynamicRange = 0.16f;
            p.preferHalfTime = true;
            p.preferLongPhrases = true;
            p.preferredPitchOffsets = { 0, 0, -12, 5, 7 };
            p.minStepsPerBar = 2;
            p.maxStepsPerBar = 4;
            break;

        case FlipStyle::Experimental:
            // JPEGMafia / Flying Lotus / Arca: adventurous syncopation, reverse textures, creative shifts,
            // STILL anchored on Beat 1 so it grooves cleanly in a DAW!
            p.grooveTemplates = {
                { { 0.0, 1.25, 2.5, 3.5 },           { 0.0, 0.75, 2.0, 3.25 },          { 0.0, 1.25, 2.0, 3.0, 3.5 },      0.96f, 0 },
                { { 0.0, 0.75, 1.5, 2.25, 3.0, 3.5 },{ 0.0, 1.0, 1.75, 2.5, 3.5 },      { 0.0, 0.75, 1.5, 2.5, 3.25, 3.5 },0.94f, 1 },
                { { 0.0, 0.5, 1.5, 2.0, 3.25 },      { 0.0, 1.25, 2.0, 2.75, 3.5 },     { 0.0, 0.5, 1.25, 2.0, 3.0, 3.5 }, 0.92f, 2 }
            };
            p.defaultSwing = 0.53f;
            p.restProbability = 0.10f;
            p.repeatPhraseProb = 0.55f;
            p.reverseProb = 0.28f;
            p.stutterProb = 0.26f;
            p.pitchVariationProb = 0.38f;
            p.filterMotionAmount = 0.38f;
            p.panSpread = 0.35f;
            p.microTimingBiasMs = 0.0f;
            p.velocityDynamicRange = 0.28f;
            p.preferredPitchOffsets = { 0, -12, 12, 7, -5, 5 };
            p.minStepsPerBar = 4;
            p.maxStepsPerBar = 6;
            break;
    }

    return p;
}

} // namespace flipdna
