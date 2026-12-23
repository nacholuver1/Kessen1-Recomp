// Kessen I PC: entry point of the runtime layer. Adapted from Kessen II's main.cpp. Two ways in:
//   * TEST RUN (any --seconds / --input / --replay): exactly the scripted path of stage B0; nothing below touches it.
//   * PLAYER START (item 4; no arguments at all, or --launcher / --no-launcher / --no-update-check / --check-updates):
//     finds the disc (remembered path, beside the exe, game folder, else a file picker), extracts the boot ELF from it
//     to game\disc\ on first start, shows the launcher when the settings (or --launcher) ask, optionally checks GitHub
//     for a newer release (off by default, never under RecompLauncher), backs up the memory card, applies kessen1.ini.
//   * HELPERS: --find-disc (print the disc, exit), --import-card FILE [--overwrite] (a PCSX2 card or PSU into mc0).
// There is no first-start build, AI movies/textures or Japanese voice in K1: the game code is k1_game.dll.
//
//   kessen1 --iso <disc.iso> [--elf <SLUS_200.98>] [--seconds N] [--no-idle-skip] [--no-host-catchup]
//           [--probe LIST] [--vu1 microvu|pcsx2interp|interp] [--gs pcsx2|cpu (default pcsx2)] [--spu2 toolkit|pcsx2]
//           [--input SCRIPT] [--record FILE] [--replay FILE] [--shots-dir DIR [--shot-every N]]
//   kessen1 [--launcher|--no-launcher] [--no-update-check|--check-updates on|off] [--card-backup on|off] [--iso <disc.iso>]
//   kessen1 --find-disc [--iso <disc.iso>]      kessen1 --import-card <card.ps2|save.psu> [--overwrite] [--elf <SLUS_200.98>]
//
// Instrumentation (off by default, app/k1_instrument.cpp): K1_B0_LOG=all|cdvd,imports,switch,jumps  K1_B0_LOG_LIMIT=N
// Every K2_FIG_* switch (interpolated pictures) is cleared at start: K1 has no figure layout, and K2's walker
// must never read K1's VU1 data.
#include "boot_elf.h"
#include "card_import.h"
#include "disc_finder.h"
#include "game_code.h"
#include "launcher.h"
#include "sysinfo.h"
#include "updater.h"
#include "ps2_runtime.h"

#include "gs_pcsx2.h"
#include "input_record.h"
#include "input_script.h"
#include "kessen2_overrides.h"
#include "win_platform.h"
#include "player.h"
#include "wide2d.h"
#include "ee_sampler.h"
#include "perf_split.h"
#include "probes.h"
#include "vu1_microvu.h"
#include "runtime/ee_scheduler.h"
#include "first_start_build.h"
#include "hd_pictures.h"
#include "hd_movies.h"
#include "screenshots.h"
#include "settings.h"
#include "spu2_pcsx2.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#endif
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace kessen2
{
    void k1InstrumentReport(); // app/k1_instrument.cpp
}

namespace ps2x::iop
{
    uint32_t k1ModuleLoadFailures() noexcept; // iop_subsystem.cpp (K1 B2): final IRX load failures (no file, no HLE stand-in)
}

namespace
{
    struct Options
    {
        std::filesystem::path iso;
        std::filesystem::path elf = "game/SLUS_200.98";
        int seconds = 0;
        bool idleSkip = true;
        bool hostCatchUp = true;
        kessen2::Vu1Engine vu1 = kessen2::Vu1Engine::MicroVU;
        // K1 default = PCSX2's GS on the GPU (Kessen II's back end; runs 40-44: no battle slowdowns where the CPU rasteriser fell to
        // 4-25 vps); --gs cpu is the fallback/diagnostic path (--shots-dir works with both: it captures the displayed window). If the GPU back end cannot
        // open, installGs keeps the CPU back end.
        kessen2::GsRenderer gs = kessen2::GsRenderer::Pcsx2;
        kessen2::Spu2Engine spu2 = kessen2::Spu2Engine::Toolkit;
        std::string shotsDir;
        int shotEvery = 10;
        bool elfGiven = false, isoGiven = false, spu2Set = false, replay = false;
        int launcher = -1;                 // -1 as the settings say, 0 --no-launcher, 1 --launcher
        std::string checkUpdates, cardBackup; // "on"/"off" from the command line, for this run only
        std::string buttonIcons;           // --button-icons auto|playstation|xbox|original, for this run only
        std::string battleHud;             // --battle-hud original|sharp, for this run only
        std::string dithering;             // --dithering original|off, for this run only
        bool settingFlag = false;          // --button-icons / --battle-hud given: a player start (the flags are settings overrides)
        std::string hdPictures;            // --hd-pictures off|plain|ai|on, for this run only ("on": the pack that is built)
        bool hdPicturesFlag = false;       // --hd-pictures given
        bool testHdJobStop = false;        // --test-hd-job-stop: test of the launcher's stop path
        bool checkHdPictures = false;      // --check-hd-pictures: print whether a complete HD pictures pack is present (the game's own check), then exit
        bool buildHdPictures = false;      // --build-hd-pictures: make the HD pictures pack from the disc, then exit
        bool buildHdTextures = false;      // --build-hd-textures: make the battle textures from the disc, then exit
        std::string hdMovies;              // --hd-movies on|off, for this run only
        bool hdMoviesFlag = false;         // --hd-movies given
        bool checkHdMovies = false;        // --check-hd-movies: print whether a complete HD movies pack is present, then exit
        bool buildHdMovies = false;        // --build-hd-movies: make the HD movies pack from the disc, then exit
        bool prepare = false;              // --prepare (RecompLauncher): the game code first, then the options it adds
        bool buildGameCode = false;        // --build-game-code: build game\code from the disc, then exit
        bool updateFlag = false;           // --no-update-check / --check-updates given (RecompLauncher passes --no-update-check)
        bool findDisc = false;             // --find-disc
        bool overwriteSave = false;        // --overwrite (with --import-card)
        std::filesystem::path importCard;  // --import-card FILE
        bool player = false; // --player: kessen1.ini settings (graphics, display, aspect) and the player module; off for test runs
    };

