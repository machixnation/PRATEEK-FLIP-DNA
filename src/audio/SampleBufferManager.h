#pragma once

#include "../core/SampleData.h"
#include "../core/Slice.h"
#include "../core/Pattern.h"
#include <array>
#include <atomic>
#include <memory>
#include <mutex>

namespace flipdna
{

// Lock-free reader / single-or-mutex-writer immutable snapshot publisher.
// Audio thread reads via getForAudioThread() using only an atomic index load + raw pointer read
// (zero locks, zero heap allocations, zero shared_ptr refcount atomic contention or destruction on audio thread).
// Writers rotate through a 16-slot ring buffer, guaranteeing older snapshots stay alive across
// many audio callbacks before reuse.
template <typename T>
class RealtimeSnapshotChannel
{
public:
    RealtimeSnapshotChannel()
    {
        for (auto& s : slots)
            s.reset();
    }

    void publish (std::shared_ptr<const T> newSnapshot)
    {
        std::lock_guard<std::mutex> lock (writeMutex);
        const uint32_t nextIdx = (currentIndex.load (std::memory_order_relaxed) + 1u) % kNumSlots;
        slots[nextIdx] = std::move (newSnapshot);
        currentIndex.store (nextIdx, std::memory_order_release);
    }

    // Safe to call from real-time audio thread (wait-free, no allocation, no refcount mutation).
    const T* getForAudioThread() const noexcept
    {
        const uint32_t idx = currentIndex.load (std::memory_order_acquire);
        return slots[idx].get();
    }

    // Safe to call from message/UI/background threads (returns owning shared_ptr).
    std::shared_ptr<const T> getSnapshot() const
    {
        std::lock_guard<std::mutex> lock (writeMutex);
        const uint32_t idx = currentIndex.load (std::memory_order_acquire);
        return slots[idx];
    }

private:
    static constexpr uint32_t kNumSlots = 32;
    std::array<std::shared_ptr<const T>, kNumSlots> slots;
    std::atomic<uint32_t> currentIndex { 0 };
    mutable std::mutex writeMutex;
};

class SampleBufferManager
{
public:
    SampleBufferManager() = default;

    void publishSample (SampleSnapshotPtr sample);
    void publishSlices (SliceBankSnapshotPtr slices);
    void publishPattern (FlipPatternSnapshotPtr pattern);

    const SampleData* getSampleAudioThread() const noexcept { return sampleChannel.getForAudioThread(); }
    const SliceBank* getSlicesAudioThread() const noexcept { return sliceChannel.getForAudioThread(); }
    const FlipPattern* getPatternAudioThread() const noexcept { return patternChannel.getForAudioThread(); }

    SampleSnapshotPtr getSampleSnapshot() const { return sampleChannel.getSnapshot(); }
    SliceBankSnapshotPtr getSlicesSnapshot() const { return sliceChannel.getSnapshot(); }
    FlipPatternSnapshotPtr getPatternSnapshot() const { return patternChannel.getSnapshot(); }

    uint64_t nextSampleRevision() noexcept { return ++sampleRevCounter; }
    uint64_t nextSliceRevision() noexcept { return ++sliceRevCounter; }
    uint64_t nextPatternRevision() noexcept { return ++patternRevCounter; }

private:
    RealtimeSnapshotChannel<SampleData> sampleChannel;
    RealtimeSnapshotChannel<SliceBank> sliceChannel;
    RealtimeSnapshotChannel<FlipPattern> patternChannel;

    std::atomic<uint64_t> sampleRevCounter { 1 };
    std::atomic<uint64_t> sliceRevCounter { 1 };
    std::atomic<uint64_t> patternRevCounter { 1 };
};

} // namespace flipdna
