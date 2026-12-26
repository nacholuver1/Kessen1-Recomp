// Player settings: kessen1.ini next to the exe, written with defaults on the first start and on every launcher
// change. Command-line flags override them for one run without saving.
#pragma once

#include <array>
#include <filesystem>
#include <string>

namespace kessen2
{
    enum class DisplayMode
    {
        Borderless,
        Fullscreen,
        Windowed
    };

    // The PS2 buttons a binding can target, plus both sticks' four directions (keyboard only).
    enum PadInput
    {
        kInUp, kInDown, kInLeft, kInRight, kInCross, kInCircle, kInSquare, kInTriangle,
        kInL1, kInR1, kInL2, kInR2, kInStart, kInSelect, kInL3, kInR3,
        kInStickUp, kInStickDown, kInStickLeft, kInStickRight,     // left stick
        kInRStickUp, kInRStickDown, kInRStickLeft, kInRStickRight, // right stick
        kInCount
    };
    constexpr int kPadButtonInputs = kInStickUp; // inputs a controller button can be bound to

    // What the mouse presses: five buttons and the wheel's two directions. Each is a PadInput below
    // kPadButtonInputs, nothing, or "the other stick" (held: movement drives the stick it normally does not).
    enum MouseSource
    {
        kMouseLeft, kMouseRight, kMouseMiddle, kMouseBack, kMouseForward, kMouseWheelUp, kMouseWheelDown,
        kMouseSourceCount
    };
    constexpr int kMouseNone = -1, kMouseOtherStick = -2;

    struct Settings
    {
        std::string aspect = "4:3";             // auto (the screen's shape), 4:3, 16:10, 16:9, 21:9, 32:9
        DisplayMode display = DisplayMode::Borderless;
        int resWidth = 0, resHeight = 0;          // Fullscreen: the display mode; Windowed: the window. 0 = desktop
        int upscale = 3;                          // internal resolution, 1..8 x native
        std::string renderer = "d3d11";           // d3d11, d3d12, vulkan
        std::string antiAliasing = "fxaa";        // off, fxaa, smaa
        std::string textureFilter = "ps2";        // ps2, forced, forced_sprites, nearest
        int anisotropy = 16;                     // 0, 2, 4, 8, 16
        bool edgeAA = false;                       // PS2 AA1 edge anti-aliasing
        bool sharpening = false;                   // gentle contrast-adaptive sharpening of the game picture
        bool fineDepth = true;                    // 16x finer 3D depth: stops armour and clothing flicker
        std::string dithering = "original";        // PS2 GS dither pattern (the "screen door" in fog): original (as the PS2), off
        bool farSoldiers = false;                 // more battle soldiers in 3D: to 9000 units (game: 6000), up to 70 at once
        int volume = 100;                         // 0..100
        std::string soundEngine = "standard";       // pcsx2 (PCSX2's SPU2: reverb and noise), standard (the toolkit's SPU2)
        // Guest EE cycles a recompiled loop iteration costs (the runtime's default is 32). 4 (8 before) removes the game's
        // allocator hitches (team meeting 23c, 2026-11-30); 32 = the old timing. Advanced: no launcher row.
        int eeLoopCycles = 4;
        bool wide2d = true;                       // at wide aspects keep the 2D (menus, portraits) in shape, battle HUD at the edges
        std::string movies = "4:3";               // pre-rendered movies: 4:3 (black bars) or zoom (fill the width, top and bottom cut)
        bool hdMovies = true;                     // HD Movies: draw the AI-upscaled 2x copies, once made (movies\hd, made by --build-hd-movies)
        bool hdTextures = false;                  // sharper battle textures, 2x (made by --build-hd-textures)
        std::string hdPictures = "off";           // HD Pictures (menu sheets at 2x, made by --build-hd-pictures): off, plain (bicubic), ai (Real-ESRGAN)
        std::string voice = "english";            // english, japanese (voices from the player's Japanese disc)
        std::string iso;                          // the US disc image the player chose (picker); empty = search beside the program
        std::string japaneseDisc;                 // the Japanese disc image; empty = "Kessen II (Japan).iso" beside the US one
        int uiScale = 100;                        // the launcher screen's text size in percent: 100, 125, 150, 175, 200 (rows scroll when they do not fit)
        bool fpsCounter = true;                   // F1 switches it in game
        bool diagnostics = false;                 // per-frame timing lines in the log (PS2X_PERF_LOG), for dip hunting
        bool presentNewOnly = false;              // present only new pictures, for frame generators (Lossless Scaling)
        bool vsync = true;                        // the window waits for the monitor's refresh (against tearing)
        bool smooth60 = false;                   // in-between pictures: 60 on screen while the game still runs at 30
        bool rumble = true;
        std::string buttonIcons = "original";     // button pictures on the HUD sheet (D-pad, face buttons, L1 R1 L2 R2): original, auto (by controller), playstation, xbox
        std::string menuFont = "original";           // dialog and prompt text: sharp (redrawn), original
        std::string battleHud = "original";            // battle HUD words and digits (on the HUD sheet, with the button icons): sharp (corners and steps rounded), original
        bool checkUpdates = false;                 // ask GitHub for a newer release at start (off under RecompLauncher)
        bool cardBackup = true;                   // copy the memory card to backups\ at each start (last 5 kept)
        bool launcher = true;                      // show the launcher at start
        std::array<int, kInCount> keys{};         // raylib KeyboardKey per input, 0 = none
        std::array<int, kPadButtonInputs> pad{};  // raylib GamepadButton per PS2 button, 0 = none
        bool mouse = false;                       // the mouse as a controller (click captures, F2 releases)
        bool mouseRightStick = true;              // movement drives the right stick (else the left)
        int mouseSensitivity = 5;                 // 1..10
        std::array<int, kMouseSourceCount> mouseButtons{kInCross, kInCircle, kMouseOtherStick, kInTriangle,
                                                        kInSquare, kInL1, kInR1};
    };

