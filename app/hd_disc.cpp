// See hd_disc.h. Layout A of the Kessen I disc (16-byte aligned; the same container as Kessen II's "layout A"):
//   ff ff <3: 8-bit, 4: 4-bit> <ff|00> ?? ?? u16 width, u16 height, u16 ?, u16 colours, u16 palette size in qwords,
//   then the palette (16-bit entries) and the indices (4-bit: low nibble first). When byte 3 is 0 and the palette is
//   32-bit, palette and indices sit inside ready-made upload packets (palette at +0x30, indices 0x40 after it).
// The name is PCSX2's (GSTextureCache::HashCacheKey / HashTextureLevel): XXH3-64 over the picture as it sits in the
// chip's memory (whole blocks left to right, top down, each block in the chip's texel order: 16x16 at 8 bits, 32x16
// at 4 bits; a picture smaller than a block is hashed as plain one-byte indices), XXH3-64 over the 32-bit palette,
// and PSM | TW << 6 | TH << 10.
#include "hd_disc.h"
#include "gs_column_tables.h"

#define XXH_INLINE_ALL
#include "xxhash.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <set>

namespace fs = std::filesystem;

namespace kessen2::hd_disc
{
    namespace
    {
        constexpr uint64_t kSector = 2048;
        constexpr size_t kWindow = size_t(16) << 20;  // bytes whose containers one pass starts
        constexpr size_t kOverlap = size_t(2) << 20;  // more than the biggest container (1024x1024 8-bit + headers)

        uint16_t u16(const uint8_t *p) { uint16_t v; std::memcpy(&v, p, 2); return v; }
        uint32_t u32(const uint8_t *p) { uint32_t v; std::memcpy(&v, p, 4); return v; }

        int log2Exact(int v)
        {
            for (int i = 3; i <= 10; ++i)
                if (v == 1 << i)
                    return i;
            return -1;
        }

        // A 16-byte GIF tag in IMAGE mode: its length in bytes, else 0.
        size_t imageTag(const uint8_t *p) { return p[7] == 0x08 ? size_t(u16(p) & 0x7fff) * 16 : 0; }

        // The pixels as the chip stores them (see the file comment).
        void asStored(const uint8_t *indices, int w, int h, bool four, std::vector<uint8_t> &out)
        {
            const int bw = four ? 32 : 16, bh = 16;
            out.assign(size_t(w) * size_t(h) / (four ? 2 : 1), 0);
            size_t block = 0;
            for (int by = 0; by < h; by += bh)
                for (int bx = 0; bx < w; bx += bw, block += 256)
                    for (int y = 0; y < bh; ++y)
                        for (int x = 0; x < bw; ++x)
                        {
                            const uint8_t v = indices[size_t(by + y) * size_t(w) + size_t(bx + x)];
                            if (four)
                            {
                                const int n = gs::columnTable4[y][x];
                                out[block + size_t(n / 2)] |= uint8_t(v << (4 * (n & 1)));
                            }
                            else
                                out[block + gs::columnTable8[y][x]] = v;
                        }
        }

        // A palette with a non-zero entry that lacks the top bit is a 15-bit-colour one (see PaletteRule, Auto).
        bool isClearTop(const uint8_t *src, int colours)
        {
            for (int i = 0; i < colours; ++i)
            {
                const uint16_t c = u16(src + i * 2);
                if (c && !(c & 0x8000))
                    return true;
            }
            return false;
        }

        // One palette entry as the chip's 32-bit colour (0xAABBGGRR), in lookup order.
        void paletteEntries(const uint8_t *src, int colours, bool is16, const PaletteRule &rule, uint32_t *out)
        {
            const bool clearTop = is16 && isClearTop(src, colours);
            const PaletteRule::Mode mode = rule.mode;
            for (int i = 0; i < colours; ++i)
            {
                const int j = colours == 256 ? (i & 0xe7) | ((i & 0x08) << 1) | ((i & 0x10) >> 1) : i;
                if (!is16)
                {
                    out[i] = u32(src + j * 4);
                    continue;
                }
                const uint16_t c = u16(src + j * 2);
                uint32_t a;
                if (mode == PaletteRule::K2)
                    a = c ? 0x80 : 0;
                else if (mode == PaletteRule::Texa)
                {
                    // PCSX2 Expand16To32 / GSClut: TA1 when the top bit is set (even for 0x8000 with AEM), else TA0,
                    // or 0 for an all-zero entry when AEM is on
                    a = (c & 0x8000) ? rule.ta1 : (!rule.aem || c) ? rule.ta0 : 0;
                }
                else
                    a = clearTop ? ((c & 0x8000) ? 0 : 0x80) : (c ? 0x80 : 0);
                out[i] = uint32_t((c & 0x1f) << 3) | uint32_t((c & 0x3e0) << 6) | uint32_t((c & 0x7c00) << 9) | (a << 24);
            }
        }

