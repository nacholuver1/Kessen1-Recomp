// Test for app/hd_disc.cpp (item 8a stage 1): scans the disc and compares with the replay's texture dumps.
// Build (from the project folder): tools\build_test_hd_disc.bat   Run:
//   test_hd_disc.exe <iso|folder|ALLDATA.BIN> <dumps folder> [--rule auto|k2|texa] [--ta0 N] [--ta1 N] [--aem]
// Dump names are <texhash>-<palettehash>-<TEX0 bits>.png (kzgs_replay --dump-textures).
#include "hd_disc.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <random>
#include <set>
#include <string>

namespace fs = std::filesystem;
using namespace kessen2::hd_disc;


// ---------------------------------------------------------------------------------------------------------------
// Hostile / malformed input checks on synthetic data (scratch files under the temp folder). MET / NOT MET each.
namespace
{
    int g_notMet = 0;
    void check(const char *what, bool ok)
    {
        std::printf("  %-78s %s\n", what, ok ? "MET" : "NOT MET");
        g_notMet += !ok;
        std::fflush(stdout);
    }

    void put16(std::vector<uint8_t> &v, size_t at, uint32_t x) { v[at] = uint8_t(x); v[at + 1] = uint8_t(x >> 8); }
    void put32(std::vector<uint8_t> &v, size_t at, uint32_t x) { put16(v, at, x & 0xffff); put16(v, at + 2, x >> 16); }

    // A layout-A container (16-bit palette), 16-byte aligned; `cut` bytes are removed from its end.
    std::vector<uint8_t> container(int w, int h, bool four, size_t cut = 0, uint16_t pal0 = 0x8001)
    {
        const int colours = four ? 16 : 256;
        const size_t px = (size_t(w) * h + (four ? 1 : 0)) / (four ? 2 : 1);
        std::vector<uint8_t> v(16 + size_t(colours) * 2 + px, 0);
        v[0] = v[1] = 0xff; v[2] = four ? 4 : 3; v[3] = 0xff;
        put16(v, 6, w); put16(v, 8, h); put16(v, 12, colours); put16(v, 14, colours * 2 / 16);
        for (int i = 0; i < colours; ++i)
            put16(v, 16 + size_t(i) * 2, i ? 0x8000 | i : pal0);
        for (size_t i = 0; i < px; ++i)
            v[16 + size_t(colours) * 2 + i] = uint8_t(i * 7 + 1);
        v.resize(v.size() - cut);
        return v;
    }
    void pad16(std::vector<uint8_t> &v) { while (v.size() % 16) v.push_back(0); }

    bool writeFile(const fs::path &p, const std::vector<uint8_t> &v)
    {
        fs::create_directories(p.parent_path());
        std::ofstream f(p, std::ios::binary);
        f.write(reinterpret_cast<const char *>(v.data()), std::streamsize(v.size()));
        return bool(f);
    }

    // a directory record
    std::vector<uint8_t> rec(const std::string &name, uint32_t lba, uint32_t size, uint8_t flags, uint8_t ea = 0, uint8_t gap = 0)
    {
        std::vector<uint8_t> r(33 + name.size() + ((name.size() & 1) ? 0 : 1), 0);
        r[0] = uint8_t(r.size());
        r[1] = ea;
        put32(r, 2, lba);
        put32(r, 10, size);
        r[25] = flags;
        r[27] = gap;
        r[32] = uint8_t(name.size());
        std::memcpy(&r[33], name.data(), name.size());
        return r;
    }

    struct IsoSpec
    {
        std::vector<std::vector<uint8_t>> descriptors; // each 2048 bytes, placed from sector 16 (default: PVD + terminator)
        std::vector<std::string> fileNames{"ALLDATA.BIN;1"};
        uint8_t fileFlags = 0, fileEa = 0, fileGap = 0;
        uint16_t blockSize = 2048;
        bool bootFirst = false, noTerminator = false;
    };

