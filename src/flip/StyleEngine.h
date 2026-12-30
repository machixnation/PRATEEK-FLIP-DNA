#pragma once

#include "../core/Types.h"
#include <array>
#include <vector>

namespace flipdna
{

// Producer-crafted human MPC chop groove template (1-bar Call A + 1-bar Answer B + Turnaround C).
// Every beat position is in [0.0, 4.0) (quarter-note beats within a 4/4 bar).
struct HumanGrooveTemplate
{
    std::vector<double> barABeats;       // Call bar chop trigger beats (always anchored at 0.0)
    std::vector<double> barBBeats;       // Answer bar chop trigger beats
    std::vector<double> turnaroundBeats; // Bar 4 turnaround variation
    float gateRatio = 0.995f;            // 0.995 = seamless MPC legato play-through into next choke; 0.88 = tight house gate
    int complexityTier = 1;              // 0 = spacious/chill, 1 = classic MPC sweet spot, 2 = active/syncopated
    bool dillaPickupTap = false;         // Signature J Dilla rising-velocity MPC pad catch ("ch-ch-CHOP!")
    bool noIdBreathDrop = false;         // Signature No I.D. Bar-4 dramatic breathing pull-back before Bar 1!
    bool houseSidechainContour = false;  // French-House / Kaytranada kick-ducked offbeat bloom velocity curve
    bool premierStabGate = false;        // DJ Premier / Dr. Dre crisp stab-and-space rhythmic gate on short hits
};

// Genuine musical arrangement profile for each of the 8 production styles.
struct StyleProfile
{
    FlipStyle style = FlipStyle::BoomBap;
    juce::String name;

    // Curated human producer groove templates for this genre
    std::vector<HumanGrooveTemplate> grooveTemplates;

    // 16-step base weights kept for compatibility
    std::array<float, 16> barAWeights {};
    std::array<float, 16> barBWeights {};

    float defaultSwing = 0.58f;        // 0.50 = straight .. 0.66 = MPC/jazz swing (applied ONLY to offbeats!)
    float restProbability = 0.08f;     // Subtle intentional breath on rare non-anchor hits
    float repeatPhraseProb = 0.90f;    // How strongly Bar 1 motif repeats in Bar 3 (A-B-A-C human form!)
    float reverseProb = 0.02f;         // Tasteful Bar 4 pre-drop reverse swells (NOT random mid-bar chaos)
    float stutterProb = 0.04f;         // Intentional turnaround double-tap / ratchet (Bar 4 beat 4)
    float pitchVariationProb = 0.04f;  // Cohesive harmonic pitch (0 st default; subtle octave/turnaround lift at high intensity)
    float filterMotionAmount = 0.16f;  // Subtle per-step filter cutoff phrasing (e.g. SP-303 / MPC warmth)
    float panSpread = 0.05f;           // Tight centered punch on main hits
    float microTimingBiasMs = 0.0f;    // Applied ONLY to offbeats (NEVER delays Beat 1!)
    float velocityDynamicRange = 0.18f;

    bool preferHalfTime = false;
    bool preferDoubleTime = false;
    bool preferLongPhrases = false;
    bool preferTriplets = false;
    bool fourOnFloorSyncopation = false;

    // Cohesive musical pitch offsets (primarily 0 / octave / 5th when user turns Intensity high)
    std::vector<int> preferredPitchOffsets;

    int minStepsPerBar = 2;
    int maxStepsPerBar = 6;
};

class StyleEngine
{
public:
    StyleEngine() = default;

    static StyleProfile getProfile (FlipStyle style);
    static std::vector<FlipStyle> getAllStyles();
};

} // namespace flipdna
