#pragma once

#include "../core/SampleData.h"
#include "../core/Slice.h"
#include "../analysis/KeyDetector.h"
#include <vector>

namespace flipdna
{

struct ChopConfig
{
    ChopMode mode = ChopMode::Transient;
    GridDivision gridDivision = GridDivision::Sixteenth;
    double bpm = 120.0;
    float transientSensitivity = 0.55f;
    int maxSlices = 16;
    bool snapToZeroCrossing = true;
};

class SliceManager
{
public:
    SliceManager() = default;

    // Generates a complete SliceBank snapshot according to the requested ChopMode.
    SliceBankSnapshotPtr generateSlices (const SampleData& sample,
                                         const ChopConfig& config,
                                         uint64_t newRevisionId,
                                         const SliceBank* previousBank = nullptr) const;

    // Manual chop operations returning a new immutable SliceBank snapshot.
    SliceBankSnapshotPtr addMarker (const SampleData& sample,
                                    const SliceBank& current,
                                    int samplePosition,
                                    uint64_t newRevisionId) const;

    SliceBankSnapshotPtr moveMarker (const SampleData& sample,
                                     const SliceBank& current,
                                     int sliceIndex,
                                     int newStartSample,
                                     uint64_t newRevisionId) const;

    SliceBankSnapshotPtr deleteMarker (const SampleData& sample,
                                       const SliceBank& current,
                                       int sliceIndex,
                                       uint64_t newRevisionId) const;

    // Compute per-slice musical features (energy, attack, percussiveness, centroid, pitch class, usefulness).
    void analyzeSliceFeatures (const SampleData& sample, Slice& slice) const;

private:
    int findNearestZeroCrossing (const SampleData& sample, int targetSample, int searchRadius = 128) const;
    SliceBankSnapshotPtr buildBankFromStarts (const SampleData& sample,
                                              std::vector<int> starts,
                                              ChopMode mode,
                                              GridDivision gridDiv,
                                              uint64_t newRevisionId,
                                              const SliceBank* preserveEditsFrom = nullptr) const;

    KeyDetector keyDetector;
};

} // namespace flipdna