    // Image: sectors 0-15 empty, 16.. descriptors, then root dir (sector R), LINKDATA dir (R+1), file data from R+2.
    std::vector<uint8_t> makeIso(const IsoSpec &sp, const std::vector<uint8_t> &data)
    {
        const uint32_t R = 16 + 3 + 1; // room for up to 3 descriptors + 1 spare
        std::vector<uint8_t> img(size_t(R + 2) * 2048, 0);
        auto desc = [&](uint8_t type, uint8_t version) {
            std::vector<uint8_t> d(2048, 0);
            d[0] = type; std::memcpy(&d[1], "CD001", 5); d[6] = version;
            return d;
        };
        std::vector<std::vector<uint8_t>> ds;
        if (sp.bootFirst)
            ds.push_back(desc(0, 1));
        auto pvd = desc(1, 1);
        put16(pvd, 128, sp.blockSize);
        const auto root = rec(std::string(1, '\0'), R, 2048, 2);
        std::memcpy(&pvd[156], root.data(), root.size());
        ds.push_back(pvd);
        if (!sp.noTerminator)
            ds.push_back(desc(255, 1));
        for (size_t i = 0; i < ds.size(); ++i)
            std::memcpy(&img[(16 + i) * 2048], ds[i].data(), 2048);
        auto put = [&](uint32_t sector, const std::vector<std::vector<uint8_t>> &recs) {
            size_t at = size_t(sector) * 2048;
            for (const auto &r : recs) { std::memcpy(&img[at], r.data(), r.size()); at += r.size(); }
        };
        put(R, {rec(std::string(1, '\0'), R, 2048, 2), rec(std::string(1, '\1'), R, 2048, 2), rec("LINKDATA", R + 1, 2048, 2)});
        std::vector<std::vector<uint8_t>> sub{rec(std::string(1, '\0'), R + 1, 2048, 2), rec(std::string(1, '\1'), R, 2048, 2)};
        for (const auto &n : sp.fileNames)
            sub.push_back(rec(n, R + 2, uint32_t(data.size()), sp.fileFlags, sp.fileEa, sp.fileGap));
        put(R + 1, sub);
        // data starts one sector later when the file has an extended-attribute block
        img.resize(img.size() + size_t(sp.fileEa) * 2048, 0);
        img.insert(img.end(), data.begin(), data.end());
        img.resize((img.size() + 2047) / 2048 * 2048, 0);
        return img;
    }

    bool scan(const fs::path &p, std::vector<Texture> &t, Summary &s, std::string &err, Options o = Options())
    {
        return scanDisc(p, o, t, s, err);
    }
}

