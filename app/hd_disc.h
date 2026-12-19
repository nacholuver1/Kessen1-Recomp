// Kessen I disc texture scanner (item 8a, stage 1). Reads the game's picture file LINKDATA\ALLDATA.BIN straight off the
// player's disc (the ISO, an extracted disc folder, or the file itself), finds every paletted picture in it and gives
// each the name PCSX2's texture replacement uses for it: <texture hash>-<palette hash>-<PSM|TW<<6|TH<<10>.
// Plain C++ (standard library plus xxhash), no renderer or platform dependencies, so it is testable alone.
//
// The container layout ("layout A": ff ff 03|04 header, palette, indices) and the naming recipe follow Kessen II's
// scanner (app/hd_textures_disc.cpp, written for that game); this is fresh Kessen I code. Pictures of the other
// layouts (POL/STG *.SDF display lists, run-time palettes) are not covered: see work\review\disc-scanner-feasibility.md.
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace kessen2::hd_disc
{
    // How a 16-bit palette entry becomes the 32-bit colour the chip looks up (its alpha enters the palette hash).
    // The disc does not say which TEXA register values the game sets for a picture, so the default (Auto) picks by the
    // palette itself, a rule found on the 40 dumped pictures (all agree): a palette whose every non-zero entry has the
    // top bit set (STP) is read as Kessen II's does: alpha 0x80 for those, 0 for colour 0 (= TA0 0, TA1 0x80). A palette
    // that also has non-zero entries WITHOUT the top bit is a 15-bit-colour picture whose top bit means "clear":
    // alpha = top bit ? 0 : 0x80 (TA0 0x80, TA1 0).
    struct PaletteRule
    {
        enum Mode { Auto, K2, Texa } mode = Auto;
        uint8_t ta0 = 0x80, ta1 = 0; // Texa mode: alpha = (top bit set ? ta1 : ta0), forced to 0 when aem and the colour is 0
        bool aem = false;
    };

    struct Options
    {
        PaletteRule rule;
        bool alternates = true;  // Auto mode only: also compute the alternate names
        bool keepIndices = true; // keep the index picture of the first container of each name
        // Hostile-input bounds: the scan FAILS (error set) rather than grow past them. A real disc has ~700 containers
        // and ~40 MB retained; a crafted file of overlapping headers could otherwise ask for gigabytes.
        size_t maxContainers = 20000;
        uint64_t maxRetainedBytes = uint64_t(512) << 20; // indices + palettes + alternates + per-texture overhead
    };

    struct Texture
    {
        struct Alternate { std::string name; uint64_t paletteHash = 0; std::vector<uint32_t> palette; }; // palette: same layout as Texture::palette
        std::string name;            // "<texhash>-<palhash>-<tex0 bits>" (hex, no leading zeros, last part 8 digits); empty = not nameable
        uint64_t texHash = 0, paletteHash = 0;
        uint32_t tex0Bits = 0;       // PSM | TW << 6 | TH << 10
        int width = 0, height = 0;
        int psm = 0;                 // 0x13 = 8-bit, 0x14 = 4-bit
        int colours = 0;             // 16 or 256
        bool paletteIs16 = true;
        uint64_t containerOffset = 0; // of the header in ALLDATA.BIN
        uint64_t pixelOffset = 0;     // of the indices in ALLDATA.BIN
        // Other names the same picture gets when the game sets TEXA differently (Auto mode, 15-bit-colour palettes: AEM on,
        // or TA0 0x40). The disc cannot say which; a name that never occurs is never looked up, so all are harmless.
        std::vector<Alternate> alternates;
        int duplicateOf = -1;        // index of the first container with the same name (this one then holds no indices)
        std::vector<uint8_t> indices;   // width * height palette indices (empty for duplicates / when not kept)
        std::vector<uint32_t> palette;  // `colours` entries in lookup order, 0xAABBGGRR (alpha 0x80 = opaque)
    };

    struct Summary
    {
        size_t containers = 0;       // layout-A paletted containers found (incl. un-nameable shapes and duplicates)
        size_t named = 0, distinctNames = 0, distinctTexHashes = 0;
        size_t notNameable = 0;      // width or height not a power of two (50x192, 768x448...): the renderer's name is unknown
        uint64_t bytesRead = 0;      // windows overlap, so this exceeds the file size a little
        uint64_t retainedBytes = 0;  // approximate memory held by the result
        double seconds = 0;
        std::map<std::string, size_t> shapes; // "256x256 8-bit" -> count
        std::string source;          // what was read, for the log
    };

    // `source`: a disc image (.iso, 2048-byte sectors; walks the volume descriptors, needs a primary one with 2048-byte
    // blocks; extended-attribute blocks are honoured, interleaved or multi-extent files are rejected), a folder holding
    // LINKDATA\ALLDATA.BIN (exact name, optional ";1"; ambiguous matches rejected), or ALLDATA.BIN itself.
    // The file is read in 16 MB windows; the whole 180 MB is never in memory. False with `error` set on failure.
    bool scanDisc(const std::filesystem::path &source, const Options &opt, std::vector<Texture> &out, Summary &summary,
                  std::string &error);

    // The texture as 8-bit RGBA (width * height * 4), alpha as the palette has it (0x80 opaque), like the renderer's dump.
    void flattenRgba(const Texture &t, std::vector<uint8_t> &rgba);
    // The same with another palette of this texture (an Alternate's).
    void flattenRgba(const Texture &t, const std::vector<uint32_t> &palette, std::vector<uint8_t> &rgba);
}
