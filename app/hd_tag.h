// Which movie picture each frame buffer holds (HD Movies). The game pastes a decoded movie picture straight into a frame buffer as
// 40 x 28 uploads of 16 x 16 pixels (rows 16..463 of the 640 x 480 picture, bit for bit; GS trace 2026-12-22). The MPEG HLE reports
// every picture it hands out, the GS wrapper hands every packet here, and a buffer whose uploads hash to a reported picture is
// tagged with it. Anything drawn clears the tags, so a tag means "this buffer is exactly that picture".
#pragma once

#include <cstddef>
#include <cstdint>

namespace kessen2::hdtag
{
    constexpr uint64_t kValid = 1ull << 63; // set in every tag: 0 = no picture
    constexpr int kWidth = 640, kShownRows = 448;

    // From the MPEG HLE (game thread): picture = (stream generation << 32) | number, pixels RGBA.
    void picture(uint64_t picture, const uint8_t *rgba, uint32_t width, uint32_t height);
    // Every GIF packet, in the order the GS gets it (game thread; path 1..3).
    void packet(int path, const uint8_t *data, size_t bytes);
    // The tag of the frame buffer at this FBP (DISPFB's base), or 0.
    uint64_t bufferTag(uint32_t fbp);
}
