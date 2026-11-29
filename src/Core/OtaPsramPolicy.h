#pragma once
/**
 * @file OtaPsramPolicy.h
 * @brief Memory-only admission policy for experimental remote A/B OTA.
 *
 * No ESP32 dependencies: the policy is host-testable. Only a complete image
 * may be staged. Paired firmware/SPIFFS and ZIP retain 1 MiB of PSRAM;
 * Nextion uses 400 KiB. Monolithic images need a contiguous free block.
 */
#include <stddef.h>

namespace OtaPsramPolicy {

constexpr size_t kReserveBytes = 1U * 1024U * 1024U; // Firmware/SPIFFS, ZIP
constexpr size_t kNextionReserveBytes = 400U * 1024U; // Nextion TFT only

inline bool canStageImage(size_t imageSize, size_t freeBytes,
                          size_t largestFreeBlock)
{
    if (imageSize == 0U || freeBytes <= kReserveBytes) return false;
    return imageSize <= freeBytes - kReserveBytes &&
           imageSize <= largestFreeBlock;
}


/** A fragmented image may still be safely pre-verified in bounded PSRAM chunks.
 *
 * Full-image pre-stage remains mandatory. Segmented staging accepts an
 * explicit Nextion-only reserve of 400 KiB; the default remains 1 MiB for
 * other OTA types. Every chunk is checked before HTTP GET.
 */
inline bool canStageSegmentedImage(size_t imageSize, size_t freeBytes,
                                   size_t largestFreeBlock, size_t chunkBytes,
                                   size_t reserveBytes = kReserveBytes)
{
    if (chunkBytes == 0U || imageSize == 0U ||
        freeBytes <= reserveBytes ||
        imageSize > freeBytes - reserveBytes) return false;
    const size_t requiredBlock = imageSize < chunkBytes ? imageSize : chunkBytes;
    return largestFreeBlock >= requiredBlock;
}

} // namespace OtaPsramPolicy