        // ---- reading the disc ----

        struct Source
        {
            std::ifstream f;
            uint64_t base = 0, size = 0; // the file's place in the stream
        };

        struct DirEntry
        {
            std::string name; // upper case, with any ";1"
            bool dir = false;
            bool unsupported = false; // interleaved or multi-extent
            uint64_t start = 0;       // byte offset of the data (extended-attribute blocks skipped)
            uint32_t size = 0;
        };

        std::string upper(std::string s)
        {
            for (char &c : s)
                c = char(std::toupper(static_cast<unsigned char>(c)));
            return s;
        }

        // One ISO 9660 directory record (`len` bytes at p, already bounds-checked, len >= 34).
        void parseRecord(const uint8_t *p, DirEntry &e)
        {
            const uint8_t ea = p[1], flags = p[25], unitSize = p[26], gap = p[27];
            e.start = (uint64_t(u32(p + 2)) + ea) * kSector;
            e.size = u32(p + 10);
            e.dir = (flags & 2) != 0;
            e.unsupported = (flags & 0x80) != 0 || unitSize != 0 || gap != 0;
        }

        bool readDir(std::ifstream &f, uint64_t imageSize, const DirEntry &d, std::vector<DirEntry> &out, std::string &error)
        {
            if (d.unsupported)
            {
                error = "a disc directory is interleaved or multi-extent (not supported)";
                return false;
            }
            if (!d.size || d.size > (1u << 20) || d.start + d.size > imageSize)
            {
                error = "cannot read a disc directory (outside the image)";
                return false;
            }
            std::vector<uint8_t> dir(d.size);
            f.clear();
            f.seekg(std::streamoff(d.start));
            if (!f.read(reinterpret_cast<char *>(dir.data()), std::streamsize(d.size)))
            {
                error = "cannot read a disc directory";
                return false;
            }
            for (size_t pos = 0; pos + 34 <= dir.size();)
            {
                const uint8_t len = dir[pos];
                if (len == 0)
                {
                    pos = (pos / kSector + 1) * kSector;
                    continue;
                }
                const uint8_t nameLen = dir[pos + 32];
                if (len >= 34 && pos + len <= dir.size() && 33u + nameLen <= len && nameLen > 0 && dir[pos + 33] > 1)
                {
                    DirEntry e;
                    e.name = upper(std::string(reinterpret_cast<const char *>(&dir[pos + 33]), nameLen));
                    parseRecord(&dir[pos], e);
                    out.push_back(std::move(e));
                }
                pos += len;
            }
            return true;
        }

        bool isAllData(const std::string &upperName) { return upperName == "ALLDATA.BIN" || upperName == "ALLDATA.BIN;1"; }