    // --player: the player's settings file (kessen1.ini beside the exe) -> the graphics switches the GS tree reads. A switch set by
    // hand in the environment (tests) wins. Display mode, aspect and the on-screen player features come from the player module.
    void applyPlayerSettings(const kessen2::Settings &s)
    {
        kessen2::activeSettings() = s;
        auto setDefault = [](const char *name, const std::string &value)
        {
            if (!std::getenv(name))
                _putenv_s(name, value.c_str());
        };
        setDefault("K2_GS_UPSCALE", std::to_string(s.upscale));
        setDefault("K2_GS_RENDERER", s.renderer);
        setDefault("K2_GS_AA", s.antiAliasing);
        setDefault("K2_GS_FILTER", s.textureFilter);
        setDefault("K2_GS_ANISO", std::to_string(s.anisotropy));
        setDefault("K2_GS_EDGEAA", s.edgeAA ? "1" : "0");
        setDefault("K2_GS_SHARPEN", s.sharpening ? "1" : "0");
        setDefault("K2_GS_FINE_DEPTH", s.fineDepth ? "1" : "0");
        setDefault("K2_GS_DITHERING", s.dithering == "off" ? "0" : "2"); // 2 = the PS2's pattern (PCSX2's default), 0 = none
        // HD Pictures: the renderer loads the replacement folder only when a complete pack made by the chosen method exists.
        // Off (the default) or no matching pack: not loaded at all (the game draws its own pictures).
        // "on" (one run) and a mode whose pack was made the other way (AI asked, the tool unavailable: the step made plain) use the pack that exists.
        // The variable is set outright (never "only if unset"): an inherited K2_GS_HD_TEXTURES=1 must not bypass Off or the done mark.
        // The pack lock first (held to exit while a pack is used), then the one check of the mark: the builder cannot change the pack in between.
        std::string hdLockWhy;
        const bool hdWanted = s.hdPictures != "off" || s.hdTextures;
        const bool hdLocked = hdWanted && kessen2::hdPicturesHoldForPlay(hdLockWhy);
        if (hdWanted && !hdLocked)
            std::cout << "[kessen1] hd_pictures / hd_textures: " << hdLockWhy << "; the originals are drawn" << std::endl;
        const bool hdOn = hdLocked && s.hdPictures != "off" && !kessen2::hdPicturesBuiltMethod().empty();
        const bool texOn = hdLocked && s.hdTextures && kessen2::hdBattleBuilt();
        if (hdLocked && !hdOn && !texOn)
            kessen2::hdPicturesReleasePlay();
        _putenv_s("K2_GS_HD_TEXTURES", hdOn || texOn ? "1" : "0");
        // Which parts of the replacement folder the renderer may load (patches/b16): menu pictures, replacements\\battle.
        _putenv_s("K1_HD_PARTS", hdOn && texOn ? "menu,battle" : hdOn ? "menu" : texOn ? "battle" : "none");
        if (hdLocked && s.hdTextures && !texOn)
            std::cout << "[kessen1] hd_textures = on but no finished battle textures are in textures\\SLUS-20098: the originals are drawn (make them in the launcher or with --build-hd-textures)" << std::endl;
        if (hdLocked && s.hdPictures != "off" && !hdOn)
            std::cout << "[kessen1] hd_pictures = " << s.hdPictures << " but no finished pack is in textures\\SLUS-20098: the originals are drawn (build it in the launcher or with --build-hd-pictures)" << std::endl;
        // HD Movies: the movie hook goes live only when the setting is on AND a complete pack is there AND the pack lock is held (shared,
        // to exit: the builder cannot change the pack under the game). Off: nothing is checked, opened or started.
        bool hdMoviesOn = false;
        if (s.hdMovies)
        {
            std::string why;
            if (!kessen2::hdMoviesHoldForPlay(why))
                std::cout << "[kessen1] hd_movies = on: " << why << "; the original movies are shown" << std::endl;
            else if (!kessen2::hdMoviesBuilt() && !std::getenv("K1_HD_MOVIES_PARTIAL")) // test switch: a few movies only
            {
                kessen2::hdMoviesReleasePlay();
                std::cout << "[kessen1] hd_movies = on but no finished pack is in movies\\hd: the original movies are shown (build it in the launcher or with --build-hd-movies)" << std::endl;
            }
            else
            {
                kessen2::hdMoviesActivate();
                hdMoviesOn = true;
            }
        }
        kessen2::playerConfigure(kessen2::effectiveAspect(s));
        kessen2::setAspect(kessen2::effectiveAspect(s)); // widescreen projection scale (K1 hook 0x20C7C8)
        kessen2::wide2d::setEnabled(s.wide2d && !std::getenv("K1_W2D_OFF")); // test switch K1_W2D_OFF=1 (stripe bisect). 2D narrowing (K2 code; battle-HUD corners are K2 rectangles, experimental in K1)
        // Button Icons: an explicit choice is known before the first frame (auto needs the pad: player.cpp sets it each frame).
        kessen2::setGsButtonIcons(s.buttonIcons == "playstation" ? 1 : s.buttonIcons == "xbox" ? 2 : 0);
        kessen2::setGsBattleHud(kessen2::battleHudMode(s)); // sharp words and digits: the same HUD sheet and hook as the icons
        std::cout << "[kessen1] player settings (" << kessen2::settingsPath().string() << "): internal resolution " << s.upscale
                  << "x, AA " << s.antiAliasing << ", aniso " << s.anisotropy << ", sharpening " << (s.sharpening ? "on" : "off")
                  << ", fine depth " << (s.fineDepth ? "on" : "off") << ", dithering " << s.dithering << ", hd pictures " << s.hdPictures << (hdOn ? " (pack loaded)" : "") << ", hd textures " << (s.hdTextures ? (texOn ? "on (loaded)" : "on (not made: originals)") : "off") << ", hd movies " << (s.hdMovies ? (hdMoviesOn ? "on (pack loaded)" : "on (no pack: originals)") : "off") << ", aspect " << s.aspect << ", display " << int(s.display)
                  << std::endl;
        if (s.diagnostics)
            setDefault("PS2X_PERF_LOG", "1");
        if (s.presentNewOnly)
            setDefault("PS2X_PRESENT_NEW_ONLY", "1"); // Lossless Scaling mode: the runtime presents only new pictures
    }

    void applyPlayerSettings(const std::string &runButtonIcons = std::string(), const std::string &runBattleHud = std::string(),
                             const std::string &runHdPictures = std::string(), const std::string &runHdMovies = std::string(),
                             const std::string &runDithering = std::string()) // --player in a test run: the file as it is, plus this run's own --button-icons / --battle-hud / --hd-pictures / --hd-movies / --dithering
    {
        kessen2::Settings st = kessen2::loadSettings();
        if (!runButtonIcons.empty())
        {
            kessen2::setButtonIconsSaveOverride(st.buttonIcons); // this run only: F1/F3/F4 saves keep what the file had
            st.buttonIcons = runButtonIcons;
        }
        if (!runBattleHud.empty())
        {
            kessen2::setBattleHudSaveOverride(st.battleHud);
            st.battleHud = runBattleHud;
        }
        if (!runDithering.empty())
        {
            kessen2::setDitheringSaveOverride(st.dithering);
            st.dithering = runDithering;
        }
        if (!runHdPictures.empty())
        {
            kessen2::setHdPicturesSaveOverride(st.hdPictures);
            st.hdPictures = runHdPictures;
        }
        if (!runHdMovies.empty())
        {
            kessen2::setHdMoviesSaveOverride(st.hdMovies);
            st.hdMovies = runHdMovies == "on";
        }
        applyPlayerSettings(st);
    }

