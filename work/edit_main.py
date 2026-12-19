p='main.cpp'
s=open(p,encoding='utf-8').read()
def rep(old,new):
    global s
    assert s.count(old)==1, old[:70]
    s=s.replace(old,new)

rep('''// Kessen I PC (stage B0): entry point of the runtime layer. Adapted from Kessen II's main.cpp, reduced to the TEST-RUN
// path (no launcher, updater, first-start build, AI movies/textures, Japanese voice, card import, disc finder): B0 only
// proves that the runtime layer builds and links with the K1 game DLL. The executable is not started in B0.
//''','''// Kessen I PC: entry point of the runtime layer. Adapted from Kessen II's main.cpp. Two ways in:
//   * TEST RUN (any --seconds / --input / --replay): exactly the scripted path of stage B0; nothing below touches it.
//   * PLAYER START (item 4; no arguments at all, or --launcher / --no-launcher / --no-update-check / --check-updates):
//     finds the disc (remembered path, beside the exe, game folder, else a file picker), extracts the boot ELF from it
//     to game\\disc\\ on first start, shows the launcher when the settings (or --launcher) ask, optionally checks GitHub
//     for a newer release (off by default, never under RecompLauncher), backs up the memory card, applies kessen1.ini.
//   * HELPERS: --find-disc (print the disc, exit), --import-card FILE [--overwrite] (a PCSX2 card or PSU into mc0).
// There is no first-start build, AI movies/textures or Japanese voice in K1: the game code is k1_game.dll.
//''')
rep('''//           [--input SCRIPT] [--record FILE] [--replay FILE] [--shots-dir DIR [--shot-every N]]
//''','''//           [--input SCRIPT] [--record FILE] [--replay FILE] [--shots-dir DIR [--shot-every N]]
//   kessen1 [--launcher|--no-launcher] [--no-update-check|--check-updates on|off] [--card-backup on|off] [--iso <disc.iso>]
//   kessen1 --find-disc [--iso <disc.iso>]      kessen1 --import-card <card.ps2|save.psu> [--overwrite] [--elf <SLUS_200.98>]
//''')
rep('#include "game_code.h"\n','#include "boot_elf.h"\n#include "card_import.h"\n#include "disc_finder.h"\n#include "game_code.h"\n#include "launcher.h"\n#include "sysinfo.h"\n#include "updater.h"\n')
rep('''        bool player = false; // --player''','''        bool elfGiven = false, isoGiven = false, spu2Set = false, replay = false;
        int launcher = -1;                 // -1 as the settings say, 0 --no-launcher, 1 --launcher
        std::string checkUpdates, cardBackup; // "on"/"off" from the command line, for this run only
        bool updateFlag = false;           // --no-update-check / --check-updates given (RecompLauncher passes --no-update-check)
        bool findDisc = false;             // --find-disc
        bool overwriteSave = false;        // --overwrite (with --import-card)
        std::filesystem::path importCard;  // --import-card FILE
        bool player = false; // --player''')
# applyPlayerSettings split
rep('''    void applyPlayerSettings()
    {
        kessen2::Settings s = kessen2::loadSettings();
        kessen2::activeSettings() = s;''','''    void applyPlayerSettings(const kessen2::Settings &s)
    {
        kessen2::activeSettings() = s;''')
rep('''                  << std::endl;
    }

    bool parseCount''','''                  << std::endl;
        if (s.diagnostics)
            setDefault("PS2X_PERF_LOG", "1");
    }

    void applyPlayerSettings() { applyPlayerSettings(kessen2::loadSettings()); } // --player in a test run: the file as it is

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

    bool parseCount''')
rep('''        for (int i = 1; i < argc; ++i)
        {
            const std::string a = argv[i];
            auto next = [&]() -> const char * { return (i + 1 < argc) ? argv[++i] : nullptr; };
            if (a == "--no-idle-skip")
                opt.idleSkip = false;''','''        const WideArgs wide(argc);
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
            else if (a == "--import-card")
            {
                const char *v = next();
                if (!v)
                {
                    std::cerr << "[kessen1] missing value for --import-card\\n";
                    return false;
                }
                opt.importCard = wide.path(i, v);
            }''')
rep('''                if (a == "--iso")
                    opt.iso = std::filesystem::path(v);
                else if (a == "--elf")
                    opt.elf = std::filesystem::path(v);''','''                if (a == "--iso")
                    opt.iso = wide.path(i, v), opt.isoGiven = true;
                else if (a == "--elf")
                    opt.elf = wide.path(i, v), opt.elfGiven = true;''')
rep('''                else if (a == "--replay")
                {
                    if (!kessen2::loadInputReplay(v))''','''                else if (a == "--replay")
                {
                    opt.replay = true;
                    if (!kessen2::loadInputReplay(v))''')
rep('''                else if (a == "--spu2")
                {
                    if (!kessen2::parseSpu2Engine''','''                else if (a == "--spu2")
                {
                    opt.spu2Set = true;
                    if (!kessen2::parseSpu2Engine''')
rep('''"[--shots-dir <folder> [--shot-every N]]\\n";''','''"[--shots-dir <folder> [--shot-every N]] | [--launcher|--no-launcher] [--no-update-check] [--check-updates on|off] [--card-backup on|off] | "
                             "--find-disc | --import-card <card.ps2|save.psu> [--overwrite]\\n";''')
open(p,'w',encoding='utf-8').write(s)
