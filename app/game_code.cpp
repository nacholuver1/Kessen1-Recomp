// Where the recompiled game code lives: game\code\k1_game.dll (Kessen I, stage B0). Adapted from Kessen II's
// game_code.cpp: one resident set, register function k1RegisterResident, no overlays, no audit set.
#include "game_code.h"

#include "ps2_guest_host.h"
#include "settings.h"

#include <iostream>
#include <stdexcept>
#include <string>

// The function table the runtime branches through (ps2_runtime.h). The resident set fills it at start.
uint32_t g_ps2RecompiledFunctionTableBase = 0u;
uint32_t g_ps2RecompiledFunctionTableEnd = 0u;
uint32_t g_ps2RecompiledFunctionTableSlotCount = 0u;
PS2Runtime::RecompiledFunction *g_ps2RecompiledFunctionTable = nullptr;

// Declared here rather than through <windows.h>, whose macros clash with the runtime's headers.
extern "C" __declspec(dllimport) void *__stdcall LoadLibraryExW(const wchar_t *name, void *file, unsigned long flags);
extern "C" __declspec(dllimport) void *__stdcall GetProcAddress(void *module, const char *name);
extern "C" __declspec(dllimport) unsigned long __stdcall GetLastError();

namespace
{
    // LOAD_WITH_ALTERED_SEARCH_PATH: the DLL is named by its full path; it imports nothing, so no search happens.
    constexpr unsigned long kLoadWithAlteredSearchPath = 0x00000008u;

    // A loaded game DLL stays loaded for the life of the process: the function table points into it.
    void *loadDll(const char *name, std::string *error)
    {
        const std::filesystem::path path = kessen2::gameCodeDir() / name;
        if (path.is_relative())
            throw std::runtime_error("cannot find the exe's folder to load the game code");
        void *module = LoadLibraryExW(path.c_str(), nullptr, kLoadWithAlteredSearchPath);
        if (!module && error)
        {
            const unsigned long code = GetLastError();
            const std::u8string folder = path.parent_path().u8string(); // any folder name (never the ANSI code page)
            *error = std::string(name) + " could not be loaded from " + std::string(folder.begin(), folder.end()) +
                     " (error " + std::to_string(code) + "; security software may have removed or blocked it)";
        }
        return module;
    }

    template <typename T>
    T symbol(void *module, const char *name)
    {
        return module ? reinterpret_cast<T>(GetProcAddress(module, name)) : nullptr;
    }
}

namespace kessen2
{
    std::filesystem::path gameCodeDir() { return exeDir() / "game" / "code"; }

    bool loadGameCode(std::string &error)
    {
        void *dll = loadDll("k1_game.dll", &error);
        const auto reg = symbol<Ps2GuestRegisterFn>(dll, "k1RegisterResident");
        if (!reg)
        {
            if (dll)
                error = "k1_game.dll has no k1RegisterResident";
            return false;
        }
        const int32_t r = ps2GuestRegisterResident(reg);
        if (r != PS2_GUEST_OK)
        {
            error = std::string("the game code ") + ps2GuestErrorText(r);
            return false;
        }
        std::cout << "[kessen1] game code: " << gameCodeKind() << ", " << g_ps2RecompiledFunctionTableSlotCount
                  << " slots from 0x" << std::hex << g_ps2RecompiledFunctionTableBase << std::dec << std::endl;
        return true;
    }

    Ps2GuestRegisterFn auditRegisterFn() { return nullptr; }

    GuestProbeFn guestProbeFn() { return nullptr; }

    const char *gameCodeKind() { return "game DLL (k1_game.dll)"; }
}
