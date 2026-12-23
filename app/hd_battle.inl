// Battle textures (setting hd_textures, B7hk): 2x copies of the battlefield ground, horse coats and officer / soldier armour,
// made on the player's PC from their disc. Included inside hd_pictures.cpp's anonymous namespace: it uses that file's upscaler,
// picture maths, PNG writer and pack lock. The files go to replacements\battle (the renderer loads that folder only when
// hd_textures is on). The done mark is written last and removed first, so a stopped run leaves no pack in use.
// The picture: Real-ESRGAN x4 halved to 2x, mixed with a plain 2x enlargement, the original's own grain put back, then
// back-projection (the shrunk-back copy equals the original, so colours and alpha do not drift).
constexpr const char *kBattleRecipe = "2: colours without alpha; x4plus halved; ground and horses 0.65 ai + 0.35 bicubic, armour ai; + 0.7 bicubic detail (gauss 2); back-projection to the original, 2x";
// Later groups (kind 3 and up) have a recipe line each in the done mark, so one group can be (re)built without redoing the others.
constexpr const char *kSceneryRecipe = "k3 1: scenery atlases; clear texels filled from neighbours before the network; x4plus halved 0.85 ai + 0.15 bicubic + 0.7 bicubic detail; back-projection; 2x";
constexpr const char *kSkyRecipe = "k4 1: real skies 1024x256; x4plus halved 0.65 ai + 0.35 bicubic + 0.7 bicubic detail; back-projection; 2x";
constexpr const char *kMenuRecipe = "k5 1: menu / HUD / title cards / letters / family trees; x4plus halved 0.3 ai + 0.7 bicubic + 0.7 bicubic detail; back-projection; 2x";
constexpr const char *kMapRecipe = "k6 1: campaign maps 512x512; x4plus halved 0.65 ai + 0.35 bicubic + 0.7 bicubic detail; back-projection; 2x";
const char *kindRecipe(int kind) { return kind == 3 ? kSceneryRecipe : kind == 4 ? kSkyRecipe : kind == 5 ? kMenuRecipe : kind == 6 ? kMapRecipe : nullptr; } // kinds 0-2 use kBattleRecipe (line 1 of the mark)
constexpr int kBattlePad = 16, kBattleChunk = 16;
constexpr unsigned kBattleChunkTimeoutMs = 5 * 60 * 1000;

fs::path battleDir() { return hdPicturesDir() / "replacements" / "battle"; }
fs::path battleMarker() { return hdPicturesDir() / "hd_textures_done.txt"; }

std::string battleName(const HdBattleEntry &e) // as the renderer names it: 8-bit (PSM 0x13) with the size's TW and TH
{
    int tw = 0, th = 0;
    while ((1 << tw) < e.width) ++tw;
    while ((1 << th) < e.height) ++th;
    char buf[64];
    std::snprintf(buf, sizeof buf, "%llx-%llx-%08x", static_cast<unsigned long long>(e.texHash), static_cast<unsigned long long>(e.paletteHash),
                  unsigned((e.psm ? e.psm : 0x13) | (tw << 6) | (th << 10)));
    return buf;
}

// Which kinds the done mark (as it stands now) vouches for. Files are checked separately.
std::set<int> battleMarkKinds()
{
    std::set<int> k;
    std::ifstream f(battleMarker());
    std::string line;
    bool first = true;
    while (std::getline(f, line))
    {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
            line.pop_back();
        if (first)
        {
            if (line == kBattleRecipe)
                k.insert({0, 1, 2});
            first = false;
            continue;
        }
        for (int kind = 3; kind < 16; ++kind)
            if (kindRecipe(kind) && line == kindRecipe(kind))
                k.insert(kind);
    }
    return k;
}
bool battleKindPresent(int kind)
{
    for (size_t i = 0; i < kHdBattleCount; ++i)
        if (kHdBattleList[i].kind == kind)
            return true;
    return false;
}
bool battleKindFiles(int kind)
{
    for (size_t i = 0; i < kHdBattleCount; ++i)
        if (kHdBattleList[i].kind == kind &&
            !pngComplete(battleDir() / fs::path(battleName(kHdBattleList[i]) + ".png"), int(kHdBattleList[i].width) * 2, int(kHdBattleList[i].height) * 2))
            return false;
    return true;
}

