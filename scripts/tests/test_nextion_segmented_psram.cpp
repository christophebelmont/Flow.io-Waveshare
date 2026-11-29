// Host-side regression test: g++ -std=c++17 -Isrc
// scripts/tests/test_nextion_segmented_psram.cpp -o /tmp/test-nextion-psram
// && /tmp/test-nextion-psram
#include "Core/OtaPsramPolicy.h"

#include <cassert>
#include <cstdio>

int main()
{
    constexpr size_t KiB = 1024U;
    constexpr size_t MiB = 1024U * KiB;
    constexpr size_t kChunk = 64U * KiB;

    // Realistic TFT size: enough aggregate PSRAM but no multi-MiB block.
    const size_t tft = 3952708U;
    assert(!OtaPsramPolicy::canStageImage(tft, 7U * MiB, 128U * KiB));
    assert(OtaPsramPolicy::canStageSegmentedImage(
        tft, 7U * MiB, 128U * KiB, kChunk));

    // Smaller packed TFT should also pass a fragmented 5.5 MiB free heap.
    assert(OtaPsramPolicy::canStageSegmentedImage(
        3U * MiB, 5632U * KiB, 128U * KiB, kChunk));

    // Nextion alone uses 400 KiB; paired firmware/SPIFFS and ZIP keep 1 MiB.
    static_assert(OtaPsramPolicy::kNextionReserveBytes == 400U * KiB);
    static_assert(OtaPsramPolicy::kReserveBytes == 1U * MiB);
    // 4 MiB staged + exactly 400 KiB spare: accepted; one byte less: rejected.
    const size_t justEnough = 4U * MiB + 400U * KiB;
    assert(OtaPsramPolicy::canStageSegmentedImage(
        4U * MiB, justEnough, 64U * KiB, kChunk,
        OtaPsramPolicy::kNextionReserveBytes));
    assert(!OtaPsramPolicy::canStageSegmentedImage(
        4U * MiB, justEnough - 1U, 64U * KiB, kChunk,
        OtaPsramPolicy::kNextionReserveBytes));
    assert(!OtaPsramPolicy::canStageSegmentedImage(
        4U * MiB, justEnough, 32U * KiB, kChunk,
        OtaPsramPolicy::kNextionReserveBytes)); // Cannot allocate 64 KiB.
    assert(!OtaPsramPolicy::canStageSegmentedImage(
        1U * MiB, 400U * KiB, 1U * MiB, kChunk,
        OtaPsramPolicy::kNextionReserveBytes));
    // Default segmented admission still uses the shared 1 MiB:
    assert(!OtaPsramPolicy::canStageSegmentedImage(
        4U * MiB, justEnough, 64U * KiB, kChunk));
    assert(OtaPsramPolicy::canStageSegmentedImage(
        4U * MiB, 5U * MiB, 64U * KiB, kChunk));
    assert(!OtaPsramPolicy::canStageSegmentedImage(
        4U * MiB, 5U * MiB - 1U, 64U * KiB, kChunk));
    assert(!OtaPsramPolicy::canStageSegmentedImage(
        1U * MiB, 1U * MiB, 1U * MiB, kChunk));
    assert(OtaPsramPolicy::canStageImage(
        4U * MiB, 5U * MiB, 4U * MiB)); // ZIP monolithic admission
    assert(!OtaPsramPolicy::canStageImage(
        4U * MiB, 5U * MiB - 1U, 4U * MiB));

    // Chunk must still be individually allocatable.
    assert(!OtaPsramPolicy::canStageSegmentedImage(
        tft, 7U * MiB, 32U * KiB, kChunk));

    // Handle sizes below one chunk and invalid zero sizes.
    assert(OtaPsramPolicy::canStageSegmentedImage(
        32U * KiB, 3U * MiB, 32U * KiB, kChunk));
    assert(!OtaPsramPolicy::canStageSegmentedImage(
        0U, 7U * MiB, 7U * MiB, kChunk));
    assert(!OtaPsramPolicy::canStageSegmentedImage(
        tft, 7U * MiB, 7U * MiB, 0U));

    std::puts("PASS: Nextion 400 KiB reserve with 64 KiB chunks; "
              "firmware/SPIFFS and ZIP retain 1 MiB");
    return 0;
}