    // Path arguments from the wide command line (a disc under a name outside the ANSI code page); the narrow text when the
    // counts differ.
    struct WideArgs
    {
        std::vector<std::filesystem::path> v;
        explicit WideArgs(int argc)
        {
#ifdef _WIN32
            int n = 0;
            if (wchar_t **w = CommandLineToArgvW(GetCommandLineW(), &n))
            {
                if (n == argc)
                    for (int k = 0; k < n; ++k)
                        v.emplace_back(std::wstring(w[k]));
                LocalFree(w);
            }
#endif
        }
        std::filesystem::path path(int i, const char *narrow) const
        {
            return (i >= 0 && i < static_cast<int>(v.size())) ? v[i] : std::filesystem::path(narrow);
        }
    };

    bool parseCount(const char *v, long max, int &out)
    {
        char *end = nullptr;
        const long s = std::strtol(v, &end, 10);
        if (end == v || *end != '\0' || s <= 0 || s > max)
            return false;
        out = static_cast<int>(s);
        return true;
    }

    bool parseArgs(int argc, char *argv[], Options &opt)
    {
        const WideArgs wide(argc);
        for (int i = 1; i < argc; ++i)
        {
            const std::string a = argv[i];
            auto next = [&]() -> const char * { return (i + 1 < argc) ? argv[++i] : nullptr; };
            if (a == "--no-idle-skip")
                opt.idleSkip = false;
            else if (a == "--launcher" || a == "--no-launcher")
                opt.launcher = a == "--launcher" ? 1 : 0;
            else if (a == "--no-update-check")
                opt.checkUpdates = "off", opt.updateFlag = true;
            else if (a == "--find-disc")
                opt.findDisc = true;
            else if (a == "--overwrite")
                opt.overwriteSave = true;
            else if (a == "--check-updates" || a == "--card-backup")
            {
                const char *v = next();
                const std::string t = v ? v : "";
                if (t != "on" && t != "off")
                {
                    std::cerr << "[kessen1] bad value for " << a << ": " << t << std::endl;
                    return false;
                }
                if (a == "--check-updates")
                    opt.checkUpdates = t, opt.updateFlag = true;
                else
                    opt.cardBackup = t;
            }
            else if (a == "--button-icons")
            {
                const char *v = next();
                const std::string t = v ? v : "";
                if (t != "auto" && t != "playstation" && t != "xbox" && t != "original")
                {
                    std::cerr << "[kessen1] bad value for " << a << ": " << t << " (auto, playstation, xbox or original)" << std::endl;
                    return false;
                }
                opt.buttonIcons = t, opt.settingFlag = true;
            }
            else if (a == "--battle-hud")
            {
                const char *v = next();
                const std::string t = v ? v : "";
                if (t != "original" && t != "sharp")
                {
                    std::cerr << "[kessen1] bad value for " << a << ": " << t << " (original or sharp)" << std::endl;
                    return false;
                }
                opt.battleHud = t, opt.settingFlag = true;
            }
            else if (a == "--dithering")
            {
                const char *v = next();
                const std::string t = v ? v : "";
                if (t != "original" && t != "off")
                {
                    std::cerr << "[kessen1] bad value for " << a << ": " << t << " (original or off)" << std::endl;
                    return false;
                }
                opt.dithering = t, opt.settingFlag = true;
            }
            else if (a == "--hd-pictures")
            {
                const char *v = next();
                const std::string t = v ? v : "";
                if (t != "off" && t != "plain" && t != "ai" && t != "on")
                {
                    std::cerr << "[kessen1] bad value for " << a << ": " << t << " (off, plain, ai or on)" << std::endl;
                    return false;
                }
                opt.hdPictures = t, opt.hdPicturesFlag = true;
            }
            else if (a == "--hd-movies")
            {
                const char *v = next();
                const std::string t = v ? v : "";
                if (t != "off" && t != "on")
                {
                    std::cerr << "[kessen1] bad value for " << a << ": " << t << " (off or on)" << std::endl;
                    return false;
                }
                opt.hdMovies = t, opt.hdMoviesFlag = true;
            }
            else if (a == "--check-hd-movies")
                opt.checkHdMovies = true;
            else if (a == "--build-hd-movies")
                opt.buildHdMovies = true;
            else if (a == "--test-hd-job-stop")
                opt.testHdJobStop = true;
            else if (a == "--check-hd-pictures")
                opt.checkHdPictures = true;
            else if (a == "--build-hd-pictures")
                opt.buildHdPictures = true;
            else if (a == "--build-hd-textures")
                opt.buildHdTextures = true;
            else if (a == "--prepare")
                opt.prepare = true;
            else if (a == "--build-game-code")
                opt.buildGameCode = true;
            else if (a == "--import-card")
            {
                const char *v = next();
                if (!v)
                {
                    std::cerr << "[kessen1] missing value for --import-card\n";
                    return false;
                }
                opt.importCard = wide.path(i, v);
            }
            else if (a == "--player")
                opt.player = true;
            else if (a == "--no-host-catchup")
                opt.hostCatchUp = false;
            else if (a == "--iso" || a == "--elf" || a == "--seconds" || a == "--shots-dir" || a == "--shot-every" || a == "--probe" ||
                     a == "--input" || a == "--record" || a == "--replay" || a == "--vu1" || a == "--gs" || a == "--spu2")
            {
                const char *v = next();
                if (!v)
                {
                    std::cerr << "[kessen1] missing value for " << a << "\n";
                    return false;
                }
                if (a == "--iso")
                    opt.iso = wide.path(i, v), opt.isoGiven = true;
                else if (a == "--elf")
                    opt.elf = wide.path(i, v), opt.elfGiven = true;
                else if (a == "--shots-dir")
                    opt.shotsDir = v;
                else if (a == "--input")
                {
                    if (!kessen2::parseInputScript(v))
                    {
                        std::cerr << "[kessen1] --input: bad script (expected e.g. \"8:cross 20:start 25:cross*10\")" << std::endl;
                        return false;
                    }
                }
                else if (a == "--record")
                {
                    if (!kessen2::openInputRecording(v))
                    {
                        std::cerr << "[kessen1] --record: cannot write " << v << std::endl;
                        return false;
                    }
                }
                else if (a == "--replay")
                {
                    opt.replay = true;
                    if (!kessen2::loadInputReplay(v))
                    {
                        std::cerr << "[kessen1] --replay: cannot read " << v << " (missing, empty or malformed)" << std::endl;
                        return false;
                    }
                }
                else if (a == "--vu1")
                {
                    if (!kessen2::parseVu1Engine(v, opt.vu1))
                    {
                        std::cerr << "[kessen1] --vu1 takes microvu, pcsx2interp or interp" << std::endl;
                        return false;
                    }
                }
                else if (a == "--gs")
                {
                    if (!kessen2::parseGsRenderer(v, opt.gs))
                    {
                        std::cerr << "[kessen1] --gs takes cpu or pcsx2" << std::endl;
                        return false;
                    }
                }
                else if (a == "--spu2")
                {
                    opt.spu2Set = true;
                    if (!kessen2::parseSpu2Engine(v, opt.spu2))
                    {
                        std::cerr << "[kessen1] --spu2 takes toolkit or pcsx2" << std::endl;
                        return false;
                    }
                }
                else if (a == "--probe")
                {
                    if (!kessen2::requestProbes(v))
                    {
                        std::cerr << "[kessen1] --probe needs up to 16 hex addresses separated by commas" << std::endl;
                        return false;
                    }
                }
                else if (!parseCount(v, 86400, a == "--seconds" ? opt.seconds : opt.shotEvery))
                {
                    std::cerr << "[kessen1] " << a << " needs a whole number from 1 to 86400\n";
                    return false;
                }
            }
            else
            {
                std::cerr << "[kessen1] unknown argument " << a
                          << "\nusage: kessen1 --iso <disc.iso> [--elf <SLUS_200.98>] [--seconds N] [--no-idle-skip] [--no-host-catchup] [--probe LIST] "
                             "[--vu1 microvu|pcsx2interp|interp] [--gs pcsx2|cpu (default pcsx2)] [--spu2 toolkit|pcsx2] [--input SCRIPT] [--record FILE] [--replay FILE] "
                             "[--shots-dir <folder> [--shot-every N]] | [--launcher|--no-launcher] [--no-update-check] [--check-updates on|off] [--card-backup on|off] "
                             "[--button-icons auto|playstation|xbox|original] [--battle-hud original|sharp] [--dithering original|off] [--hd-pictures off|plain|ai|on] [--hd-movies off|on] | "
                             "--build-hd-pictures [--hd-pictures plain|ai] [--iso <disc.iso>] | --build-hd-textures [--iso <disc.iso>] | --build-hd-movies [--iso <disc.iso>] | --check-hd-movies | --build-game-code [--iso <disc.iso>] | --prepare | "
                             "--find-disc | --import-card <card.ps2|save.psu> [--overwrite]\n";
                return false;
            }
        }
        return true;
    }