Img gaussBlur(const Img &s, double sigma)
{
    const int r = int(3.0 * sigma + 0.5);
    std::vector<float> k(size_t(2 * r + 1));
    double sum = 0;
    for (int i = -r; i <= r; ++i)
        sum += (k[size_t(i + r)] = float(std::exp(-0.5 * i * i / (sigma * sigma))));
    for (float &v : k)
        v = float(v / sum);
    Img mid(s.w, s.h, s.c), out(s.w, s.h, s.c);
    for (int pass = 0; pass < 2; ++pass)
    {
        const Img &in = pass ? mid : s;
        Img &to = pass ? out : mid;
        for (int y = 0; y < s.h; ++y)
            for (int x = 0; x < s.w; ++x)
                for (int c = 0; c < s.c; ++c)
                {
                    float acc = 0;
                    for (int i = -r; i <= r; ++i)
                        acc += k[size_t(i + r)] * in.at(pass ? x : std::clamp(x + i, 0, s.w - 1), pass ? std::clamp(y + i, 0, s.h - 1) : y, c);
                    to.at(x, y, c) = acc;
                }
    }
    return out;
}

struct BattleName
{
    std::string name;
    std::vector<uint8_t> src; // the original as RGBA with this name's own palette alpha
};
struct BattleJob
{
    int w = 0, h = 0, kind = 0;
    Img flat; // the original's colours without alpha (what the network sees and what the copy is pulled back to)
    std::vector<BattleName> names;
};

// The 2x file of one name: alpha = the original's (each texel doubled); clear texels take their neighbours' colour.
std::vector<uint8_t> battleRgba(const Img &out2, const std::vector<uint8_t> &src, int w)
{
    const int w2 = out2.w, h2 = out2.h;
    std::vector<uint8_t> rgba(size_t(w2) * h2 * 4), known(size_t(w2) * h2);
    Img rgb(w2, h2, 3);
    for (int y = 0; y < h2; ++y)
        for (int x = 0; x < w2; ++x)
        {
            const size_t i = size_t(y) * w2 + x, o = (size_t(y / 2) * w + x / 2) * 4;
            const uint8_t a = uint8_t(std::min<int>(src[o + 3], 128));
            rgba[i * 4 + 3] = a;
            known[i] = a > 0;
            for (int k = 0; k < 3; ++k)
                rgb.at(x, y, k) = out2.at(x, y, k);
        }
    dilateInto(rgb, known);
    for (size_t i = 0; i < size_t(w2) * h2; ++i)
        for (int k = 0; k < 3; ++k)
            rgba[i * 4 + k] = uint8_t(std::clamp(rgb.d[i * 3 + k] + 0.5f, 0.0f, 255.0f));
    return rgba;
}

struct BattleStats
{
    double worstMean = 0, worstGrain = 99, worstSeam = 0;
};

// Shrunk-back copy against the original: mean change, grain kept, and (ground) the border ring against the inside.
void battleMeasure(const BattleJob &j, const Img &out2, BattleStats &s)
{
    const Img back = boxDown(out2, 2);
    double edge = 0, inner = 0, all = 0;
    size_t ne = 0, ni = 0;
    for (int y = 0; y < j.h; ++y)
        for (int x = 0; x < j.w; ++x)
        {
            double d = 0;
            for (int k = 0; k < 3; ++k)
                d += std::fabs(double(back.at(x, y, k)) - j.flat.at(x, y, k)) / 3.0;
            all += d;
            if (x < 2 || y < 2 || x >= j.w - 2 || y >= j.h - 2)
                edge += d, ++ne;
            else
                inner += d, ++ni;
        }
    s.worstMean = std::max(s.worstMean, all / double(j.w * j.h));
    const double e0 = highPassEnergy(lumaOf(j.flat));
    if (e0 > 0)
        s.worstGrain = std::min(s.worstGrain, std::sqrt(highPassEnergy(lumaOf(back)) / e0));
    if (j.kind == 0 && ne && ni) // a floor of half a level: two near-zero numbers make no meaningful ratio
        s.worstSeam = std::max(s.worstSeam, (edge / double(ne)) / std::max(inner / double(ni), 0.5));
}