    Settings defaultSettings();
    float aspectValue(const std::string &aspect); // "16:9" -> 1.777...; 0 for "auto" or an unknown value
    bool validAspect(const std::string &aspect);  // "auto" or a ratio aspectValue knows
    // The picture's aspect for these settings: a fixed ratio, or with "auto" the shape of the chosen resolution
    // (Borderless and "Desktop": the desktop's).
    float effectiveAspect(const Settings &s);
    std::string aspectLabel(float aspect);         // 2.389 -> "2.39:1", 1.778 -> "16:9"

    const std::filesystem::path &exeDir();
    // The `iso =` line of kessen1.ini, read without creating the file or applying the Steam Deck preset (empty if none).
    std::string readRememberedIso();
    std::filesystem::path settingsPath();          // exeDir()/kessen1.ini

    // Missing file: defaults (and the file is written). Unknown or bad lines keep their defaults.
    Settings loadSettings();
    inline int battleHudMode(const Settings &s) { return s.battleHud == "sharp" ? 1 : 0; }
    bool saveSettings(const Settings &s);
    // Values that saveSettings writes instead of the in-memory ones (one-run command-line overrides never persist).
    void setSaveOverrides(bool hasCheckUpdates, bool checkUpdates, bool hasCardBackup, bool cardBackup);
    // --button-icons: for this run only; the file keeps `persisted` (what it had, or what the launcher chose).
    void setButtonIconsSaveOverride(const std::string &persisted);
    // --battle-hud: the same, for battle_hud.
    void setBattleHudSaveOverride(const std::string &persisted);
    // --dithering: the same, for dithering.
    void setDitheringSaveOverride(const std::string &persisted);
    // --hd-pictures: the same, for hd_pictures.
    void setHdPicturesSaveOverride(const std::string &persisted);
    // --hd-movies: the same, for hd_movies.
    void setHdMoviesSaveOverride(bool persisted);

    const char *inputName(int input);              // "Cross", "Stick up", ...
    std::string keyName(int key);                  // raylib key -> "Space", "F", "Num 0"; "-" for none
    std::string padButtonName(int button);         // raylib gamepad button -> "A", "LB", "D-pad up"; "-" for none

    const char *mouseSourceName(int source);       // "Left button", ...
    std::string mouseActionName(int action);       // "Cross", "Other stick", "-"

    // The settings this run uses (after command-line overrides); set once by main before the game starts.
    Settings &activeSettings();
}
