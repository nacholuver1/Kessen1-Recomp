#pragma once

#include <cstdint>

// Widescreen 2D (setting wide_2d, on by default). The projection change widens only the 3D view; the game's flat 2D
// (HUD, menus, portraits, maps) is REGLIST draws in 640x448 screen coordinates, drawn with the GS's second context,
// and would be stretched with the picture. rewrite() narrows those draws toward the centre by (4/3) / shown aspect.
// Only Kessen I's battle HUD (banners, small map, portraits) goes to the screen's edges. The unit markers over troops keep their place. Screen-wide draws (clears,
// fades, movie frames) and the 3D picture's own sprites are left alone. docs/plan.md item 6.
namespace kessen2::wide2d
{
    void setEnabled(bool on);
    // The aspect the picture is shown at now (4/3 while a movie is pillarboxed: nothing is narrowed then).
    void setShownAspect(float aspect);
    // (4/3) / shown aspect, 1 at 4:3: the horizontal scale a 3D camera needs for the box now shown.
    float shownScale();

    // Once per guest VBlank (the diagnostics count by it).
    void vsync();

    // The packet to hand to the renderer: `data` itself, or a narrowed copy that stays valid until the next
    // call on the same thread. Whole GIF packets, sizeBytes a multiple of 16.
    const uint8_t *rewrite(int path, const uint8_t *data, uint32_t sizeBytes);
}
