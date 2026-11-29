#pragma once
/**
 * @file OtaPsramPolicy.h
 * @brief Memory-only admission policy for experimental remote A/B OTA.
 *
 * No ESP32 dependencies: the policy is host-testable. Only a complete image
 * may be staged, leaving at least 1 MiB of PSRAM free for system services.
 * Monolithic image allocations also need a contiguous free block.
 */
#include <stddef.h>

namespace OtaPsramPolicy {

constexpr size_t kReserveBytes = 1U * 1024U * 1024U; // All OTA targets

inline bool canStageImage(size_t imageSize, size_t freeBytes,
                          size_t largestFreeBlock)
{
    if (imageSize == 0U || freeBytes <= kReserveBytes) return false;
    return imageSize <= freeBytes - kReserveBytes &&
           imageSize <= largestFreeBlock;
}


/** A fragmented image may still be safely pre-verified in bounded PSRAM chunks.
 *
 * The same 1 MiB reserve applies to all image types. The full-image
 * pre-stage requirement is unchanged; only the contiguous-block requirement
 * is reduced to one chunk at a time. Every chunk is checked before HTTP GET.
 */
inline bool canStageSegmentedImage(size_t imageSize, size_t freeBytes,
                                   size_t largestFreeBlock, size_t chunkBytes)
{
    if (chunkBytes == 0U || imageSize == 0U ||
        freeBytes <= kReserveBytes ||
        imageSize > freeBytes - kReserveBytes) return false;
    const size_t requiredBlock = imageSize < chunkBytes ? imageSize : chunkBytes;
    return largestFreeBlock >= requiredBlock;
}

} // namespace OtaPsramPolicy