static int runHostileChecks()
{
    std::printf("\nHOSTILE-INPUT CHECKS (synthetic data)\n");
    // a directory of our own per invocation (concurrent runs and unrelated folders are never touched); only it is removed
    std::random_device rd;
    char uniq[64];
    std::snprintf(uniq, sizeof uniq, "hd_disc_hostile_%08x%08x_%llx", rd(), rd(),
                  (unsigned long long)std::chrono::steady_clock::now().time_since_epoch().count());
    const fs::path root = fs::temp_directory_path() / uniq;
    std::error_code ec;
    if (fs::exists(root, ec))
    {
        std::printf("  temp folder name collision: aborting\n");
        return 1;
    }
    std::vector<Texture> t;
    Summary s;
    std::string err;

    {   // 9x9 4-bit container at the very end of the file: 41 bytes needed, 40 present -> rejected, 41 -> accepted
        auto good = container(9, 9, true);
        auto bad = container(9, 9, true, 1);
        writeFile(root / "a9_bad.bin", bad);
        writeFile(root / "a9_good.bin", good);
        const bool r1 = scan(root / "a9_bad.bin", t, s, err);
        check("9x9 4-bit container, 1 byte short at EOF: no container, no read past end", r1 && s.containers == 0);
        const bool r2 = scan(root / "a9_good.bin", t, s, err);
        check("9x9 4-bit container, complete at EOF: accepted (41 bytes, rounded up)", r2 && s.containers == 1);
    }
    {   // truncated containers at EOF
        writeFile(root / "trunc8.bin", container(16, 16, false, 1));
        writeFile(root / "trunc_hdr.bin", container(16, 16, false, 16 + 512 + 256 - 20));
        bool r1 = scan(root / "trunc8.bin", t, s, err);
        check("8-bit container truncated by 1 byte at EOF: no container", r1 && s.containers == 0);
        bool r2 = scan(root / "trunc_hdr.bin", t, s, err);
        check("container cut inside its palette at EOF: no container", r2 && s.containers == 0);
    }
    {   // folder: ALLDATA.BIN.bak must not be taken
        auto one = container(16, 16, false);
        std::vector<uint8_t> three;
        for (int i = 0; i < 3; ++i) { auto c = container(16, 16, false, 0, uint16_t(0x8001 + i)); pad16(c); three.insert(three.end(), c.begin(), c.end()); }
        writeFile(root / "f1" / "LINKDATA" / "ALLDATA.BIN.bak", three);
        const bool r1 = scan(root / "f1", t, s, err);
        check("folder with only ALLDATA.BIN.bak: rejected", !r1);
        pad16(one);
        writeFile(root / "f2" / "LinkData" / "alldata.bin", one);
        writeFile(root / "f2" / "LinkData" / "ALLDATA.BIN.bak", three);
        const bool r2 = scan(root / "f2", t, s, err);
        check("folder with ALLDATA.BIN and ALLDATA.BIN.bak: the exact file is used (1 container)", r2 && s.containers == 1);
        writeFile(root / "f3" / "LINKDATA" / "ALLDATA.BIN;1", one);
        check("folder with ALLDATA.BIN;1: accepted", scan(root / "f3", t, s, err) && s.containers == 1);
    }
    {   // ISO descriptors
        auto data = container(16, 16, false);
        pad16(data);
        IsoSpec sp;
        writeFile(root / "i_ok.iso", makeIso(sp, data));
        check("synthetic ISO (PVD + terminator): found, 1 container", scan(root / "i_ok.iso", t, s, err) && s.containers == 1);
        sp = IsoSpec(); sp.bootFirst = true;
        writeFile(root / "i_boot.iso", makeIso(sp, data));
        check("ISO with a boot descriptor at sector 16 before the PVD: walked, found", scan(root / "i_boot.iso", t, s, err) && s.containers == 1);
        // only a boot descriptor + terminator: build by turning the PVD into a boot record
        {
            auto img = makeIso(IsoSpec(), data);
            img[16 * 2048] = 0;
            writeFile(root / "i_nopvd.iso", img);
            check("ISO whose only descriptor is a boot record (no PVD): rejected", !scan(root / "i_nopvd.iso", t, s, err));
        }
        sp = IsoSpec(); sp.blockSize = 512;
        writeFile(root / "i_bs.iso", makeIso(sp, data));
        check("ISO PVD with logical block size 512: rejected", !scan(root / "i_bs.iso", t, s, err));
        sp = IsoSpec(); sp.noTerminator = true;
        writeFile(root / "i_noterm.iso", makeIso(sp, data));
        check("ISO without a descriptor terminator: rejected", !scan(root / "i_noterm.iso", t, s, err));
        sp = IsoSpec(); sp.fileNames = {"ALLDATA.BIN;1", "ALLDATA.BIN"};
        writeFile(root / "i_amb.iso", makeIso(sp, data));
        check("ISO with two ALLDATA.BIN entries: rejected as ambiguous", !scan(root / "i_amb.iso", t, s, err));
        sp = IsoSpec(); sp.fileNames = {"ALLDATA.BIN.BAK;1"};
        writeFile(root / "i_bak.iso", makeIso(sp, data));
        check("ISO with only ALLDATA.BIN.BAK: rejected", !scan(root / "i_bak.iso", t, s, err));
        sp = IsoSpec(); sp.fileFlags = 0x80;
        writeFile(root / "i_multi.iso", makeIso(sp, data));
        const bool rm = scan(root / "i_multi.iso", t, s, err);
        check("ISO with a multi-extent ALLDATA.BIN: rejected with a clear error", !rm && err.find("multi-extent") != std::string::npos);
        sp = IsoSpec(); sp.fileGap = 2;
        writeFile(root / "i_il.iso", makeIso(sp, data));
        check("ISO with an interleaved ALLDATA.BIN: rejected", !scan(root / "i_il.iso", t, s, err));
        sp = IsoSpec(); sp.fileEa = 1;
        writeFile(root / "i_ea.iso", makeIso(sp, data));
        check("ISO with an extended-attribute block before ALLDATA.BIN: data found after it", scan(root / "i_ea.iso", t, s, err) && s.containers == 1);
    }
    {   // bounds
        std::vector<uint8_t> five;
        for (int i = 0; i < 5; ++i) { auto c = container(8, 8, false, 0, uint16_t(0x8001 + i)); pad16(c); five.insert(five.end(), c.begin(), c.end()); }
        writeFile(root / "five.bin", five);
        Options o;
        o.maxContainers = 3;
        const bool r1 = scan(root / "five.bin", t, s, err, o);
        check("5 containers with a limit of 3: scan fails, result emptied", !r1 && t.empty());
        o = Options();
        o.maxRetainedBytes = 3000;
        const bool r2 = scan(root / "five.bin", t, s, err, o);
        check("retained-byte limit (3000) hit by 5 small containers: scan fails", !r2);
        o = Options();
        check("same file within default limits: 5 containers", scan(root / "five.bin", t, s, err, o) && s.containers == 5);
        o = Options();
        o.keepIndices = false;
        check("keepIndices=false still counts palettes (retained bytes > 0)", scan(root / "five.bin", t, s, err, o) && s.retainedBytes > 0 && t[0].indices.empty());
    }
    {   // TEXA AEM: entry 0x8000 keeps TA1, entry 0 is cleared by AEM
        std::vector<uint8_t> c = container(8, 8, true, 0, 0x0000);
        put16(c, 16 + 2, 0x8000);
        put16(c, 16 + 4, 0x0001);
        pad16(c);
        writeFile(root / "aem.bin", c);
        Options o;
        o.rule.mode = PaletteRule::Texa; o.rule.ta0 = 0x40; o.rule.ta1 = 0x80; o.rule.aem = true;
        const bool r = scan(root / "aem.bin", t, s, err, o);
        check("TEXA AEM on: entry 0 -> alpha 0, entry 0x8000 -> TA1, entry 1 -> TA0",
              r && t.size() == 1 && (t[0].palette[0] >> 24) == 0 && (t[0].palette[1] >> 24) == 0x80 && (t[0].palette[2] >> 24) == 0x40);
        o.rule.aem = false;
        scan(root / "aem.bin", t, s, err, o);
        check("TEXA AEM off: entry 0 -> TA0", t.size() == 1 && (t[0].palette[0] >> 24) == 0x40);
    }
    {   // item 5: a non-PVD descriptor of another version is accepted; a PVD of another version is not
        auto data = container(16, 16, false);
        pad16(data);
        auto img = makeIso(IsoSpec(), data);
        // sector 17 (the terminator) becomes an enhanced descriptor (type 2, version 2), the terminator moves to sector 18
        std::vector<uint8_t> term(img.begin() + 17 * 2048, img.begin() + 18 * 2048);
        std::memcpy(&img[18 * 2048], term.data(), 2048);
        img[17 * 2048] = 2;
        img[17 * 2048 + 6] = 2;
        writeFile(root / "i_evd2.iso", img);
        check("ISO with a version-2 enhanced descriptor after the PVD: accepted", scan(root / "i_evd2.iso", t, s, err) && s.containers == 1);
        auto img2 = makeIso(IsoSpec(), data);
        img2[16 * 2048 + 6] = 2;
        writeFile(root / "i_pvd2.iso", img2);
        check("ISO whose PVD is version 2: rejected", !scan(root / "i_pvd2.iso", t, s, err));
    }
    {   // item 2: header byte 3 decides the wrapper. A plain 32-bit palette (byte 3 = ff) whose bytes at +0x20 look like an
        // IMAGE tag is read as plain; with byte 3 = 0 the same bytes are a wrapped container
        const int w = 16, h = 16, colours = 256;
        const size_t clut = size_t(colours) * 4, px = size_t(w) * h;
        auto make = [&](bool wrapped)
        {
            std::vector<uint8_t> v((wrapped ? 0x30 : 0x10) + clut + (wrapped ? 0x40 : 0) + px, 0);
            v[0] = v[1] = 0xff; v[2] = 3; v[3] = wrapped ? 0 : 0xff;
            put16(v, 6, w); put16(v, 8, h); put16(v, 12, colours); put16(v, 14, uint32_t(clut / 16));
            if (wrapped)
            {   // upload packet before the palette (tag at +0x20) and before the indices
                put16(v, 0x20, uint32_t(clut / 16)); v[0x27] = 0x08;
                const size_t t2 = 0x30 + clut + 0x30;
                put16(v, t2, uint32_t(px / 16)); v[t2 + 7] = 0x08;
            }
            else
            {   // plain: the palette bytes at +0x20..+0x27 happen to look like an IMAGE tag
                put16(v, 0x20, 0x7fff); v[0x27] = 0x08;
            }
            for (size_t i = 0; i < px; ++i)
                v[v.size() - px + i] = uint8_t(i);
            return v;
        };
        writeFile(root / "w_wrapped.bin", make(true));
        writeFile(root / "w_plain.bin", make(false));
        const bool a = scan(root / "w_wrapped.bin", t, s, err);
        const bool wrappedOk = a && s.containers == 1 && t.size() == 1 && t[0].pixelOffset == 0x30 + clut + 0x40;
        check("32-bit palette, byte 3 = 0 and IMAGE tags: read as wrapped (pixels at +0x40 after palette)", wrappedOk);
        const bool b = scan(root / "w_plain.bin", t, s, err);
        const bool plainOk = b && s.containers == 1 && t.size() == 1 && t[0].pixelOffset == 0x10 + clut;
        check("32-bit palette, byte 3 = ff with IMAGE-tag-like bytes at +0x20: read as plain", plainOk);
    }
    fs::remove_all(root, ec);
    std::printf("hostile checks not met: %d\n", g_notMet);
    return g_notMet;
}

