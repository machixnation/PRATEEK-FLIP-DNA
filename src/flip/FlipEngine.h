#pragma once

#include "StyleEngine.h"
#include "RhythmGenerator.h"
#include "../core/Slice.h"
#include "../core/Pattern.h"
#include <vector>

namespace flipdna
{

struct FlipRequest
{
    FlipStyle style = FlipStyle::BoomBap;
    uint64_t seed = 429187ULL;
    double bpm = 90.0;
    int lengthBars = 4;

    float variation = 0.65f;
    float complexity = 0.70f;
    float swing = 0.58f;
    float intensity = 0.80f;
    float humanize = 0.15f;

    int targetKeyRoot = 0;
    MusicalMode targetMode = MusicalMode::Minor;
    PitchScaleMode pitchScaleMode = PitchScaleMode::ScaleConstrained;

    bool halfTime = false;
    bool doubleTime = false;

    // Creative Lock modes
    bool lockRhythm = false; // Keep rhythm timing, re-select slices/melody
    bool lockMelody = false; // Keep pitch contour, regenerate rhythm/slices
};

// Intelligent Generative Arrangement Engine ("ONE-CLICK FLIP").
// Produces musical, coherent, repeatable arrangements with history, undo/redo,
// favorites, A/B comparison, mutate, surprise-me, and lock modes.
class FlipEngine
{
public:
    FlipEngine() = default;

    // Full 10-step intelligent flip generation (deterministic for identical inputs + seed).
    FlipPattern generateFlip (const SliceBank& slices,
                              const FlipRequest& request,
                              uint64_t newRevisionId,
                              const FlipPattern* referencePattern = nullptr) const;

    // Mutate: evolves ~35% of unlocked events while preserving the core groove/motif.
    FlipPattern mutateFlip (const SliceBank& slices,
                            const FlipPattern& current,
                            const FlipRequest& request,
                            uint64_t newRevisionId) const;

    // Surprise Me: picks a bold new seed + adventurous musical variation within harmonic guardrails.
    FlipPattern surpriseMe (const SliceBank& slices,
                            const FlipRequest& request,
                            uint64_t newRevisionId) const;

    // History / Undo / Redo / Favorites / A-B Management
    void pushHistory (const FlipPattern& pattern, const juce::String& label = {});
    bool canUndo() const noexcept { return historyIndex > 0; }
    bool canRedo() const noexcept { return historyIndex >= 0 && historyIndex + 1 < static_cast<int> (history.size()); }
    const FlipPattern* undo();
    const FlipPattern* redo();
    const FlipPattern* jumpToHistory (int index);
    const std::vector<FlipSnapshot>& getHistory() const noexcept { return history; }
    int getHistoryIndex() const noexcept { return historyIndex; }

    void toggleFavoriteCurrent();
    bool isCurrentFavorite() const noexcept;
    std::vector<FlipSnapshot> getFavorites() const;

    // A/B Instant Comparison
    void storeSlot (int slotIndex, const FlipPattern& pattern); // 0 = A, 1 = B
    const FlipPattern* getSlot (int slotIndex) const noexcept;
    int getActiveSlot() const noexcept { return activeSlot; }
    void setActiveSlot (int slotIndex) noexcept { activeSlot = (slotIndex == 1) ? 1 : 0; }

private:
    struct CategorizedSlices
    {
        std::vector<int> usable;
        std::vector<int> anchors;
        std::vector<int> melodic;
        std::vector<int> fills;
        std::vector<float> usableWeights;
    };

    CategorizedSlices categorizeSlices (const SliceBank& bank) const;

    int pickMusicalSlice (const CategorizedSlices& pools,
                          const SliceBank& bank,
                          RhythmRole role,
                          int prevSliceIdx,
                          int anchorSliceIdx,
                          float variation,
                          DeterministicRng& rng) const;

    float pickMusicalPitchOffset (const StyleProfile& profile,
                                  const FlipRequest& req,
                                  RhythmRole role,
                                  int barIndex,
                                  float intensity,
                                  DeterministicRng& rng) const;

    RhythmGenerator rhythmGenerator;

    std::vector<FlipSnapshot> history;
    int historyIndex = -1;
    static constexpr size_t kMaxHistory = 64;

    FlipPattern slotA;
    FlipPattern slotB;
    bool hasSlotA = false;
    bool hasSlotB = false;
    int activeSlot = 0;
};

} // namespace flipdna
