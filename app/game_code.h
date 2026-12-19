// Where the recompiled game code lives. Kessen I (stage B0): always game\code\k1_game.dll next to the exe (built by
// tools/k1_build_clang.py --dll with clang; guest ABI v2, ps2_guest_context.h), exporting k1RegisterResident.
// No overlays (K1 has none), no audit set and no guest probe (not built into k1_game.dll yet).
#pragma once

#include "ps2_runtime.h"

#include <cstdint>
#include <filesystem>
#include <string>

namespace kessen2
{
    // <exe folder>\game\code: the game DLL.
    std::filesystem::path gameCodeDir();

    // Registers the resident set into the runtime's function table. Call once, before the runtime is created.
    // False (with a message) when the game code is missing or was built for another ABI.
    bool loadGameCode(std::string &error);

    // Always nullptr in K1 (no audit set).
    Ps2GuestRegisterFn auditRegisterFn();

    // The selftest probe: nullptr in K1 (k1_game.dll has no k2_guest_probe).
    using GuestProbeFn = int32_t (*)(void (*hostCallback)(void *), void *arg, int32_t value);
    GuestProbeFn guestProbeFn();

    const char *gameCodeKind();
}