        // Finds LINKDATA/ALLDATA.BIN inside an ISO 9660 image.
        bool findInIso(std::ifstream &f, uint64_t imageSize, uint64_t &offset, uint64_t &size, std::string &error)
        {
            // volume descriptors: from sector 16 until the terminator (type 255); the primary one is type 1
            uint8_t vd[kSector], pvd[kSector];
            bool havePvd = false, terminated = false;
            for (uint64_t n = 0; n < 64 && !terminated; ++n)
            {
                if ((16 + n + 1) * kSector > imageSize)
                    break;
                f.clear();
                f.seekg(std::streamoff((16 + n) * kSector));
                if (!f.read(reinterpret_cast<char *>(vd), sizeof vd) || std::memcmp(vd + 1, "CD001", 5) != 0)
                {
                    error = n == 0 ? "not an ISO 9660 image (2048-byte sectors)" : "malformed ISO 9660 volume descriptor";
                    return false;
                }
                if (vd[0] == 255)
                    terminated = true;
                else if (vd[0] == 1 && !havePvd)
                {
                    if (vd[6] != 1)
                    {
                        error = "unsupported primary volume descriptor version";
                        return false;
                    }
                    if (u16(vd + 128) != kSector)
                    {
                        error = "ISO logical block size is not 2048";
                        return false;
                    }
                    std::memcpy(pvd, vd, sizeof pvd);
                    havePvd = true;
                }
            }
            if (!terminated || !havePvd)
            {
                error = !terminated ? "ISO volume descriptor list has no terminator" : "ISO has no primary volume descriptor";
                return false;
            }
            DirEntry rootEntry;
            parseRecord(pvd + 156, rootEntry);
            std::vector<DirEntry> root;
            if (!readDir(f, imageSize, rootEntry, root, error))
                return false;
            const DirEntry *linkdata = nullptr;
            for (const DirEntry &d : root)
                if (d.dir && d.name == "LINKDATA")
                {
                    if (linkdata)
                    {
                        error = "more than one LINKDATA directory on the disc";
                        return false;
                    }
                    linkdata = &d;
                }
            if (!linkdata)
            {
                error = "LINKDATA\\ALLDATA.BIN not found on the disc";
                return false;
            }
            std::vector<DirEntry> sub;
            if (!readDir(f, imageSize, *linkdata, sub, error))
                return false;
            const DirEntry *file = nullptr;
            for (const DirEntry &e : sub)
                if (!e.dir && isAllData(e.name))
                {
                    if (file)
                    {
                        error = "more than one ALLDATA.BIN in LINKDATA";
                        return false;
                    }
                    file = &e;
                }
            if (!file)
            {
                error = "LINKDATA\\ALLDATA.BIN not found on the disc";
                return false;
            }
            if (file->unsupported)
            {
                error = "ALLDATA.BIN is interleaved or multi-extent on this disc (not supported)";
                return false;
            }
            if (file->start + file->size > imageSize)
            {
                error = "ALLDATA.BIN extends past the end of the image";
                return false;
            }
            offset = file->start;
            size = file->size;
            return true;
        }

        bool openSource(const fs::path &path, Source &s, std::string &error)
        {
            std::error_code ec;
            fs::path file = path;
            bool iso = false;
            if (fs::is_directory(path, ec))
            {
                // an extracted disc folder: LINKDATA\ALLDATA.BIN, any letter case, exact name (optional ";1")
                file.clear();
                int dirs = 0, files = 0;
                for (const auto &d : fs::directory_iterator(path, ec))
                    if (d.is_directory() && upper(d.path().filename().string()) == "LINKDATA")
                    {
                        ++dirs;
                        std::error_code ec2;
                        for (const auto &e : fs::directory_iterator(d.path(), ec2))
                            if (e.is_regular_file() && isAllData(upper(e.path().filename().string())))
                            {
                                ++files;
                                file = e.path();
                            }
                    }
                if (dirs > 1 || files > 1)
                {
                    error = "ambiguous: more than one LINKDATA folder or ALLDATA.BIN in that folder";
                    return false;
                }
                if (file.empty())
                {
                    error = "no LINKDATA\\ALLDATA.BIN in that folder";
                    return false;
                }
            }
            else
            {
                const std::string ext = upper(path.extension().string());
                iso = ext == ".ISO" || ext == ".IMG";
            }
            s.f.open(file, std::ios::binary);
            if (!s.f)
            {
                error = "cannot open " + file.string();
                return false;
            }
            const uint64_t total = fs::file_size(file, ec);
            if (ec)
            {
                error = "cannot get the size of " + file.string();
                return false;
            }
            if (iso)
                return findInIso(s.f, total, s.base, s.size, error);
            s.base = 0;
            s.size = total;
            return true;
        }
    }