    // K2's interpolation layer parses K2's VU1 figure layout: it must never run on K1 data. Clear every K2_FIG_* switch.
    void clearFigSwitches()
    {
#ifdef _WIN32
        std::vector<std::string> names;
        for (char **e = _environ; e && *e; ++e)
            if (std::strncmp(*e, "K2_FIG_", 7) == 0)
            {
                const char *eq = std::strchr(*e, '=');
                names.emplace_back(*e, eq ? static_cast<size_t>(eq - *e) : std::strlen(*e));
            }
        for (const std::string &n : names)
        {
            std::cout << "[kessen1] ignoring " << n << " (K2 interpolation layer is not used for Kessen I)" << std::endl;
            _putenv_s(n.c_str(), "");
        }
#endif
    }
}

uint64_t ps2xIopEeCyclesGiven() noexcept; // fork: ps2_runtime.cpp (diagnostics)

// One line with every guest thread (where it is and what it waits on) and every semaphore.
static void dumpThreads(PS2Runtime &runtime)
{
    const EeKernelSnapshot s = runtime.eeScheduler().snapshot();
    static uint64_t lastVsync = 0;
    static auto lastTime = std::chrono::steady_clock::now();
    const auto now = std::chrono::steady_clock::now();
    const double dt = std::chrono::duration<double>(now - lastTime).count();
    const uint64_t vsync = runtime.eeScheduler().currentVSyncTick();
    std::ostringstream o;
    if (dt > 0.5)
        o << "[kessen1] rate vblank/s=" << (vsync - lastVsync) / dt << " vsync=" << vsync << " game_time=" << vsync / 59.94 << "\n";
    lastVsync = vsync;
    lastTime = now;
    o << "[kessen1] threads running=" << s.runningThreadId;
    for (const EeThreadSnapshot &t : s.threads)
    {
        o << " | id=" << std::dec << t.id << std::hex << " pc=0x" << t.pc << " ra=0x" << t.ra << " entry=0x" << t.entry << std::dec
          << " status=" << static_cast<int>(t.status) << " wait=" << static_cast<int>(t.waitReason) << ":" << t.waitId
          << " prio=" << t.currentPriority;
    }
    o << " | sema(id=count/max,waiters):";
    for (const EeSemaphoreSnapshot &m : s.semaphores)
        o << " " << m.id << "=" << m.count << "/" << m.maxCount << "," << m.waiters;
    // PS2X_WATCH=0xADDR[,0xADDR...]: guest RAM words printed with each thread line.
    static const std::vector<uint32_t> watch = []
    {
        std::vector<uint32_t> list;
        if (const char *v = std::getenv("PS2X_WATCH"))
        {
            std::string text(v);
            size_t pos = 0;
            while (pos < text.size())
            {
                const size_t end = text.find(',', pos);
                list.push_back(static_cast<uint32_t>(std::stoul(text.substr(pos, end - pos), nullptr, 16)));
                if (end == std::string::npos)
                    break;
                pos = end + 1;
            }
        }
        return list;
    }();
    if (!watch.empty())
    {
        const uint8_t *ram = runtime.memory().getRDRAM();
        o << "\n[kessen1] watch iop_s=" << static_cast<double>(ps2xIopEeCyclesGiven()) / 294912000.0;
        for (const uint32_t address : watch)
        {
            uint32_t value = 0;
            std::memcpy(&value, ram + (address & (PS2_RAM_SIZE - 1u) & ~3u), 4);
            o << " 0x" << std::hex << address << "=0x" << value << std::dec;
        }
    }
    std::cout << o.str() << std::endl;
}

