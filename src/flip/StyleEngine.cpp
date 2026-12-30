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
            // J DILLA (Donuts / Be) + DJ PREMIER (Mass Appeal / N.Y. State of Mind) + DR. DRE (2001 / The Chronic):
            // Authentic hip-hop MPC 3000 / MPC 60 chopping — Dilla drunk offbeat pocket & pickup catches,
            // DJ Premier crisp stab-and-space horn/piano chops, and Dr. Dre tight West Coast G-Funk bounce!
            p.grooveTemplates = {
                // Tier 0: Spacious J Dilla Head-Nod & Dr. Dre Classic Bounce
                { { 0.0, 2.0, 3.5 },                { 0.0, 1.5, 2.0 },                { 0.0, 1.5, 2.0, 3.5 },            0.995f, 0, true,  false, false, false },
                { { 0.0, 1.0, 2.0, 3.0 },           { 0.0, 1.0, 2.5, 3.0 },           { 0.0, 1.0, 2.0, 3.0, 3.5 },       0.88f,  0, false, false, false, true  }, // Dr. Dre Chronic/2001 clean bounce!
                // Tier 1: J Dilla Donuts + DJ Premier NYC Stab + Dr. Dre West Coast Sweet Spot
                { { 0.0, 1.5, 2.0, 3.5 },           { 0.0, 1.0, 2.0, 3.5 },           { 0.0, 1.5, 2.0, 3.0, 3.5 },       0.995f, 1, true,  false, false, false }, // J Dilla Donuts bounce
                { { 0.0, 0.5, 1.5, 2.0, 3.0 },      { 0.0, 0.5, 1.0, 2.0, 3.5 },      { 0.0, 0.5, 1.5, 2.0, 2.5, 3.0 },  0.86f,  1, true,  false, false, true  }, // DJ Premier NYC stab-and-space!
                { { 0.0, 1.0, 1.5, 2.0, 3.0, 3.5 }, { 0.0, 1.0, 2.0, 2.5, 3.0 },      { 0.0, 1.0, 1.5, 2.0, 3.0, 3.5 },  0.86f,  1, false, false, false, true  }, // Dr. Dre West Coast piano/funk bounce!
                { { 0.0, 0.5, 1.0, 2.0, 3.5 },      { 0.0, 1.5, 2.0, 3.0 },           { 0.0, 0.5, 1.0, 2.0, 3.25, 3.5 }, 0.995f, 1, true,  false, false, false }, // J Dilla vocal catch-and-hold
                // Tier 2: Active DJ Premier / J Dilla MPC 60 finger-drumming chops
                { { 0.0, 0.5, 1.0, 2.0, 3.0, 3.5 }, { 0.0, 1.5, 2.0, 2.5, 3.5 },      { 0.0, 0.5, 1.0, 2.0, 3.25, 3.5 }, 0.88f,  2, true,  false, false, true  },
                { { 0.0, 0.75, 1.5, 2.0, 3.5 },     { 0.0, 0.5, 1.0, 2.0, 2.75, 3.5 },{ 0.0, 0.75, 1.5, 2.0, 3.0, 3.5 }, 0.88f,  2, true,  false, false, true  }
            };
            p.defaultSwing = 0.60f; // Authentic MPC 3000 / 60 offbeat swing!
            p.restProbability = 0.05f;
            p.repeatPhraseProb = 0.92f;
            p.reverseProb = 0.02f;
            p.stutterProb = 0.06f;
            p.pitchVariationProb = 0.03f;
            p.filterMotionAmount = 0.18f;
            p.panSpread = 0.03f;
            p.microTimingBiasMs = 7.0f;  // Laid-back pocket on offbeats ONLY (Beat 1 stays 0.000!)
            p.velocityDynamicRange = 0.20f;
            p.preferredPitchOffsets = { 0, 0, 0, -12 };
            p.minStepsPerBar = 3;
            p.maxStepsPerBar = 6;
            break;

        case FlipStyle::SoulFlip:
            // NO I.D. (4:44 / Common - Be / The Story of O.J.) & KANYE / ALCHEMIST SOUL FLIPPING:
            // Let the soul vocals, Rhodes, and strings BREATHE & TELL A STORY!
            // Generous 1-beat & 2-beat singing phrases, iconic "chop-chop-HOLD" vocal hooks,
            // and the signature No I.D. Bar-4 dramatic breathing pull-back before Bar 1 slams back in!
            p.grooveTemplates = {
                // Tier 0 (Pure No I.D. 4:44 / Be — wide, cinematic 2-beat singing phrases!)
                { { 0.0, 2.0 },                     { 0.0, 2.0 },                     { 0.0, 2.0, 3.0 },                 0.995f, 0, false, true,  false, false },
                { { 0.0, 2.0 },                     { 0.0, 1.5, 2.0 },                { 0.0, 2.0, 3.5 },                 0.995f, 0, false, true,  false, false },
                // Tier 1 (Classic No I.D. / Kanye "chop-chop-HOLD" & soulful narrative!)
                { { 0.0, 2.0 },                     { 0.0, 1.0, 2.0, 3.0 },           { 0.0, 2.0, 3.0 },                 0.995f, 1, false, true,  false, false },
                { { 0.0, 0.5, 1.0, 2.0 },           { 0.0, 2.0, 3.0 },                { 0.0, 0.5, 1.0, 2.0, 3.0 },       0.995f, 1, true,  true,  false, false },
                { { 0.0, 1.5, 2.0, 3.0 },           { 0.0, 2.0, 3.5 },                { 0.0, 1.5, 2.0, 3.0 },            0.995f, 1, false, true,  false, false },
                { { 0.0, 1.0, 2.0, 3.5 },           { 0.0, 2.0 },                     { 0.0, 1.0, 2.0, 3.0 },            0.995f, 1, false, true,  false, false },
                // Tier 2 (Expressive Kanye / Just Blaze vocal chop anthem)
                { { 0.0, 0.5, 1.0, 2.0, 3.0 },      { 0.0, 1.0, 2.0, 3.5 },           { 0.0, 0.5, 1.0, 2.0, 3.5 },       0.995f, 2, true,  true,  false, false }
            };
            p.defaultSwing = 0.57f;
            p.restProbability = 0.04f;
            p.repeatPhraseProb = 0.92f;
            p.reverseProb = 0.02f;
            p.stutterProb = 0.03f;
            p.pitchVariationProb = 0.04f;
            p.filterMotionAmount = 0.14f;
            p.panSpread = 0.04f;
            p.microTimingBiasMs = 4.0f;
            p.velocityDynamicRange = 0.18f;
            p.preferLongPhrases = true;
            p.preferredPitchOffsets = { 0, 0, 0, 12 };
            p.minStepsPerBar = 2;
            p.maxStepsPerBar = 4;
            break;

        case FlipStyle::Trap:
            // METRO BOOMIN (Heroes & Villains / Savage Mode II / Without Warning) & CUBEATZ:
            // Dark, cinematic half-time minor loops, huge space for 808s & hi-hats,
            // haunting Bar-3 -12 st octave drop, Bar-4 reverse choir/chord swell & crisp triplet roll!
            p.grooveTemplates = {
                { { 0.0, 2.0 },                     { 0.0, 2.0 },                     { 0.0, 2.0, 3.5 },                 0.995f, 0, false, false, false, false },
                { { 0.0, 1.5, 3.0 },                { 0.0, 2.0 },                     { 0.0, 1.5, 3.0, 3.5 },            0.995f, 0, false, false, false, false },
                { { 0.0, 2.0, 3.5 },                { 0.0, 1.5, 2.0 },                { 0.0, 2.0, 3.0, 3.5 },            0.995f, 1, false, true,  false, false },
                { { 0.0, 1.5, 2.0, 3.0 },           { 0.0, 2.0, 3.5 },                { 0.0, 1.5, 2.0, 3.5 },            0.995f, 1, false, true,  false, false },
                { { 0.0, 0.75, 2.0, 3.5 },          { 0.0, 1.5, 2.0, 3.0 },           { 0.0, 0.75, 2.0, 3.0, 3.5 },      0.995f, 2, true,  false, false, false }
            };
            p.defaultSwing = 0.50f;
            p.restProbability = 0.06f;
            p.repeatPhraseProb = 0.90f;
            p.reverseProb = 0.14f;  // Iconic dark Trap Bar-4 reverse swell!
            p.stutterProb = 0.30f;  // Crisp bar-end triplet/16th chop roll
            p.pitchVariationProb = 0.22f;
            p.filterMotionAmount = 0.24f;
            p.panSpread = 0.06f;
            p.microTimingBiasMs = 0.0f;
            p.velocityDynamicRange = 0.18f;
            p.preferHalfTime = true;
            p.preferTriplets = true;
            p.preferredPitchOffsets = { 0, -12, -12, 12 };
            p.minStepsPerBar = 2;
            p.maxStepsPerBar = 4;
            break;

        case FlipStyle::LoFi:
            // NUJABES / KNXWLEDGE / JINSANG:
            // Late-night dusty Rhodes & guitar chord holds, heavy 62% Dilla-kissed laid-back swing,
            // nostalgic 4-chord progression flow, warm SP-404 low-pass shading!
            p.grooveTemplates = {
                { { 0.0, 2.0 },                     { 0.0, 2.0 },                     { 0.0, 1.5, 2.5 },                 0.995f, 0, false, false, false },
                { { 0.0, 1.5, 2.5 },                { 0.0, 2.0 },                     { 0.0, 1.5, 2.5, 3.5 },            0.995f, 1, false, true,  false },
                { { 0.0, 1.0, 2.5 },                { 0.0, 2.0, 3.5 },                { 0.0, 1.0, 2.0, 3.5 },            0.995f, 1, true,  false, false },
                { { 0.0, 1.5, 2.0, 3.5 },           { 0.0, 1.5, 2.5 },                { 0.0, 1.0, 2.5, 3.5 },            0.995f, 2, true,  false, false }
            };
            p.defaultSwing = 0.62f; // Lush late-night Knxwledge/Dilla pocket!
            p.restProbability = 0.05f;
            p.repeatPhraseProb = 0.92f;
            p.reverseProb = 0.04f;
            p.stutterProb = 0.02f;
            p.pitchVariationProb = 0.03f;
            p.filterMotionAmount = 0.28f;
            p.panSpread = 0.06f;
            p.microTimingBiasMs = 9.0f; // Warm behind-the-beat offbeats (Beat 1 stays 0.000!)
            p.velocityDynamicRange = 0.16f;
            p.preferLongPhrases = true;
            p.preferredPitchOffsets = { 0, 0, -12 };
            p.minStepsPerBar = 2;
            p.maxStepsPerBar = 4;
            break;

        case FlipStyle::House:
            // DAFT PUNK / FRENCH TOUCH / KAYTRANADA / DISCLOSURE:
            // Infectious repeating disco/funk sample hooks with sidechain-pumping offbeat bloom
            // and classic Bar-4 sweeping low-pass filter opening!
            p.grooveTemplates = {
                { { 0.0, 1.5, 2.0, 3.5 },           { 0.0, 1.5, 2.0, 3.0 },           { 0.0, 1.5, 2.0, 3.0, 3.5 },       0.92f, 0, false, false, true },
                { { 0.0, 0.75, 1.5, 2.0, 3.0, 3.5 },{ 0.0, 1.0, 2.0, 2.75, 3.5 },     { 0.0, 0.75, 1.5, 2.0, 3.0, 3.5 }, 0.90f, 1, false, false, true },
                { { 0.0, 1.0, 2.0, 2.75, 3.5 },     { 0.0, 0.75, 1.5, 2.5, 3.5 },     { 0.0, 1.0, 2.0, 3.0, 3.5 },       0.90f, 1, false, false, true },
                { { 0.0, 0.5, 1.5, 2.0, 2.5, 3.5 }, { 0.0, 0.75, 1.5, 2.0, 3.0, 3.5 },{ 0.0, 0.5, 1.0, 2.0, 3.0, 3.5 },  0.88f, 2, true,  false, true }
            };
            p.defaultSwing = 0.55f;
            p.restProbability = 0.04f;
            p.repeatPhraseProb = 0.94f;
            p.reverseProb = 0.03f;
            p.stutterProb = 0.14f;
            p.pitchVariationProb = 0.06f;
            p.filterMotionAmount = 0.45f;
            p.panSpread = 0.08f;
            p.microTimingBiasMs = 0.0f;
            p.velocityDynamicRange = 0.16f;
            p.fourOnFloorSyncopation = true;
            p.preferredPitchOffsets = { 0, 0, 12, -12 };
            p.minStepsPerBar = 4;
            p.maxStepsPerBar = 6;
            break;

        case FlipStyle::JazzFlip:
            // MADLIB / ROBERT GLASPER / FLYING LOTUS:
            // Authentic 65% triplet jazz swing, Circle-of-5ths walking harmonic progression,
            // expressive ghost-note phrasing and asymmetrical conversation!
            p.grooveTemplates = {
                { { 0.0, 1.5, 3.0 },                { 0.0, 1.5, 2.5 },                { 0.0, 1.5, 2.5, 3.5 },            0.995f, 0, false, false, false },
                { { 0.0, 1.0, 2.5, 3.5 },           { 0.0, 1.5, 2.0, 3.0 },           { 0.0, 1.0, 2.5, 3.5 },            0.995f, 1, true,  false, false },
                { { 0.0, 1.5, 2.0, 3.0, 3.5 },      { 0.0, 1.0, 2.5, 3.0 },           { 0.0, 1.5, 2.0, 3.5 },            0.995f, 1, true,  true,  false },
                { { 0.0, 0.5, 1.5, 2.5, 3.0 },      { 0.0, 1.5, 2.0, 3.0, 3.5 },      { 0.0, 0.5, 1.5, 2.5, 3.5 },       0.995f, 2, true,  false, false }
            };
            p.defaultSwing = 0.65f; // True swinging jazz triplet pocket!
            p.restProbability = 0.06f;
            p.repeatPhraseProb = 0.78f;
            p.reverseProb = 0.04f;
            p.stutterProb = 0.05f;
            p.pitchVariationProb = 0.08f;
            p.filterMotionAmount = 0.18f;
            p.panSpread = 0.10f;
            p.microTimingBiasMs = 6.0f;
            p.velocityDynamicRange = 0.24f;
            p.preferTriplets = true;
            p.preferredPitchOffsets = { 0, 0, 5, 7, -5, 12 };
            p.minStepsPerBar = 3;
            p.maxStepsPerBar = 5;
            break;

        case FlipStyle::RnB:
            // NOAH "40" SHEBIB / BRYSON TILLER / DRAKE / TIMBALAND:
            // Velvet, spacious half-time 2-beat phrases, warm mid-focused shading,
            // dreamy Bar-4 reverse vocal/chord swell pulling cleanly back into Bar 1!
            p.grooveTemplates = {
                { { 0.0, 2.0 },                     { 0.0, 2.0 },                     { 0.0, 2.0, 3.5 },                 0.995f, 0, false, true,  false },
                { { 0.0, 1.5, 2.0 },                { 0.0, 2.0, 3.5 },                { 0.0, 1.5, 2.0, 3.5 },            0.995f, 1, false, true,  false },
                { { 0.0, 2.0, 3.5 },                { 0.0, 1.5, 3.0 },                { 0.0, 2.0, 3.0, 3.5 },            0.995f, 1, false, true,  false },
                { { 0.0, 1.0, 2.5 },                { 0.0, 1.5, 2.0, 3.5 },           { 0.0, 1.0, 2.0, 3.5 },            0.995f, 2, true,  true,  false }
            };
            p.defaultSwing = 0.56f;
            p.restProbability = 0.05f;
            p.repeatPhraseProb = 0.90f;
            p.reverseProb = 0.12f; // Signature dreamy R&B Bar-4 reverse swell!
            p.stutterProb = 0.03f;
            p.pitchVariationProb = 0.05f;
            p.filterMotionAmount = 0.24f;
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
            // JPEGMAFIA / FLYING LOTUS / ARCA:
            // Adventurous syncopation, reverse textures, intentional octave/5th harmonic leaps,
            // STILL anchored on Beat 1 so it grooves cleanly in a DAW!
            p.grooveTemplates = {
                { { 0.0, 1.25, 2.5, 3.5 },           { 0.0, 0.75, 2.0, 3.25 },          { 0.0, 1.25, 2.0, 3.0, 3.5 },      0.96f, 0, true,  false, false },
                { { 0.0, 0.75, 1.5, 2.25, 3.0, 3.5 },{ 0.0, 1.0, 1.75, 2.5, 3.5 },      { 0.0, 0.75, 1.5, 2.5, 3.25, 3.5 },0.94f, 1, true,  false, false },
                { { 0.0, 0.5, 1.5, 2.0, 3.25 },      { 0.0, 1.25, 2.0, 2.75, 3.5 },     { 0.0, 0.5, 1.25, 2.0, 3.0, 3.5 }, 0.92f, 2, true,  false, false }
            };
            p.defaultSwing = 0.53f;
            p.restProbability = 0.08f;
            p.repeatPhraseProb = 0.60f;
            p.reverseProb = 0.28f;
            p.stutterProb = 0.26f;
            p.pitchVariationProb = 0.36f;
            p.filterMotionAmount = 0.38f;
            p.panSpread = 0.32f;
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
