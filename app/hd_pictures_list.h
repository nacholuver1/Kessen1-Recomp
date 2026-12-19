// HD Pictures allow-list (item 8a, stage 2): the sheets of Kessen I's disc the optional "HD Pictures" step may make a 2x
// copy of. Hash numbers and a category only (no game data). Each row is one picture exactly as the renderer names it:
// <texture hash>-<palette hash>-<TEX0 bits>; every row was observed in the replay dumps (work\replaytool\...\dumps) and
// is reproduced by the disc scanner (hd_disc) with exactly that full name, which the test run checks (a sheet whose name
// the scanner does not produce is skipped, never guessed).
//
// NOT on the list on purpose: terrain tiles and troop/cloud/ring/banner sprites (item 8b); the battle HUD sheets 285cffb8c53d94f6
// and 72495fb895ccc3fc (item 9b); the glyph atlas; the logo e13a83e2f9a401cf (not on the disc as a picture); the trees and
// scenery sheet 98cdfc957b58075 (alpha rule unsure); the 3D armour/face textures ae6bccff5e792ec7 and 79410103de5f8452 (they are a 3D model texture: scope of item 8b, kill-test finding); the seven orange rider/backdrop pictures (no category yet: lead decides).
#pragma once

#include <cstddef>
#include <cstdint>

namespace kessen2
{
    enum class HdCategory : uint8_t { Names, Plates, Menu, Parchment };

    struct HdPictureEntry
    {
        uint64_t texHash;
        uint64_t paletteHash;
        uint32_t tex0;      // the renderer's TEX0 bits (the 8 hex digits of the file name)
        uint16_t width, height; // the original sheet's size in texels (the pack's picture is exactly 2x)
        HdCategory category;
    };

    inline const char *hdCategoryName(HdCategory c)
    {
        switch (c)
        {
        case HdCategory::Names: return "names";
        case HdCategory::Plates: return "plates";
        case HdCategory::Menu: return "menu";
        default: return "parchment";
        }
    }

    inline constexpr HdPictureEntry kHdPictureList[] = {
        // officer name lists (4-bit 512x256, serif lettering)
        {0x442041106b2fbe9cull, 0xd9b6ccde23a966b8ull, 0x00002254, 512, 256, HdCategory::Names},
        {0xd5723b77ae552049ull, 0xd9b6ccde23a966b8ull, 0x00002254, 512, 256, HdCategory::Names},
        // side-select / formation plates: 1st 2nd 3rd, EAST WEST, number plates, D-pad
        {0xba58830ea5315a4dull, 0x13c94f01a15bbf7aull, 0x00002213, 256, 256, HdCategory::Plates},
        // title screen's PRESS START BUTTON / copyright strip
        {0xde91fd04b4f1dff3ull, 0x509318c55d0ab632ull, 0x00002213, 256, 256, HdCategory::Menu},
        // "A note from the creator" parchment pages
        {0x34c02724c366d5b6ull, 0xd51650e6cb893934ull, 0x00002213, 256, 256, HdCategory::Parchment},
        {0x445969b58c86a384ull, 0xd51650e6cb893934ull, 0x00002213, 256, 256, HdCategory::Parchment},
        {0x5e9e652d6e89da4dull, 0xd51650e6cb893934ull, 0x00002213, 256, 256, HdCategory::Parchment},
        {0x075596cf1ce51732ull, 0xd51650e6cb893934ull, 0x00002213, 256, 256, HdCategory::Parchment},
        {0xb6e464aec865b7cdull, 0xd51650e6cb893934ull, 0x00002213, 256, 256, HdCategory::Parchment},
        {0xd96ffc76228005ebull, 0xd51650e6cb893934ull, 0x00002213, 256, 256, HdCategory::Parchment},
    };
    inline constexpr size_t kHdPictureCount = sizeof kHdPictureList / sizeof kHdPictureList[0];
}