    bool scanDisc(const fs::path &source, const Options &opt, std::vector<Texture> &out, Summary &summary, std::string &error)
    {
        const auto t0 = std::chrono::steady_clock::now();
        out.clear();
        summary = Summary();
        Source src;
        if (!openSource(source, src, error))
            return false;
        summary.source = source.string();

        std::vector<uint8_t> buf, indices, stored;
        std::map<std::string, int> firstOf;
        std::set<uint64_t> texHashes;
        std::string failure; // set by the container step when a bound is hit; the scan then stops

        // One container: header at buf[o], `size` bytes valid. Appends to `out` when it is a paletted container.
        auto container = [&](const uint8_t *data, size_t size, size_t o, uint64_t fileOffset)
        {
            if (!failure.empty())
                return;
            const uint8_t *p = data + o;
            if (p[0] != 0xff || p[1] != 0xff || (p[2] != 3 && p[2] != 4))
                return;
            const int w = u16(p + 6), h = u16(p + 8), colours = u16(p + 12), qwords = u16(p + 14);
            const bool four = p[2] == 4;
            const size_t clutBytes = size_t(qwords) * 16;
            if (colours != (four ? 16 : 256) || (clutBytes != size_t(colours) * 2 && clutBytes != size_t(colours) * 4) ||
                w < 8 || w > 1024 || h < 8 || h > 1024)
                return;
            const size_t pixelBytes = (size_t(w) * size_t(h) + (four ? 1 : 0)) / (four ? 2 : 1); // 4-bit: round up
            // wrapper marker: header byte 3 is 0 for upload-packet wrapped containers (ff = plain, see hd_textures_disc.cpp)
            const bool wrapped = p[3] == 0 && clutBytes == size_t(colours) * 4 && o + 0x30 <= size && imageTag(p + 0x20) >= clutBytes;
            const size_t clutAt = o + (wrapped ? 0x30 : 0x10);
            const size_t pixelsAt = clutAt + clutBytes + (wrapped ? 0x40 : 0);
            if (pixelsAt + pixelBytes > size)
                return;
            if (wrapped && imageTag(data + pixelsAt - 16) < pixelBytes)
                return;

            if (summary.containers >= opt.maxContainers)
            {
                failure = "too many containers (limit " + std::to_string(opt.maxContainers) + "): not a real disc file";
                return;
            }
            Texture t;
            t.width = w;
            t.height = h;
            t.psm = four ? 0x14 : 0x13;
            t.colours = colours;
            t.paletteIs16 = clutBytes == size_t(colours) * 2;
            t.containerOffset = fileOffset;
            t.pixelOffset = fileOffset + (pixelsAt - o);
            ++summary.containers;
            char shape[48];
            std::snprintf(shape, sizeof shape, "%dx%d %d-bit", w, h, four ? 4 : 8);
            ++summary.shapes[shape];

            const int tw = log2Exact(w), th = log2Exact(h);
            const uint8_t *pixels = data + pixelsAt;
            const size_t texels = size_t(w) * size_t(h);
            constexpr uint64_t kOverhead = 512; // a Texture, its name strings and map nodes, roughly
            auto retain = [&](uint64_t bytes) -> bool
            {
                summary.retainedBytes += bytes;
                if (summary.retainedBytes > opt.maxRetainedBytes)
                {
                    failure = "result would exceed the memory limit (" + std::to_string(opt.maxRetainedBytes >> 20) + " MB): not a real disc file";
                    return false;
                }
                return true;
            };
            if (tw < 0 || th < 0)
            {
                ++summary.notNameable; // not a texture size the game can upload as is; kept for the census only
                if (opt.keepIndices) // (without indices there is nothing to decode: no palette or index expansion)
                {
                    t.palette.resize(size_t(colours));
                    paletteEntries(data + clutAt, colours, t.paletteIs16, opt.rule, t.palette.data());
                    t.indices.resize(texels);
                    if (four)
                        for (size_t i = 0; i < texels; ++i)
                            t.indices[i] = (pixels[i / 2] >> (4 * (i & 1))) & 15;
                    else
                        std::memcpy(t.indices.data(), pixels, texels);
                }
                if (!retain(kOverhead + t.palette.size() * 4 + t.indices.size()))
                    return;
                out.push_back(std::move(t));
                return;
            }
            indices.resize(texels);
            if (four)
                for (size_t i = 0; i < texels; ++i)
                    indices[i] = (pixels[i / 2] >> (4 * (i & 1))) & 15;
            else
                std::memcpy(indices.data(), pixels, texels);
            t.palette.resize(size_t(colours));
            paletteEntries(data + clutAt, colours, t.paletteIs16, opt.rule, t.palette.data());
            // PCSX2: a picture smaller than a block is hashed as plain one-byte indices
            const bool small = w < (four ? 32 : 16) || h < 16;
            if (!small)
                asStored(indices.data(), w, h, four, stored);
            const std::vector<uint8_t> &hashed = small ? indices : stored;
            t.texHash = XXH3_64bits(hashed.data(), hashed.size());
            t.paletteHash = XXH3_64bits(t.palette.data(), size_t(colours) * 4);
            if (opt.alternates && opt.rule.mode == PaletteRule::Auto && t.paletteIs16 && isClearTop(data + clutAt, colours))
            {
                std::vector<uint32_t> altPal(static_cast<size_t>(colours), 0u);
                std::set<uint64_t> have{t.paletteHash};
                for (const uint8_t ta0 : {uint8_t(0x80), uint8_t(0x40)})
                    for (const bool aem : {false, true})
                    {
                        PaletteRule r;
                        r.mode = PaletteRule::Texa;
                        r.ta0 = ta0, r.ta1 = 0, r.aem = aem;
                        paletteEntries(data + clutAt, colours, true, r, altPal.data());
                        const uint64_t ph = XXH3_64bits(altPal.data(), size_t(colours) * 4);
                        if (have.insert(ph).second)
                        {
                            Texture::Alternate a;
                            a.paletteHash = ph;
                            a.palette = altPal;
                            t.alternates.push_back(std::move(a));
                        }
                    }
            }
            t.tex0Bits = uint32_t(t.psm) | uint32_t(tw << 6) | uint32_t(th << 10);
            char name[64];
            std::snprintf(name, sizeof name, "%llx-%llx-%08x", static_cast<unsigned long long>(t.texHash),
                          static_cast<unsigned long long>(t.paletteHash), unsigned(t.tex0Bits));
            t.name = name;
            for (Texture::Alternate &a : t.alternates)
            {
                std::snprintf(name, sizeof name, "%llx-%llx-%08x", static_cast<unsigned long long>(t.texHash),
                              static_cast<unsigned long long>(a.paletteHash), unsigned(t.tex0Bits));
                a.name = name;
            }
            ++summary.named;
            texHashes.insert(t.texHash);
            const auto it = firstOf.find(t.name);
            if (it == firstOf.end())
            {
                firstOf[t.name] = int(out.size());
                if (opt.keepIndices)
                    t.indices = indices;
            }
            else
                t.duplicateOf = it->second;
            if (!retain(kOverhead + t.palette.size() * 4 + t.indices.size() + t.alternates.size() * (kOverhead + size_t(colours) * 4)))
                return;
            out.push_back(std::move(t));
        };

        for (uint64_t at = 0; at + 16 <= src.size; at += kWindow)
        {
            const uint64_t want = std::min<uint64_t>(kWindow + kOverlap, src.size - at);
            buf.resize(size_t(want));
            src.f.clear();
            src.f.seekg(std::streamoff(src.base + at));
            if (!src.f.read(reinterpret_cast<char *>(buf.data()), std::streamsize(want)))
            {
                error = "read error at offset " + std::to_string(at);
                return false;
            }
            summary.bytesRead += want;
            const size_t last = std::min<size_t>(kWindow, size_t(want));
            for (size_t o = 0; o + 16 <= last && failure.empty(); o += 16)
                container(buf.data(), buf.size(), o, at + o);
            if (!failure.empty())
            {
                error = failure;
                out.clear();
                return false;
            }
        }
        summary.distinctNames = firstOf.size();
        summary.distinctTexHashes = texHashes.size();
        summary.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        return true;
    }

    void flattenRgba(const Texture &t, std::vector<uint8_t> &rgba)
    {
        flattenRgba(t, t.palette, rgba);
    }

    void flattenRgba(const Texture &t, const std::vector<uint32_t> &palette, std::vector<uint8_t> &rgba)
    {
        const size_t texels = size_t(t.width) * size_t(t.height);
        rgba.assign(texels * 4, 0);
        if (t.indices.size() != texels || palette.size() != size_t(t.colours))
            return;
        for (size_t i = 0; i < texels; ++i)
        {
            const uint32_t c = palette[t.indices[i]];
            rgba[i * 4] = uint8_t(c);
            rgba[i * 4 + 1] = uint8_t(c >> 8);
            rgba[i * 4 + 2] = uint8_t(c >> 16);
            rgba[i * 4 + 3] = uint8_t(c >> 24);
        }
    }
}
