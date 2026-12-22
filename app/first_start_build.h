// The game code is built on the player's PC from their own disc (docs/first-start-build-k1.md): the recompiler,
// clang and lld-link shipped in compiler\ turn the disc's code into game\code\k1_game.dll once, the first time the
// game starts.
#pragma once

#include <filesystem>
#include <string>

namespace kessen2
{
    // Exit codes of --build-game-code (and of a start whose build failed); recomplauncher.json lists them.
    enum : int
    {
        kBuildOk = 0,
        kBuildFailed = 20,      // something went wrong building: logs\build-game-code.log says what
        kBuildWrongDisc = 21,   // not the US Kessen disc (SLUS-20098), or not a disc image
        kBuildNoSpace = 22,     // not enough free disk space
        kBuildCancelled = 23,   // the player pressed Cancel
        kBuildBusy = 24,        // another build is running in this folder
        kBuildMissingTools = 25 // compiler\ is missing or damaged: unpack the release again
    };

    // True when this folder carries the compiler (compiler\manifest.txt): the game code is built here from the disc.
    // False in a developer folder, whose game\code\k1_game.dll the build tools stage.
    bool playerGameCode();

    // True when game\code holds DLLs this exe and its compiler\ folder built and they are unchanged (~0.1 s).
    // `why` says what is missing or different when it returns false.
    bool gameCodeCurrent(std::string &why);

    // --build-game-code and RecompLauncher's prepare step: no window, "progress <0-1> <text>" lines on stdout.
    int buildGameCodeConsole(const std::filesystem::path &iso);

    // A normal start without current game code: a small window with a bar, the step and Cancel.
    int buildGameCodeWindow(const std::filesystem::path &iso);

    // Message box text for a build exit code (empty for kBuildOk).
    std::string buildGameCodeMessage(int code);

    // The processor check at the very start: false (after a message box) when this PC lacks what the exe needs.
    bool cpuSupported();
}