int main(int argc, char **argv)
{
    if (argc == 2 && std::string(argv[1]) == "--hostile-only")
        return runHostileChecks() ? 1 : 0;
    if (argc < 3)
    {
        std::fprintf(stderr, "usage: test_hd_disc <iso|folder|ALLDATA.BIN> <dumps folder> [--rule auto|k2|texa] [--ta0 N] [--ta1 N] [--aem]\n");
        return 2;
    }
    Options opt;
    for (int i = 3; i < argc; ++i)
    {
        const std::string a = argv[i];
        if (a == "--rule" && i + 1 < argc)
            {
            const std::string m = argv[++i];
            opt.rule.mode = m == "k2" ? PaletteRule::K2 : m == "texa" ? PaletteRule::Texa : PaletteRule::Auto;
        }
        else if (a == "--ta0" && i + 1 < argc)
            opt.rule.ta0 = uint8_t(std::strtol(argv[++i], nullptr, 0));
        else if (a == "--ta1" && i + 1 < argc)
            opt.rule.ta1 = uint8_t(std::strtol(argv[++i], nullptr, 0));
        else if (a == "--aem")
            opt.rule.aem = true;
    }
    std::vector<Texture> tex;
    Summary sum;
    std::string error;
    if (!scanDisc(argv[1], opt, tex, sum, error))
    {
        std::fprintf(stderr, "SCAN FAILED: %s\n", error.c_str());
        return 1;
    }
    if (const char *lp = std::getenv("K1_HD_DISC_LIST")) // one line per picture: offset width height psm name duplicateOf alternates
        if (FILE *lf = std::fopen(lp, "w"))
        {
            for (const auto &t : tex)
            {
                std::fprintf(lf, "%llu %d %d %d %s %d", (unsigned long long)t.containerOffset, t.width, t.height, t.psm, t.name.empty() ? "-" : t.name.c_str(), t.duplicateOf);
                for (const auto &alt : t.alternates)
                    std::fprintf(lf, " %s", alt.name.c_str());
                std::fprintf(lf, "\n");
            }
            std::fclose(lf);
        }
    std::printf("rule: %s ta0=%u ta1=%u aem=%d\n", opt.rule.mode == PaletteRule::K2 ? "k2" : opt.rule.mode == PaletteRule::Texa ? "texa" : "auto", opt.rule.ta0, opt.rule.ta1, opt.rule.aem);
    std::printf("scan: %.2f s, %.1f MB read, %zu containers, %zu named, %zu distinct names, %zu distinct texture hashes, %zu not nameable\n",
                sum.seconds, sum.bytesRead / 1048576.0, sum.containers, sum.named, sum.distinctNames, sum.distinctTexHashes, sum.notNameable);
    std::printf("containers by shape:\n");
    for (const auto &kv : sum.shapes)
        std::printf("  %-18s %zu\n", kv.first.c_str(), kv.second);

    // name -> first container; "primary" = the one name per picture, "any" = primary plus the TEXA alternates
    // any: name -> (container, alternate index or -1 for the primary palette)
    std::map<std::string, int> primary;
    std::map<std::string, std::pair<int, int>> any;
    std::map<std::string, std::set<std::string>> primaryOfHash;
    for (size_t i = 0; i < tex.size(); ++i)
        if (!tex[i].name.empty() && tex[i].duplicateOf < 0)
        {
            primary.emplace(tex[i].name, int(i));
            any.emplace(tex[i].name, std::make_pair(int(i), -1));
            primaryOfHash[tex[i].name.substr(0, tex[i].name.find('-'))].insert(tex[i].name);
            for (size_t k = 0; k < tex[i].alternates.size(); ++k)
                any.emplace(tex[i].alternates[k].name, std::make_pair(int(i), int(k)));
        }

    std::set<std::string> dumpNames, dumpHashes;
    std::vector<fs::path> files;
    for (const auto &e : fs::directory_iterator(argv[2]))
        if (e.path().extension() == ".png")
            files.push_back(e.path());
    for (const auto &f : files)
    {
        const std::string n = f.stem().string();
        dumpNames.insert(n);
        dumpHashes.insert(n.substr(0, n.find('-')));
    }
    size_t primHit = 0, anyHit = 0, rgbEqual = 0, fullEqual = 0, rgbMissed = 0;
    std::set<std::string> hashesFound;
    std::vector<std::string> unmatched, rgbBad, notFullEqual, missed;
    for (const auto &f : files)
    {
        const std::string n = f.stem().string();
        const std::string th = n.substr(0, n.find('-'));
        const size_t lastDash = n.rfind('-');
        const std::string tex0Part = lastDash == std::string::npos ? std::string() : n.substr(lastDash); // "" when the name has no '-'
        const bool hh = primaryOfHash.count(th) != 0;
        if (hh)
            hashesFound.insert(th);
        const bool isPrimary = primary.count(n) != 0;
        const auto it = any.find(n);
        int w = 0, h = 0, c = 0;
        uint8_t *px = stbi_load(f.string().c_str(), &w, &h, &c, 4);
        // the container of this picture (by name, else by texture hash), flattened with the palette of the dump's name
        bool compared = false; // true once at least one real pixel comparison ran
        auto compare = [&](int idx, int alt, bool &rgbOut, bool &fullOut)
        {
            rgbOut = fullOut = false;
            const Texture &t = tex[size_t(idx)];
            if (!px || w != t.width || h != t.height)
                return;
            compared = true;
            std::vector<uint8_t> rgba;
            flattenRgba(t, alt >= 0 ? t.alternates[size_t(alt)].palette : t.palette, rgba);
            rgbOut = fullOut = true;
            for (size_t i = 0; i < size_t(w) * size_t(h); ++i)
            {
                if (std::memcmp(px + i * 4, rgba.data() + i * 4, 3) != 0)
                    rgbOut = false;
                if (std::memcmp(px + i * 4, rgba.data() + i * 4, 4) != 0)
                    fullOut = false;
            }
        };
        bool rgb = false, full = false;
        if (it != any.end())
            compare(it->second.first, it->second.second, rgb, full);
        else if (hh)
            // every container with this texture hash and TEX0 bits: any of them with the dump's RGB means the disc has the palette
            for (size_t i = 0; i < tex.size() && !rgb; ++i)
                if (tex[i].duplicateOf < 0 && !tex[i].name.empty() && tex[i].name.rfind(th + "-", 0) == 0 && !tex0Part.empty() &&
                    tex[i].name.substr(tex[i].name.rfind('-')) == tex0Part)
                {
                    bool f2;
                    compare(int(i), -1, rgb, f2);
                }
        if (px)
            stbi_image_free(px);
        if (it == any.end())
        {
            std::string why = hh ? "texture hash found, palette differs" : "texture not found";
            if (hh && rgb)
            {
                why += "; RGB equals the disc palette (a missed name)";
                ++rgbMissed;
                missed.push_back(n);
            }
            else if (hh && compared)
                why += "; RGB differs from the disc palette (run-time palette)";
            else if (hh)
                why += "; not compared (PNG unreadable, size differs or TEX0 differs)";
            unmatched.push_back(n + "  (" + why + ")");
            continue;
        }
        ++anyHit;
        primHit += isPrimary;
        rgbEqual += rgb;
        fullEqual += full;
        if (!rgb)
            rgbBad.push_back(n);
        else if (!full)
            notFullEqual.push_back(n);
    }
    // a primary name for a dumped texture that is not among the dump names (the palette half differs)
    size_t wrong = 0;
    std::vector<std::string> wrongList;
    for (const auto &h : hashesFound)
        for (const auto &nm : primaryOfHash[h])
            if (!dumpNames.count(nm))
            {
                ++wrong;
                wrongList.push_back(nm);
            }
    const size_t hashHit = hashesFound.size();
    std::printf("\nRESULTS (dumps: %zu names, %zu distinct texture hashes)\n", files.size(), dumpHashes.size());
    std::printf("  distinct texture hashes reproduced: %zu of %zu (target >= 40 of 50)\n", hashHit, dumpHashes.size());
    std::printf("  full names matched, primary name only:      %zu of %zu (target >= 38 of 63)\n", primHit, files.size());
    std::printf("  full names matched, primary or alternates:  %zu of %zu\n", anyHit, files.size());
    std::printf("  primary names for a dumped texture that are not a dump name: %zu (target 0)\n", wrong);
    for (const auto &n : wrongList)
        std::printf("    not in dumps: %s\n", n.c_str());
    std::printf("  dumps whose RGB equals the disc palette but no emitted name matches (missed names): %zu\n", rgbMissed);
    std::printf("  matched names with RGB pixel-equal: %zu of %zu; RGBA (alpha too) equal: %zu\n", rgbEqual, anyHit, fullEqual);
    for (const auto &n : rgbBad)
        std::printf("    RGB differs: %s\n", n.c_str());
    for (const auto &n : notFullEqual)
        std::printf("    alpha differs only: %s\n", n.c_str());
    std::printf("  scan time %.2f s (target < 30 s)\n", sum.seconds);
    std::printf("unmatched dump names (%zu):\n", unmatched.size());
    for (const auto &n : unmatched)
        std::printf("    %s\n", n.c_str());
    return runHostileChecks() ? 1 : 0;
}
