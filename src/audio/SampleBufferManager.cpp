#include "SampleBufferManager.h"

namespace flipdna
{

void SampleBufferManager::publishSample (SampleSnapshotPtr sample)
{
    sampleChannel.publish (std::move (sample));
}

void SampleBufferManager::publishSlices (SliceBankSnapshotPtr slices)
{
    sliceChannel.publish (std::move (slices));
}

void SampleBufferManager::publishPattern (FlipPatternSnapshotPtr pattern)
{
    patternChannel.publish (std::move (pattern));
}

} // namespace flipdna