int main(int argc, char *argv[])
{
    Options opt;
    if (!parseArgs(argc, argv, opt))
        return 2;
    const auto u8 = [](const std::filesystem::path &p)
    {
        const auto t = p.u8string();
        return std::string(t.begin(), t.end());
    };
    std::error_code ec;
    clearFigSwitches();
    kessen2::wide2d::setEnabled(false); // K2's HUD rectangles: not for K1

    // ---- item 8a: the HD Pictures step (a helper run: "progress <0-1> <text>" lines, exit 0 done / 1 failed / 2 no disc) ----
    // ---- the game code first (docs/first-start-build-k1.md), before every helper step: "progress 1 Already built" when it is
    // current. A developer folder (no compiler\ and no built.txt) holds the DLL the build tools made: nothing to build there.
    if (opt.buildGameCode || opt.prepare)
    {
        if (!kessen2::playerGameCode())
        {
            if (opt.buildGameCode)
            {
                std::cout << "progress 1 This folder has no compiler: nothing to build" << std::endl;
                return 0;
            }
        }
        else
        {
            if (!opt.isoGiven)
            {
                std::filesystem::path found;
                std::string how;
                std::vector<std::string> notes;
                if (!kessen2::findDisc(kessen2::readRememberedIso(), found, how, notes))
                {
                    for (const std::string &n : notes)
                        std::cout << n << std::endl;
                    std::cout << "The disc image was not found: give it with --iso <disc.iso>." << std::endl;
                    return kessen2::kBuildWrongDisc;
                }
                opt.iso = found;
            }
            if (!std::filesystem::is_regular_file(opt.iso, ec))
            {
                std::cout << "The disc image was not found: " << u8(opt.iso) << std::endl;
                return kessen2::kBuildWrongDisc;
            }
            const int buildRc = kessen2::buildGameCodeConsole(opt.iso);
            if (buildRc != kessen2::kBuildOk || opt.buildGameCode)
                return buildRc;
        }
    }
    if (opt.testHdJobStop) // test only: the launcher's job path (start the step as a child, force-stop it after K1_HD_TEST_JOB_STOP_MS)
    {
        const char *ms = std::getenv("K1_HD_TEST_JOB_STOP_MS");
        if (const char *which = std::getenv("K1_HD_TEST_JOB"); which && std::string(which) == "movies") // the HD Movies job instead
        {
            kessen2::hdMoviesSetIso(opt.iso);
            kessen2::hdMoviesJobStart();
            Sleep(ms ? DWORD(std::strtoul(ms, nullptr, 10)) : 1000);
            kessen2::hdMoviesJobStop();
            std::cout << "job failed=" << kessen2::hdMoviesJobFailed() << " message=" << kessen2::hdMoviesJobMessage() << std::endl;
            return 0;
        }
        kessen2::hdPicturesSetIso(opt.iso);
        kessen2::hdPicturesJobStart("plain");
        Sleep(ms ? DWORD(std::strtoul(ms, nullptr, 10)) : 1000);
        kessen2::hdPicturesJobStop();
        std::cout << "job failed=" << kessen2::hdPicturesJobFailed() << " message=" << kessen2::hdPicturesJobMessage() << std::endl;
        return 0;
    }
    if (opt.checkHdPictures)
    {
        std::string lockWhy; // the same shared lock the game takes: a builder cannot change the pack during the check
        if (!kessen2::hdPicturesHoldForPlay(lockWhy))
        {
            std::cout << "hd pictures pack: cannot check (" << lockWhy << ")" << std::endl;
            return 4;
        }
        const std::string m = kessen2::hdPicturesBuiltMethod();
        std::cout << "hd pictures pack: " << (m.empty() ? "none (incomplete or missing)" : m) << std::endl;
        return m.empty() ? 3 : 0;
    }
    if (opt.checkHdMovies)
    {
        std::string lockWhy; // the same shared lock the game takes: a builder cannot change the pack during the check
        if (!kessen2::hdMoviesHoldForPlay(lockWhy))
        {
            if (lockWhy.rfind("no HD movies", 0) == 0) // never made: nothing to hold
            {
                std::cout << "hd movies pack: none (incomplete or missing)" << std::endl;
                return 3;
            }
            std::cout << "hd movies pack: cannot check (" << lockWhy << ")" << std::endl;
            return 4;
        }
        const bool built = kessen2::hdMoviesBuilt();
        std::cout << "hd movies pack: " << (built ? "complete" : "none (incomplete or missing)") << std::endl;
        return built ? 0 : 3;
    }
    if (opt.buildHdMovies)
    {
        if (!opt.isoGiven)
        {
            std::filesystem::path found;
            std::string how;
            std::vector<std::string> notes;
            if (!kessen2::findDisc(kessen2::readRememberedIso(), found, how, notes))
            {
                for (const std::string &n : notes)
                    std::cout << n << std::endl;
                std::cout << "The disc image was not found: give it with --iso <disc.iso>." << std::endl;
                return 2;
            }
            opt.iso = found;
        }
        std::string why;
        if (!std::filesystem::is_regular_file(opt.iso, ec) || !kessen2::checkUsDisc(opt.iso, why))
        {
            std::cout << "The disc image " << u8(opt.iso) << " cannot be used: " << (why.empty() ? std::string("not found") : why) << std::endl;
            return 2;
        }
        return kessen2::hdMoviesBuild(opt.iso);
    }
    if (opt.buildHdTextures)
    {
        if (!opt.isoGiven)
        {
            std::filesystem::path found;
            std::string how;
            std::vector<std::string> notes;
            if (!kessen2::findDisc(kessen2::readRememberedIso(), found, how, notes))
            {
                std::cout << "The disc image was not found: give it with --iso <disc.iso>." << std::endl;
                return 2;
            }
            opt.iso = found;
        }
        std::string why;
        if (!std::filesystem::is_regular_file(opt.iso, ec) || !kessen2::checkUsDisc(opt.iso, why))
        {
            std::cout << "The disc image " << u8(opt.iso) << " cannot be used: " << (why.empty() ? std::string("not found") : why) << std::endl;
            return 2;
        }
        return kessen2::hdBattleBuild(opt.iso);
    }
    if (opt.buildHdPictures || opt.prepare)
    {
        if (!opt.buildHdPictures) // RecompLauncher's prepare step: K1 builds nothing beyond the options it adds
        {
            std::cout << "progress 1 Nothing to build" << std::endl;
            return 0;
        }
        if (opt.hdPicturesFlag && opt.hdPictures != "plain" && opt.hdPictures != "ai")
        {
            std::cout << "--build-hd-pictures needs --hd-pictures plain or ai (given: " << opt.hdPictures << "); nothing was made." << std::endl;
            return 1;
        }
        if (!opt.isoGiven)
        {
            std::filesystem::path found;
            std::string how;
            std::vector<std::string> notes;
            if (!kessen2::findDisc(kessen2::readRememberedIso(), found, how, notes))
            {
                for (const std::string &n : notes)
                    std::cout << n << std::endl;
                std::cout << "The disc image was not found: give it with --iso <disc.iso>." << std::endl;
                return 2;
            }
            opt.iso = found;
        }
        std::string why;
        if (!std::filesystem::is_regular_file(opt.iso, ec) || !kessen2::checkUsDisc(opt.iso, why))
        {
            std::cout << "The disc image " << u8(opt.iso) << " cannot be used: " << (why.empty() ? std::string("not found") : why) << std::endl;
            return 2;
        }
        std::string method = opt.hdPictures;
        if (method != "plain" && method != "ai")
        {
            const std::string fromFile = kessen2::loadSettings().hdPictures;
            method = fromFile == "plain" ? "plain" : "ai";
        }
        return kessen2::hdPicturesBuild(opt.iso, method);
    }

    // ---- item 4: the player-facing wrapper. Everything here is skipped by a test run (--seconds / --input / --replay). ----
    const bool testRun = opt.seconds > 0 || kessen2::hasInputScript() || opt.replay;
    const bool playerStart = !testRun && !opt.findDisc && opt.importCard.empty() &&
                             (argc == 1 || opt.launcher != -1 || opt.updateFlag || opt.settingFlag || opt.hdPicturesFlag || opt.hdMoviesFlag);
    kessen2::Settings wrapperSettings;
    bool settingsApplied = false;
    const auto startFailed = [&](const std::string &why, int code) -> int
    {
        std::cerr << "[kessen1] " << why << std::endl;
        if (playerStart)
        {
            std::error_code e2;
            std::filesystem::create_directories(kessen2::exeDir() / "logs", e2);
            if (std::ofstream f(kessen2::exeDir() / "logs" / "start-error.txt", std::ios::trunc); f)
                f << why << "\n";
            kessen2::showMessage("Kessen I PC could not start:\n\n" + why, true);
        }
        return code;
    };
    // The card folder is mc0 beside the boot ELF, where the runtime has it (default elf: <exe>\game\disc\SLUS_200.98).
    if (!opt.elfGiven && (playerStart || opt.findDisc || !opt.importCard.empty()))
        opt.elf = kessen2::exeDir() / "game" / "disc" / "SLUS_200.98";
    if (!opt.importCard.empty())
    {
        kessen2::ImportOptions io;
        io.overwrite = opt.overwriteSave;
        io.backupRoot = kessen2::exeDir() / "backups";
        std::string message, error;
        if (kessen2::importCard(opt.importCard, std::filesystem::absolute(opt.elf).parent_path() / "mc0", io, message, error))
        {
            std::cout << message << std::endl;
            return 0;
        }
        std::cout << "Import failed: " << error << std::endl;
        return 1;
    }
    if (playerStart && kessen2::winStdoutIsConsole())
        kessen2::winRedirectLog(kessen2::exeDir() / "logs" / "kessen1.log");
    if (playerStart || opt.findDisc)
    {
        std::string why;
        if (opt.isoGiven)
        {
            if (!kessen2::checkUsDisc(opt.iso, why))
                return startFailed("The disc image " + u8(opt.iso) + " cannot be used: " + why + ".", 21);
        }
        else
        {
            std::filesystem::path found;
            std::string how, message;
            std::vector<std::string> notes;
            const bool ok = kessen2::findDisc(kessen2::readRememberedIso(), found, how, notes);
            for (const std::string &n : notes)
                std::cout << "[kessen1] " << n << std::endl;
            if (ok)
            {
                opt.iso = found;
                std::cout << "[kessen1] disc image (" << how << "): " << u8(found) << std::endl;
            }
            else if (kessen2::askForDisc(found, message))
            {
                opt.iso = found;
                kessen2::Settings st = kessen2::loadSettings();
                st.iso = u8(std::filesystem::absolute(found, ec));
                const bool saved = kessen2::saveSettings(st);
                std::cout << "[kessen1] disc image (chosen" << (saved ? ", remembered" : ", NOT remembered: kessen1.ini cannot be written")
                          << "): " << u8(found) << std::endl;
            }
            else
                return startFailed(message + (playerStart ? " Start it again and choose your disc image, or start it with --iso <disc.iso>, "
                                                             "or put your US disc image (.iso) beside kessen1.exe."
                                                           : ""),
                                   21);
        }
        if (opt.findDisc)
        {
            std::cout << "disc " << u8(opt.iso) << std::endl;
            return 0;
        }
    }
    if (playerStart && !opt.elfGiven)
    {
        // First start: the boot ELF, SYSTEM.CNF and the IOP modules come from the player's own disc (game data stays local).
        const std::filesystem::path folder = opt.elf.parent_path();
        std::error_code e3;
        const std::string marker = "image_size=" + std::to_string(std::filesystem::file_size(opt.iso, e3)) + "\n";
        std::string have;
        if (std::ifstream m(folder / "extracted.ok", std::ios::binary); m)
            have.assign(std::istreambuf_iterator<char>(m), std::istreambuf_iterator<char>());
        const bool complete = std::filesystem::is_regular_file(opt.elf, e3) && std::filesystem::is_regular_file(folder / "SYSTEM.CNF", e3) &&
                              std::filesystem::is_regular_file(folder / "KESSOUND.IRX", e3) && std::filesystem::is_regular_file(folder / "KOEIADS.IRX", e3) &&
                              std::filesystem::is_directory(folder / "MODULES", e3);
        if (!complete || have != marker)
        {
            std::cout << "[kessen1] extracting the boot program and IOP modules from the disc to " << u8(folder) << std::endl;
            std::string err, warn;
            if (!kessen2::extractBootElf(opt.iso, opt.elf, err, warn))
                return startFailed("The disc could not be read: " + err, 21);
            if (!warn.empty())
                std::cout << "[kessen1] warning: " << warn << std::endl;
        }
    }
    if (playerStart)
    {
        kessen2::Settings st = kessen2::loadSettings();
        kessen2::logSystemInfo();
        kessen2::updaterCleanup();
        const bool persistedCheck = st.checkUpdates; // one-run overrides below never reach the file
        if (!opt.checkUpdates.empty())
            kessen2::setSaveOverrides(true, persistedCheck, false, false);
        if (!opt.checkUpdates.empty())
            st.checkUpdates = opt.checkUpdates == "on";
        if (kessen2::updaterCheckAndApply(st.checkUpdates)) // started the new version: this one ends
            return 0;
        if (opt.launcher == 1 || (opt.launcher == -1 && argc == 1 && st.launcher))
        {
            kessen2::setLauncherCardFolder(std::filesystem::absolute(opt.elf).parent_path() / "mc0");
            kessen2::hdPicturesSetIso(opt.iso);
            kessen2::hdMoviesSetIso(opt.iso);
            if (!kessen2::runLauncher(st))
            {
                std::cout << "[kessen1] launcher: quit" << std::endl;
                std::cout.flush();
                return 0;
            }
        }
        if (!opt.cardBackup.empty())
        {
            kessen2::setSaveOverrides(!opt.checkUpdates.empty(), persistedCheck, true, st.cardBackup);
            st.cardBackup = opt.cardBackup == "on";
        }
        if (!opt.buttonIcons.empty())
        {
            kessen2::setButtonIconsSaveOverride(st.buttonIcons); // this run only: the file keeps what it had
            st.buttonIcons = opt.buttonIcons;
        }
        if (!opt.battleHud.empty())
        {
            kessen2::setBattleHudSaveOverride(st.battleHud); // this run only: the file keeps what it had
            st.battleHud = opt.battleHud;
        }
        if (!opt.dithering.empty())
        {
            kessen2::setDitheringSaveOverride(st.dithering); // this run only: the file keeps what it had
            st.dithering = opt.dithering;
        }
        if (!opt.hdPictures.empty())
        {
            kessen2::setHdPicturesSaveOverride(st.hdPictures); // this run only: the file keeps what it had
            st.hdPictures = opt.hdPictures;
        }
        if (!opt.hdMovies.empty())
        {
            kessen2::setHdMoviesSaveOverride(st.hdMovies); // this run only: the file keeps what it had
            st.hdMovies = opt.hdMovies == "on";
        }
        wrapperSettings = st;
        opt.player = true;
        // sound_engine = pcsx2 in an ini is ignored: that engine is silent in Kessen I (--spu2 pcsx2 still selects it for tests)
        // Before the runtime starts: its picture and sound settings are read once.
        applyPlayerSettings(st);
        settingsApplied = true;
    }
    // The memory card is copied to backups\ (newest five kept) before the game can write to it: always in a player start
    // (the setting), in a test run only when --card-backup on is given. There is no restore: it is a safety copy.
    if ((playerStart && wrapperSettings.cardBackup) || (!playerStart && opt.cardBackup == "on"))
        kessen2::backupMemoryCard(std::filesystem::absolute(opt.elf).parent_path() / "mc0");

    if (opt.iso.empty() || !std::filesystem::is_regular_file(opt.iso, ec) || !std::filesystem::is_regular_file(opt.elf, ec))
    {
        std::cerr << "[kessen1] need the disc image (" << u8(opt.iso) << ") and the boot ELF (" << u8(opt.elf) << ")\n";
        return 2;
    }

    std::atomic<bool> done{false};
    std::thread watchdog;
    auto stopWatchdog = [&]()
    {
        done.store(true);
        if (watchdog.joinable())
            watchdog.join();
    };

    try
    {
        kessen2::setIdleSkip(opt.idleSkip);
        // Before the window callbacks below are registered (playerActive()) and before installGs reads the K2_GS_* switches.
        if (opt.player && !settingsApplied)
            applyPlayerSettings(opt.buttonIcons, opt.battleHud, opt.hdPictures, opt.hdMovies, opt.dithering);
        else if (!opt.player)
            _putenv_s("K2_GS_HD_TEXTURES", "0"); // no player wrapper: the pack's checks did not run, so no pack (an inherited 1 is not trusted)
        // Before the runtime exists: its IOP emulator looks for the host SPU2 when it starts.
        kessen2::installSpu2(opt.spu2);
        {
            // First start (or new compiler files): build game\code from the disc, with a window for players. A developer
            // folder (no compiler\) loads the DLL the build tools staged.
            if (std::string why; kessen2::playerGameCode() && !kessen2::gameCodeCurrent(why))
            {
                std::cout << "[kessen1] building the game code: " << why << std::endl;
                const bool testRun2 = opt.seconds > 0 || opt.replay || kessen2::hasInputScript();
                const int buildRc = testRun2 ? kessen2::buildGameCodeConsole(opt.iso) : kessen2::buildGameCodeWindow(opt.iso);
                if (buildRc != kessen2::kBuildOk)
                {
                    std::cerr << "[kessen1] " << kessen2::buildGameCodeMessage(buildRc) << std::endl;
                    return buildRc;
                }
            }
            std::string gameCodeError;
            if (!kessen2::loadGameCode(gameCodeError))
            {
                std::cerr << "[kessen1] " << gameCodeError << std::endl;
                return 1;
            }
        }
        PS2Runtime runtime;
        struct JoinOnExit
        {
            std::function<void()> join;
            ~JoinOnExit() { join(); }
        } joinWatchdogFirst{stopWatchdog};
        if (!opt.shotsDir.empty())
        {
            std::filesystem::create_directories(opt.shotsDir);
            kessen2::configureScreenshots(std::filesystem::absolute(opt.shotsDir).generic_string(), opt.shotEvery);
        }
        if (!opt.shotsDir.empty() || kessen2::hasInputScript() || kessen2::playerActive())
        {
            runtime.setDebugUiCallbacks([](PS2Runtime &, void *) { kessen2::playerWindowInit(); },
                                        [](PS2Runtime &rt, void *)
                                        {
                                            // Game time (VBlanks at 59.94 Hz), not wall time.
                                            kessen2::applyInputScript(rt, static_cast<double>(rt.eeScheduler().currentVSyncTick()) / 59.94);
                                            kessen2::screenshotTick();
                                            kessen2::playerFrame(rt);
                                        },
                                        [](PS2Runtime &, void *) {}, nullptr);
        }
        // Before initialize(): the VU1 engine lends its memory to the runtime.
        kessen2::prepareVu1(opt.vu1);
        if (!runtime.initialize("Kessen I PC"))
        {
            std::cerr << "[kessen1] runtime initialisation failed\n";
            return 1;
        }
        // The runtime opens the ELF by a narrow name: a folder outside the ANSI code page goes by its 8.3 name.
        std::string elfNarrow = std::filesystem::absolute(opt.elf).string();
#ifdef _WIN32
        {
            const std::wstring wide = std::filesystem::absolute(opt.elf).wstring();
            bool ascii = true;
            for (wchar_t c : wide)
                ascii = ascii && c < 128;
            if (!ascii)
            {
                wchar_t sp[MAX_PATH * 4];
                const DWORD n = GetShortPathNameW(wide.c_str(), sp, static_cast<DWORD>(sizeof(sp) / sizeof(sp[0])));
                if (n > 0 && n < sizeof(sp) / sizeof(sp[0]))
                {
                    std::string s;
                    for (DWORD k = 0; k < n && sp[k] < 128; ++k)
                        s += static_cast<char>(sp[k]);
                    if (s.size() == n)
                        elfNarrow = s;
                }
            }
        }
#endif
        // loadELF applies the registered game override for this ELF (app/k1_overrides.cpp), which installs the B0 instrumentation.
        if (!runtime.loadELF(elfNarrow))
        {
            std::cerr << "[kessen1] could not load " << opt.elf.string() << "\n";
            return 1;
        }
        PS2Runtime::IoPaths paths = PS2Runtime::getIoPaths();
        paths.cdImage = std::filesystem::absolute(opt.iso);
        PS2Runtime::setIoPaths(paths);
        kessen2::installProbes(runtime);
        kessen2::installInputRecorder(runtime);
        kessen2::installVu1(runtime);
        kessen2::installGs(runtime, opt.gs);
        // Joins the GS thread on every exit path (an exception after a successful install would otherwise leave it joinable).
        struct GsShutdownGuard { ~GsShutdownGuard() { kessen2::shutdownGs(); } } gsShutdownGuard;
        runtime.eeScheduler().setHostTimeCatchUp(opt.hostCatchUp);
        std::cout << "[kessen1] elf=" << u8(paths.elfPath) << " iso=" << u8(paths.cdImage) << std::endl;

        if (opt.seconds > 0)
        {
            watchdog = std::thread([&runtime, &done, s = opt.seconds]()
                                   {
                const auto begin = std::chrono::steady_clock::now();
                const auto until = begin + std::chrono::seconds(s);
                auto nextDump = begin + std::chrono::seconds(10);
                while (!done.load() && std::chrono::steady_clock::now() < until)
                {
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                    if (!done.load() && ps2x::iop::k1ModuleLoadFailures() >= 4u)
                    {
                        std::cout << "[kessen1] FATAL: an IOP module could not be loaded 4 times (no file, no HLE stand-in); "
                                     "stopping the run. Check game\\MODULES (extract it with tools\\iso_extract.py)." << std::endl;
                        break;
                    }
                    if (!done.load() && std::chrono::steady_clock::now() >= nextDump)
                    {
                        nextDump += std::chrono::seconds(10);
                        dumpThreads(runtime);
                    }
                }
                if (done.load())
                    return;
                dumpThreads(runtime);
                if (ps2x::iop::k1ModuleLoadFailures() < 4u)
                    std::cout << "[kessen1] --seconds " << s << " reached, stopping" << std::endl;
                runtime.requestStop();
                for (int i = 0; i < 150 && !done.load(); ++i)   // 15 s grace, then hard exit
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                if (!done.load())
                {
                    std::cout << "[kessen1] did not stop in time, exiting" << std::endl;
                    std::cout.flush();
                    std::_Exit(3);
                } });
        }

        // K1_FASTWATCH=0xADDR[:0xVALUE]: poll one guest word every ~20 us and print each change (or only a
        // change to VALUE) with the vsync tick and thread positions. Diagnostic for stack corruption; off by default.
        std::thread fastWatch;
        if (const char *fw = std::getenv("K1_FASTWATCH"); fw && *fw)
        {
            const std::string spec(fw);
            const size_t colon = spec.find(':');
            const uint32_t addr = static_cast<uint32_t>(std::stoul(spec.substr(0, colon), nullptr, 16)) & (PS2_RAM_SIZE - 1u) & ~3u;
            const bool onlyValue = colon != std::string::npos;
            const uint32_t wanted = onlyValue ? static_cast<uint32_t>(std::stoul(spec.substr(colon + 1), nullptr, 16)) : 0u;
            fastWatch = std::thread([&runtime, &done, addr, onlyValue, wanted]()
                                    {
                const volatile uint32_t *word = reinterpret_cast<const volatile uint32_t *>(runtime.memory().getRDRAM() + addr);
                uint32_t last = *word;
                int lines = 0;
                while (!done.load() && lines < 400)
                {
                    const uint32_t now = *word;
                    if (now != last)
                    {
                        if (!onlyValue || now == wanted)
                        {
                            const EeKernelSnapshot s = runtime.eeScheduler().snapshot();
                            std::ostringstream o;
                            o << "[k1:fastwatch] 0x" << std::hex << addr << " 0x" << last << " -> 0x" << now << std::dec
                              << " vsync=" << runtime.eeScheduler().currentVSyncTick() << " running=" << s.runningThreadId;
                            for (const EeThreadSnapshot &t : s.threads)
                                if (t.id == s.runningThreadId || t.id == 1)
                                    o << " | id=" << t.id << std::hex << " pc=0x" << t.pc << " ra=0x" << t.ra << std::dec;
                            std::cerr << o.str() << std::endl;
                            ++lines;
                        }
                        last = now;
                    }
                    std::this_thread::sleep_for(std::chrono::microseconds(20));
                } });
        }

        const auto started = std::chrono::steady_clock::now();
        kessen2::startPerfSplit(runtime);
        kessen2::startEeSampler(runtime);
        runtime.run();
        const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
        kessen2::stopEeSampler();
        kessen2::stopPerfSplit();
        stopWatchdog();
        if (fastWatch.joinable())
            fastWatch.join();
        // PS2X_RAM_DUMP=<file>: write the 32 MB of EE RAM at exit (game data: local reading only).
        if (const char *dumpPath = std::getenv("PS2X_RAM_DUMP"); dumpPath && *dumpPath)
        {
            if (const uint8_t *ram = runtime.eeScheduler().rdram())
            {
                constexpr size_t kRamBytes = 32u * 1024u * 1024u;
                std::FILE *f = std::fopen(dumpPath, "wb");
                const bool written = f && std::fwrite(ram, 1, kRamBytes, f) == kRamBytes;
                const bool closed = f && std::fclose(f) == 0;
                std::cout << "[kessen1] RAM dump to " << dumpPath << (written && closed ? " written" : " FAILED") << std::endl;
            }
        }
        // K1_VU1_DUMP=<file prefix>: VU1 data memory (16 KB) and code memory (16 KB) at exit (diagnostic, widescreen trace).
        if (const char *vuPrefix = std::getenv("K1_VU1_DUMP"); vuPrefix && *vuPrefix)
        {
            const std::string base = vuPrefix;
            for (int k = 0; k < 2; ++k)
            {
                const uint8_t *mem = k == 0 ? runtime.memory().getVU1Data() : runtime.memory().getVU1Code();
                if (std::FILE *f = std::fopen((base + (k == 0 ? ".data.bin" : ".code.bin")).c_str(), "wb"))
                {
                    std::fwrite(mem, 1, 16u * 1024u, f);
                    std::fclose(f);
                }
            }
            std::cout << "[kessen1] VU1 memory dumped to " << base << ".*.bin" << std::endl;
        }
        kessen2::shutdownVu1();
        kessen2::shutdownGs();
        const uint64_t vsyncs = runtime.eeScheduler().currentVSyncTick();
        const uint64_t eeCycles = runtime.eeScheduler().snapshot().eeCycle;
        std::cout << "[kessen1] stats seconds=" << elapsed << " vsync=" << vsyncs << " (" << vsyncs / elapsed << "/s) ee_cycles=" << eeCycles
                  << std::endl;
        kessen2::printProbeTotals();
        kessen2::k1InstrumentReport();
        std::cout << kessen2::vu1Stats() << std::endl;
        std::cout << kessen2::gsStats() << std::endl;
        std::cout << kessen2::spu2Stats() << std::endl;
        kessen2::shutdownSpu2();
        kessen2::playerShutdown();
        kessen2::closeInputRecording();
        std::cout << "[kessen1] run ended" << std::endl;
    }
    catch (const std::exception &e)
    {
        stopWatchdog();
        std::cerr << "[kessen1] fatal exception: " << e.what() << std::endl;
        return 1;
    }
    catch (...)
    {
        stopWatchdog();
        std::cerr << "[kessen1] fatal exception: unknown" << std::endl;
        return 1;
    }
    std::cout.flush();
    std::cerr.flush();
    std::_Exit(0);
}