int battleBuild(const fs::path &iso)
{
    std::error_code ec;
    SetConsoleCtrlHandler(onConsoleEnd, TRUE);
    SetTraceLogLevel(LOG_WARNING);
    fs::create_directories(hdPicturesDir(), ec);
    Handle lock(CreateFileW(packLockFile().c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (!lock.ok())
        return fail("The battle textures cannot be made now: the game (or another pictures step) is using the textures folder. Close the game and run the step again; nothing was changed.");
    if (fs::exists(hdPicturesDir() / "replacements", ec) && isReparsePoint(hdPicturesDir() / "replacements"))
        return fail("The replacements folder is a link to another place; nothing was changed.");
    fs::create_directories(battleDir(), ec);
    // A redirected folder would make the deletes and writes below land somewhere else.
    if (ec || !fs::is_directory(battleDir()) || isReparsePoint(hdPicturesDir() / "replacements") || isReparsePoint(battleDir()))
        return fail("Could not write into the textures folder.");

    progress(0.01, "Finding the pictures on the disc");
    std::vector<hd_disc::Texture> textures;
    hd_disc::Summary summary;
    std::string error;
    hd_disc::Options opt;
    if (!hd_disc::scanDisc(iso, opt, textures, summary, error))
        return fail("Could not read the pictures from the disc image (is it the right disc?): " + error);
    std::set<int> keepKinds; // kinds the old mark vouches for and whose files are all there: left as they are
    {
        const std::set<int> marked = battleMarkKinds();
        for (int kind : marked)
            if (battleKindPresent(kind) && battleKindFiles(kind))
                keepKinds.insert(kind);
    }
    std::map<std::string, int> wanted; // name -> row
    for (size_t i = 0; i < kHdBattleCount; ++i)
        wanted.emplace(battleName(kHdBattleList[i]), int(i));
    std::vector<BattleJob> jobs;
    std::map<std::string, size_t> byPixels; // the original's colours -> job: one upscale per distinct picture
    std::set<std::string> found;
    for (const hd_disc::Texture &t : textures)
    {
        if (t.indices.empty() || t.name.empty())
            continue;
        const auto take = [&](const std::string &name, const std::vector<uint32_t> &palette)
        {
            const auto it = wanted.find(name);
            if (it == wanted.end())
                return;
            const HdBattleEntry &e = kHdBattleList[it->second];
            if (t.width != e.width || t.height != e.height || !found.insert(name).second)
                return;
            if (keepKinds.count(e.kind))
                return;
            BattleName n;
            n.name = name;
            hd_disc::flattenRgba(t, palette, n.src);
            Img flat(t.width, t.height, 3);
            std::string key(size_t(t.width) * t.height * 3, '\0');
            for (size_t i = 0; i < size_t(t.width) * t.height; ++i)
                for (int k = 0; k < 3; ++k) // alpha differs between a picture's names, the colours do not: one upscale
                {
                    flat.d[i * 3 + k] = float(n.src[i * 4 + k]);
                    key[i * 3 + k] = char(n.src[i * 4 + k]);
                }
            key += char(e.kind); // the recipe depends on the kind: equal colours of different kinds are different jobs
            if (e.kind >= 3)     // so does the clear-texel fill: equal colours under another mask are another job
                for (size_t i = 0; i < size_t(t.width) * t.height; ++i)
                    key += char(n.src[i * 4 + 3] > 0);
            const auto [slot, added] = byPixels.emplace(std::move(key), jobs.size());
            if (added)
            {
                BattleJob j;
                j.w = t.width, j.h = t.height, j.kind = e.kind, j.flat = std::move(flat);
                jobs.push_back(std::move(j));
            }
            jobs[slot->second].names.push_back(std::move(n));
        };
        take(t.name, t.palette);
        for (const auto &alt : t.alternates)
            take(alt.name, alt.palette);
    }
    if (found.size() != wanted.size())
        return fail("Some pictures the pack needs are not on this disc image (is it the US disc?).");

    textures = {};
    byPixels.clear();
    // Scenery and later groups: the colour key's clear texels hold arbitrary colours; give them their neighbours' so the network
    // sees no dark halo. A texel counts as clear only when it is clear in every one of the picture's names.
    for (BattleJob &j : jobs)
        if (j.kind >= 3)
        {
            std::vector<uint8_t> known(size_t(j.w) * j.h, 0);
            for (const BattleName &n : j.names)
                for (size_t i = 0; i < known.size(); ++i)
                    known[i] |= n.src[i * 4 + 3] > 0;
            dilateInto(j.flat, known);
        }

    progress(0.02, "Getting the AI upscaler"); // before anything is removed: without the tool the old pack stays
    std::string why;
    if (!getUpscaler(why, g_stop, &say))
        return fail(g_stop ? std::string("Stopped.") : "The AI upscaler is not available (" + why + "), so no battle textures were made.");

    // The old pack goes first: the mark, then exactly the listed files.
    if (!removedFile(battleMarker()))
        return fail("Could not remove the old done mark: close the game and try again.");
    for (const auto &w : wanted)
        if (!keepKinds.count(kHdBattleList[w.second].kind) && !removedFile(battleDir() / fs::path(w.first + ".png")))
            return fail("Could not replace the old battle textures: close the game and try again.");

    const fs::path base = hdPicturesDir();
    for (fs::directory_iterator it(base, ec), end; !ec && it != end; it.increment(ec)) // leftovers of runs that were killed
        if (isOurWorkDirName(it->path().filename().native()) && !isReparsePoint(it->path()) && it->is_directory(ec))
            fs::remove_all(it->path(), ec);
    ec.clear();
    const fs::path runDir = base / (L"work" + own() + L"." + std::to_wstring(GetTickCount64()));
    if (!fs::create_directory(runDir, ec) || ec || isReparsePoint(runDir))
        return fail("Could not create a private work folder in the textures folder.");
    struct Cleanup
    {
        fs::path p;
        ~Cleanup() { std::error_code e; fs::remove_all(p, e); }
    } cleanup{runDir};

    BattleStats stats;
    size_t files = 0;
    for (size_t first = 0; first < jobs.size(); first += kBattleChunk)
    {
        if (g_stop)
            return fail("Stopped.");
        progress(0.03 + 0.96 * double(first) / double(jobs.size()),
                 "Making battle textures: " + std::to_string(first) + " of " + std::to_string(jobs.size()));
        const size_t last = std::min(jobs.size(), first + kBattleChunk);
        const fs::path inDir = runDir / L"in", outDir = runDir / L"out";
        fs::remove_all(inDir, ec);
        fs::remove_all(outDir, ec);
        fs::create_directory(inDir, ec);
        fs::create_directory(outDir, ec);
        for (size_t n = first; n < last; ++n)
        {
            const BattleJob &j = jobs[n];
            const int pw = j.w + 2 * kBattlePad, ph = j.h + 2 * kBattlePad;
            const auto mirror = [](int v, int size) { return v < 0 ? -v : v >= size ? 2 * size - 2 - v : v; };
            std::vector<uint8_t> in(size_t(pw) * ph * 3);
            for (int y = 0; y < ph; ++y)
                for (int x = 0; x < pw; ++x)
                    for (int k = 0; k < 3; ++k)
                        in[(size_t(y) * pw + x) * 3 + k] = uint8_t(std::clamp(
                            j.flat.at(mirror(x - kBattlePad, j.w), mirror(y - kBattlePad, j.h), k) + 0.5f, 0.0f, 255.0f));
            if (!writePng(inDir / (std::to_wstring(n) + L".png"), in.data(), pw, ph, PIXELFORMAT_UNCOMPRESSED_R8G8B8))
                return fail("Could not write the work folder (is the disk full?).");
        }
        const Run run = runTool(upscalerExe(), L"-i " + q(inDir) + L" -o " + q(outDir) + L" -n realesrgan-x4plus -s 4 -f png -m " + q(toolsDir() / "models"),
                                runDir, kBattleChunkTimeoutMs);
        if (run == Run::Stopped)
            return fail("Stopped.");
        if (run != Run::Ok)
            return fail("Real-ESRGAN failed or did not finish (it needs a Vulkan graphics driver), so no battle textures were made.");
        for (size_t n = first; n < last; ++n)
        {
            const BattleJob &j = jobs[n];
            const int w2 = j.w * 2, h2 = j.h * 2;
            Img full;
            if (!readPngRgb(outDir / (std::to_wstring(n) + L".png"), (j.w + 2 * kBattlePad) * 4, (j.h + 2 * kBattlePad) * 4, full))
                return fail("Real-ESRGAN gave no picture of the expected size.");
            Img big(j.w * 4, j.h * 4, 3);
            for (int y = 0; y < big.h; ++y)
                for (int x = 0; x < big.w; ++x)
                    for (int k = 0; k < 3; ++k)
                        big.at(x, y, k) = full.at(x + kBattlePad * 4, y + kBattlePad * 4, k);
            const Img ai = boxDown(big, 2), bic = bicubicUp(j.flat, w2, h2), low = gaussBlur(bic, 2.0);
            const float mix = j.kind == 2 ? 1.0f : j.kind == 3 ? 0.85f : j.kind == 5 ? 0.3f : 0.65f;
            Img out2(w2, h2, 3);
            for (size_t i = 0; i < out2.d.size(); ++i)
                out2.d[i] = std::clamp(mix * ai.d[i] + (1.0f - mix) * bic.d[i] + 0.7f * (bic.d[i] - low.d[i]), 0.0f, 255.0f);
            backProject(j.flat, out2, 2);
            quantise(out2);
            battleMeasure(j, out2, stats);
            for (const BattleName &name : j.names)
            {
                const std::vector<uint8_t> rgba = battleRgba(out2, name.src, j.w);
                if (!writePng(battleDir() / fs::path(name.name + ".png"), rgba.data(), w2, h2, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8))
                    return fail("Could not write a texture file (is the disk full?).");
                ++files;
            }
        }
    }
    std::printf("[hd-textures] pictures %zu, files %zu, worst mean change %.3f, least grain kept %.3f, worst ground edge/inside %.3f\n",
                jobs.size(), files, stats.worstMean, stats.worstGrain, stats.worstSeam);
    std::string mark = std::string(kBattleRecipe) + "\n";
    for (int kind = 3; kind < 16; ++kind)
        if (kindRecipe(kind) && battleKindPresent(kind))
            mark += std::string(kindRecipe(kind)) + "\n";
    if (g_stop)
        return fail("Stopped.");
    for (int kind = 0; kind < 16; ++kind)
        if (battleKindPresent(kind) && !battleKindFiles(kind))
            return fail("Some battle textures were not made (a picture on the disc did not match the list): no done mark written.");
    if (!writeBytes(battleMarker(), mark.data(), mark.size()))
        return fail("Could not write the done mark: run the step again.");
    if (g_stop)
    {
        removedFile(battleMarker());
        return fail("Stopped.");
    }
    progress(1.0, "Done: " + std::to_string(jobs.size()) + " battle textures");
    return 0;
}

bool battleBuilt()
{
    const std::set<int> marked = battleMarkKinds();
    for (int kind = 0; kind < 16; ++kind)
        if (battleKindPresent(kind) && (!marked.count(kind) || !battleKindFiles(kind)))
            return false;
    return true;
}
