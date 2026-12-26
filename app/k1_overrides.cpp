// Kessen I (SLUS-20098) runtime overrides, stage B0: NONE. The K2 file this replaces (kessen2_overrides.cpp) held
// the frame gate 0x14D960, the 15 PATCHES words, the pad word 0x24C688, the 60 fps / animation-speed hooks, the
// soldier-distance words and the overlay hooks: all K2 addresses, none of them applies to K1. The K1 candidates for the
// frame gate (0x2081E0, interval setter 0x208170) and the pad words (0x4B11B8..0x4B11D0) are candidates only
// (docs/stage-a3-a5-results.md): nothing is hooked until a runtime trace confirms them.
//
// What stays: the registration of the identity (so the runtime knows this is the K1 boot ELF), the small switches
// main.cpp and the diagnostics call (idle skip, aspect, stats: inert here), and the install of the B0 instrumentation.
#include "kessen2_overrides.h"
#include "wide2d.h"

#include "frame_stats.h"
#include "k1_tripwire.h"
#include "k1_wtrap.h"
#include "settings.h"
#include "game_overrides.h"
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "ps2_stubs.h"
#include "runtime/ee_scheduler.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>
#include <algorithm>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

namespace kessen2
{
    void k1InstrumentInstall(); // app/k1_instrument.cpp
}

namespace
{
    std::atomic<bool> g_idleSkip{true};

    // Frame gate (docs/stage-a-plan.md, step 3 trace): FUN_002081E0 (the main loop) sets the frame-busy word gp-0x5464 to 1
    // through 0x208090, then spins on 0x208098 (the getter; the jal at 0x208268 returns to 0x208270) with a rand() call per
    // pass until the VBlank handler (0x208E30 -> 0x208090(0)) clears it. Spinning costs a host core (108 k polls/s measured).
    // With idle skip on, a poll that finds the word set puts the game thread to sleep until the next VBlank and re-enters
    // the getter (the same pattern as Kessen II's getter override, K2 0x14D960).
    constexpr uint32_t kFrameBusyGetter = 0x00208098u;
    constexpr uint32_t kMainLoopPollReturn = 0x00208270u;
    constexpr int32_t kFrameBusyGpOffset = -0x5464;

    uint32_t readGuestU32(const uint8_t *rdram, uint32_t address)
    {
        uint32_t value = 0;
        const uint32_t physical = address & (PS2_RAM_SIZE - 1u);
        if (physical <= PS2_RAM_SIZE - sizeof(value))
            std::memcpy(&value, rdram + physical, sizeof(value));
        return value;
    }

    // The spin's side effect (Codex review 2026-12-16): every pass advances two 32-bit LCGs (x = x * 0x41C64E6D + 0x3039):
    // the game's rand() state at *(*(0x453F64) + 0x58) (0x393F40) and the loop's own word at gp-0x6508. Spinning ~3,600
    // passes a frame made the game's randomness depend on host speed. Sleeping instead would repeat the same sequence
    // on every launch, so the passes the spin would have made during the sleep (host time / 9.25 us, the rate measured at
    // 108 k polls/s) are applied in closed form when the wait ends. Off with --no-idle-skip (the real spin runs then).
    constexpr uint32_t kRandReentPointer = 0x00453F64u;
    constexpr uint32_t kRandStateOffset = 0x58u;
    constexpr int32_t kLoopSeedGpOffset = -0x6508;
    constexpr double kSpinNsPerPass = 9250.0;
    std::chrono::steady_clock::time_point g_waitStart{};
    bool g_waiting = false;

    uint32_t lcgSkip(uint32_t x, uint64_t n)
    {
        // f(x) = a*x + c; compose f^n by binary exponentiation (mod 2^32).
        uint32_t a = 0x41C64E6Du, c = 0x3039u, ra = 1u, rc = 0u; // result map, starts as the identity
        while (n)
        {
            if (n & 1u)
            {
                rc = a * rc + c; // result = f after result
                ra = a * ra;
            }
            c = a * c + c; // f = f after f
            a = a * a;
            n >>= 1;
        }
        return ra * x + rc;
    }

    void writeGuestU32(uint8_t *rdram, uint32_t address, uint32_t value)
    {
        const uint32_t physical = address & (PS2_RAM_SIZE - 1u);
        if (physical <= PS2_RAM_SIZE - sizeof(value))
            std::memcpy(rdram + physical, &value, sizeof(value));
    }

    // Approximation (Codex, accepted): the guest loop advances the loop seed only when rand() returns non-zero; the skip
    // advances both by the same pass count, off by one once per ~5.5 h of equivalent spinning, and the pass count itself
    // is an estimate (host time / 9250 ns). Variation between runs is preserved; exact sequence equivalence is not.
    void advanceSpinRng(uint8_t *rdram, uint32_t gp, uint64_t passes)
    {
        if (passes == 0u)
            return;
        const uint32_t reent = readGuestU32(rdram, kRandReentPointer);
        if (reent != 0u)
            writeGuestU32(rdram, reent + kRandStateOffset, lcgSkip(readGuestU32(rdram, reent + kRandStateOffset), passes));
        const uint32_t seedAddr = gp + static_cast<uint32_t>(kLoopSeedGpOffset);
        writeGuestU32(rdram, seedAddr, lcgSkip(readGuestU32(rdram, seedAddr), passes));
    }

    // Model tripwire (K1_TRIPWIRE=1, off by default; app/k1_tripwire.h, plan B7gk). Writes <exe dir>/tripwire/: the log
    // and, for the first 3 trips, the RAM and scratchpad (game data: local only).
    struct TripwireState
    {
        std::mutex mutex;
        k1trip::Tripwire wire;
        std::ofstream log;
        std::filesystem::path dir;
        std::chrono::steady_clock::time_point lastAlive{};
        double worstScanMs = 0.0;
        uint32_t lastRead[3] = {}; // dest, sector, sectors
        int dumps = 0;
        uint64_t reads = 0;
    };
    std::unique_ptr<TripwireState> g_trip; // set once at install, before the guest runs

    // Write trap (K1_WRITETRAP=1 with the tripwire; app/k1_wtrap.h, plan B7go). The pc is the main guest thread's.
    bool g_trapWanted = false;
    std::atomic<bool> g_trapOn{false};
    std::atomic<const R5900Context *> g_mainCtx{nullptr};
    std::atomic<DWORD> g_mainThread{0}; // pc and ra are only taken for a write by this thread
    const uint8_t *g_trapRam = nullptr;
    PS2Runtime *g_trapRuntime = nullptr;
    constexpr uint32_t kStaleWord = 0x0088C638u; // held the bad destination at every trip so far

    void trapCapture(k1trap::Record &r)
    {
        const R5900Context *main = g_mainCtx.load();
        if (main && GetCurrentThreadId() == g_mainThread.load())
        {
            r.pc = main->pc;
            r.ra = getRegU32(main, 31);
        }
        std::memcpy(&r.word, g_trapRam + kStaleWord, sizeof(r.word));
    }

    // Streaming destinations: sceCdStRead can sleep and fill its buffer later, after a frame has protected it
    // again, so these stay writable for the rest of the session once seen.
    std::mutex g_streamLock;
    std::vector<std::pair<uint32_t, uint32_t>> g_streamBuffers; // guest address, bytes

    // "module+offset", and for the game DLL the guest function whose host code starts nearest below.
    std::string describeHost(uint64_t host)
    {
        static std::vector<std::pair<uint64_t, uint32_t>> functions; // host start -> guest address
        if (functions.empty())
        {
            for (uint32_t a = 0x00100000u; a < 0x00400000u; a += 4)
                if (g_trapRuntime->hasFunction(a))
                    functions.emplace_back(reinterpret_cast<uint64_t>(g_trapRuntime->lookupFunction(a)), a);
            std::sort(functions.begin(), functions.end());
        }
        HMODULE module = nullptr;
        char name[MAX_PATH] = "?";
        if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               reinterpret_cast<LPCSTR>(host), &module))
            GetModuleFileNameA(module, name, sizeof(name));
        const char *base = std::strrchr(name, '\\');
        std::ostringstream o;
        o << (base ? base + 1 : name) << "+" << std::hex << (module ? host - reinterpret_cast<uint64_t>(module) : host);
        if (std::strstr(name, "k1_game"))
        {
            const auto it = std::upper_bound(functions.begin(), functions.end(), std::make_pair(host, UINT32_MAX));
            if (it != functions.begin())
                o << "(guest " << std::prev(it)->second << "+host " << host - std::prev(it)->first << ")";
        }
        return o.str();
    }

    // After the tripwire's check: report the trapped writes, then protect what is watched now.
    void trapFrame(uint8_t *rdram, PS2Runtime *runtime)
    {
        const auto ranges = g_trip->wire.watchedRanges();
        static uint32_t live_writes = 0, elsewhere = 0;
        for (const k1trap::Record &r : k1trap::drain())
        {
            const bool live = std::any_of(ranges.begin(), ranges.end(),
                                          [&](const auto &m) { return r.address >= m.first && r.address < m.second; });
            if (!live) // memory of a freed model being reused is normal
            {
                ++elsewhere;
                continue;
            }
            if (++live_writes > 1000) // counted, no longer printed
                continue;
            g_trip->log << "found at vsync " << runtime->eeScheduler().currentVSyncTick() << " WRITE " << std::hex << r.address
                        << " guest pc " << r.pc << " ra " << r.ra << " word88C638 " << r.word << " stack";
            for (int i = 0; i < r.frames; ++i)
                g_trip->log << " " << describeHost(r.stack[i]);
            g_trip->log << std::dec << std::endl;
        }
        {
            const std::lock_guard<std::mutex> lock(g_streamLock);
            k1trap::arm(ranges, g_streamBuffers);
        }
        static std::chrono::steady_clock::time_point last{};
        const auto now = std::chrono::steady_clock::now();
        if (now - last >= std::chrono::seconds(30))
        {
            last = now;
            g_trip->log << "write trap: pages " << k1trap::armedPages() << ", live writes " << live_writes << ", other writes "
                        << elsewhere << ", dropped " << k1trap::dropped() << std::endl;
        }
    }

    void tripReport(uint8_t *rdram, PS2Runtime *runtime, const std::vector<std::string> &messages)
    {
        for (const std::string &m : messages)
        {
            const uint64_t vsync = runtime->eeScheduler().currentVSyncTick();
            g_trip->log << "vsync " << vsync << " " << m << " | last disc read: dest " << std::hex << g_trip->lastRead[0]
                        << " sector " << g_trip->lastRead[1] << std::dec << " count " << g_trip->lastRead[2] << std::endl;
            std::cout << "[tripwire] vsync " << vsync << " " << m << std::endl;
        }
        if (messages.empty() || g_trip->dumps >= 3) // one snapshot per batch, unique across runs
            return;
        const std::string stem = "trip_" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
        const auto save = [&](const char *ext, const uint8_t *data, size_t size)
        {
            std::ofstream f(g_trip->dir / (stem + ext), std::ios::binary);
            f.write(reinterpret_cast<const char *>(data), static_cast<std::streamsize>(size));
            f.close();
            return !f.fail();
        };
        const bool ram = save(".ram", rdram, PS2_RAM_SIZE);
        const bool spr = save(".spr", runtime->memory().getScratchpad(), PS2_SCRATCHPAD_SIZE);
        if (ram && spr)
        {
            ++g_trip->dumps;
            g_trip->log << "snapshot " << stem << std::endl;
        }
        else
            g_trip->log << "snapshot " << stem << " FAILED to write" << std::endl;
    }

    // Once a frame, when the main loop's wait ends.
    void tripwireFrame(uint8_t *rdram, PS2Runtime *runtime)
    {
        std::lock_guard<std::mutex> lock(g_trip->mutex);
        const auto start = std::chrono::steady_clock::now();
        const std::vector<std::string> messages = g_trip->wire.check(rdram);
        const auto end = std::chrono::steady_clock::now();
        g_trip->worstScanMs = std::max(g_trip->worstScanMs, std::chrono::duration<double, std::milli>(end - start).count());
        tripReport(rdram, runtime, messages);
        if (g_trapWanted && !g_trapOn)
        {
            g_trapRam = rdram;
            g_trapRuntime = runtime;
            g_trapOn = k1trap::install(rdram, PS2_RAM_SIZE, trapCapture);
            g_trip->log << "write trap armed=" << g_trapOn << std::endl;
            std::cout << "[tripwire] write trap armed=" << g_trapOn << std::endl;
            g_trapWanted = g_trapOn;
        }
        if (g_trapOn)
            trapFrame(rdram, runtime);
        if (end - g_trip->lastAlive >= std::chrono::seconds(30))
        {
            g_trip->lastAlive = end;
            g_trip->log << "vsync " << runtime->eeScheduler().currentVSyncTick() << " alive: watched models "
                        << g_trip->wire.watchedModels() << " (" << g_trip->wire.watchedBytes() << " bytes), unwatched "
                        << g_trip->wire.unwatchedModels() << ", disc reads " << g_trip->reads << ", worst scan " << g_trip->worstScanMs << " ms" << std::endl;
        }
    }

    // sceCdRead(sector, sectors, dest): every model load goes through it (callers 0x20C2E0 only, both dispatched).
    constexpr uint32_t kCdRead = 0x37C330u;
    PS2Runtime::RecompiledFunction g_cdRead = nullptr;

    void cdReadHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        if (ctx->pc == kCdRead)
        {
            const uint32_t sector = getRegU32(ctx, 4), sectors = getRegU32(ctx, 5), dest = getRegU32(ctx, 6);
            std::lock_guard<std::mutex> lock(g_trip->mutex);
            g_trip->lastRead[0] = dest;
            g_trip->lastRead[1] = sector;
            g_trip->lastRead[2] = sectors;
            ++g_trip->reads;
            if (g_trapOn && sectors <= PS2_RAM_SIZE / 2048u) // a kernel write into a protected page fails silently
                k1trap::release(dest & (PS2_RAM_SIZE - 1u), sectors * 2048u);
            tripReport(rdram, runtime, g_trip->wire.noteRead(rdram, dest, sectors));
        }
        g_cdRead(rdram, ctx, runtime);
    }

    // The other functions that let the host fill guest memory: a kernel write into a protected page fails without a
    // fault. Each opens its destination first (the chain read has a list of them: open everything until next frame).
    struct IoHook
    {
        uint32_t address;
        PS2Runtime::RecompiledFunction original = nullptr;
    };
    IoHook g_mcRead{0x37E340u}, g_sceRead{0x39E210u}, g_read{0x39B020u}, g_stRead{0x37DB28u}, g_chainRead{0x37C058u};

    void openFor(R5900Context *ctx, uint32_t address, uint32_t bufferReg, uint32_t sizeReg, uint32_t unit)
    {
        if (ctx->pc != address || !g_trapOn)
            return;
        const uint64_t bytes = static_cast<uint64_t>(getRegU32(ctx, sizeReg)) * unit;
        if (bytes <= PS2_RAM_SIZE)
            k1trap::release(getRegU32(ctx, bufferReg) & (PS2_RAM_SIZE - 1u), static_cast<uint32_t>(bytes));
    }

    void mcReadHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        openFor(ctx, g_mcRead.address, 5, 6, 1);
        g_mcRead.original(rdram, ctx, runtime);
    }
    void sceReadHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        openFor(ctx, g_sceRead.address, 5, 6, 1);
        g_sceRead.original(rdram, ctx, runtime);
    }
    void readHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        openFor(ctx, g_read.address, 5, 6, 1);
        g_read.original(rdram, ctx, runtime);
    }
    void stReadHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        if (ctx->pc == g_stRead.address)
        {
            const uint64_t bytes = static_cast<uint64_t>(getRegU32(ctx, 4)) * 2048u;
            const uint32_t at = getRegU32(ctx, 5) & (PS2_RAM_SIZE - 1u);
            if (bytes != 0 && bytes <= PS2_RAM_SIZE)
            {
                const std::lock_guard<std::mutex> lock(g_streamLock);
                const std::pair<uint32_t, uint32_t> buffer{at, static_cast<uint32_t>(bytes)};
                if (std::find(g_streamBuffers.begin(), g_streamBuffers.end(), buffer) == g_streamBuffers.end())
                    g_streamBuffers.push_back(buffer);
            }
        }
        openFor(ctx, g_stRead.address, 5, 4, 2048);
        g_stRead.original(rdram, ctx, runtime);
    }
    void chainReadHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        if (ctx->pc == g_chainRead.address && g_trapOn)
            k1trap::arm({});
        g_chainRead.original(rdram, ctx, runtime);
    }

    // False if any of them could not be hooked: then the trap stays off.
    bool hookIo(PS2Runtime &runtime)
    {
        const std::pair<IoHook *, PS2Runtime::RecompiledFunction> hooks[] = {{&g_mcRead, mcReadHook},
                                                                            {&g_sceRead, sceReadHook},
                                                                            {&g_read, readHook},
                                                                            {&g_stRead, stReadHook},
                                                                            {&g_chainRead, chainReadHook}};
        bool all = true;
        for (const auto &[hook, with] : hooks)
        {
            hook->original = runtime.hasFunction(hook->address) ? runtime.lookupFunction(hook->address) : nullptr;
            all = hook->original && runtime.replaceFunction(hook->address, with) && all;
        }
        return all;
    }

    // Movie setup calls (plan B7gv): the runtime used to write another game's libmpeg statics at these addresses.
    // Count the calls and check the bytes stay as they were.
    IoHook g_mpegCreate{0x380E70u}, g_mpegReset{0x381228u}, g_mpegClear{0x381268u};

    void checkStatics(IoHook &hook, const char *name, uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        if (ctx->pc != hook.address)
            return hook.original(rdram, ctx, runtime);
        static constexpr std::pair<uint32_t, uint32_t> areas[] = {{0x1717BCu, 4u}, {0x171800u, 36u}, {0x171904u, 4u}};
        uint8_t before[44], after[44];
        const auto copy = [rdram](uint8_t *to)
        {
            for (const auto &[address, bytes] : areas)
            {
                std::memcpy(to, rdram + address, bytes);
                to += bytes;
            }
        };
        copy(before);
        hook.original(rdram, ctx, runtime);
        copy(after);
        static std::atomic<uint32_t> calls{0}, changed{0};
        const uint32_t n = ++calls;
        const bool differs = std::memcmp(before, after, sizeof(before)) != 0;
        if (differs)
            ++changed;
        g_trip->log << "movie call " << n << ": " << name << ", statics " << (differs ? "CHANGED" : "unchanged")
                    << " (changed so far " << changed << ")" << std::endl;
    }
    void mpegCreateHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        checkStatics(g_mpegCreate, "create", rdram, ctx, runtime);
    }
    void mpegResetHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        checkStatics(g_mpegReset, "reset", rdram, ctx, runtime);
    }
    void mpegClearHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        checkStatics(g_mpegClear, "clearRefBuff", rdram, ctx, runtime);
    }

    void hookMovieCalls(PS2Runtime &runtime)
    {
        const std::pair<IoHook *, PS2Runtime::RecompiledFunction> hooks[] = {
            {&g_mpegCreate, mpegCreateHook}, {&g_mpegReset, mpegResetHook}, {&g_mpegClear, mpegClearHook}};
        for (const auto &[hook, with] : hooks)
        {
            hook->original = runtime.hasFunction(hook->address) ? runtime.lookupFunction(hook->address) : nullptr;
            const bool ok = hook->original && runtime.replaceFunction(hook->address, with);
            g_trip->log << "movie hook " << std::hex << hook->address << std::dec << "=" << ok << std::endl;
        }
    }

    void installTripwire(PS2Runtime &runtime)
    {
        const char *v = std::getenv("K1_TRIPWIRE");
        if (!v || std::strcmp(v, "1") != 0 || g_trip)
            return;
        auto state = std::make_unique<TripwireState>();
        state->dir = kessen2::exeDir() / "tripwire";
        std::error_code ec;
        std::filesystem::create_directories(state->dir, ec);
        state->log.open(state->dir / "tripwire.log", std::ios::app);
        if (!state->log)
        {
            std::cout << "[tripwire] cannot write its log: not armed" << std::endl;
            return;
        }
        g_trip = std::move(state);
        const char *trap = std::getenv("K1_WRITETRAP");
        g_trapWanted = trap && std::strcmp(trap, "1") == 0;
        g_cdRead = runtime.hasFunction(kCdRead) ? runtime.lookupFunction(kCdRead) : nullptr;
        const bool hooked = g_cdRead && runtime.replaceFunction(kCdRead, cdReadHook);
        g_trip->log << "armed: disc-read hook=" << hooked << std::endl;
        std::cout << "[tripwire] armed: disc-read hook=" << hooked << std::endl;
        hookMovieCalls(runtime);
        if (g_trapWanted)
        {
            g_trapWanted = hooked && hookIo(runtime);
            g_trip->log << "write trap: other read hooks=" << g_trapWanted << std::endl;
        }
    }

    void frameBusyGetter(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const uint32_t returnAddress = getRegU32(ctx, 31);
        const uint32_t busy = readGuestU32(rdram, getRegU32(ctx, 28) + static_cast<uint32_t>(kFrameBusyGpOffset));
        if (returnAddress == kMainLoopPollReturn)
        {
            if (busy != 0u)
            {
                kessen2::frameStatsReady(); // the frame's work is done (first such poll after a release)
                if (g_idleSkip.load(std::memory_order_relaxed))
                {
                    if (!g_waiting)
                    {
                        g_waiting = true;
                        g_waitStart = std::chrono::steady_clock::now();
                    }
                    // Does not return: the thread blocks, and on wake-up re-enters this function (pc = the getter,
                    // ra untouched) to read the word again.
                    runtime->eeWaitVSyncTicks(1u, kFrameBusyGetter);
                }
            }
            else
            {
                if (g_waiting)
                {
                    g_waiting = false;
                    const double ns = static_cast<double>(
                        std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - g_waitStart).count());
                    advanceSpinRng(rdram, getRegU32(ctx, 28), static_cast<uint64_t>(ns / kSpinNsPerPass));
                }
                kessen2::frameStatsRelease();
                g_mainCtx = ctx;
                g_mainThread = GetCurrentThreadId();
                if (g_trip)
                    tripwireFrame(rdram, runtime);
            }
        }
        setReturnU32(ctx, busy);
        ctx->pc = returnAddress;
    }

    // Widescreen Hor+ (trace: docs/widescreen-trace.md). The game builds its fixed 4:3 perspective matrix at 0x3FB5C0 in
    // FUN_0020C6F0 (reached through the thunk 0x20C7C8, no arguments); proj[0][0] is the horizontal scale only.
    constexpr uint32_t kProjectionThunk = 0x20C7C8u;
    constexpr uint32_t kProjectionMatrix = 0x3FB5C0u;
    std::atomic<float> g_xScale{1.0f};
    PS2Runtime::RecompiledFunction g_projectionOriginal = nullptr;
    std::atomic<uint32_t> g_projectionCalls{0};

    // Codex review: a safe-point yield can unwind the host stack inside the original before it finishes, so the wrappers
    // never multiply the matrix in place. They write ABSOLUTE values (static game globals x scale): idempotent whatever the
    // matrix held. The projection thunk runs every frame, so it also repairs the cull matrix if its build was unwound.
    constexpr uint32_t kProjectionScaleGlobal = 0x4AF8CCu; // 7.45069e-6, the X (and Y) scale of the render projection
    constexpr uint32_t kCullScaleGlobal = 0x4AFE5Cu;       // 4.76844e-5, the X scale of the terrain cull matrix
    constexpr uint32_t kCullMatrix = 0x9B5880u;

    float readF(const uint8_t *rdram, uint32_t addr)
    {
        float v = 0.0f;
        std::memcpy(&v, rdram + addr, sizeof(v));
        return v;
    }

    void writeF(uint8_t *rdram, uint32_t addr, float v)
    {
        std::memcpy(rdram + addr, &v, sizeof(v));
    }

    // Sets matrix[0][0] to base * scale when it currently holds base (unscaled) or base * scale (already done).
    void applyCullScale(uint8_t *rdram, float scale)
    {
        const float base = readF(rdram, kCullScaleGlobal);
        const float cur = readF(rdram, kCullMatrix);
        if (base <= 0.0f)
            return;
        const float want = base * scale;
        if (cur == want)
            return;
        if (std::fabs(cur - base) <= base * 1e-3f || std::fabs(cur - want) <= base * 1e-3f)
            writeF(rdram, kCullMatrix, want);
    }

    void projectionBuilder(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const uint32_t returnPc = getRegU32(ctx, 31);
        g_projectionOriginal(rdram, ctx, runtime);
        if (ctx->pc != returnPc)
            return; // unwound by a safe-point yield: the original finishes later and the next frame's call scales it
        const float scale = g_xScale.load(std::memory_order_relaxed);
        if (scale == 1.0f)
            return;
        const float base = readF(rdram, kProjectionScaleGlobal);
        if (base > 0.0f && std::fabs(readF(rdram, kProjectionMatrix) - base) <= base * 1e-3f)
            writeF(rdram, kProjectionMatrix, base * scale);
        applyCullScale(rdram, scale);
        if (g_projectionCalls.fetch_add(1u) == 0u)
            std::cout << "[kessen1] widescreen: first projection call, proj[0][0] -> " << readF(rdram, kProjectionMatrix)
                      << " (scale " << scale << ")" << std::endl;
    }

    // The terrain renderer culls whole tiles against its own 4:3 matrix built by FUN_00288A00 (a0 = destination, row 0 =
    // [sx,0,0,0], sx = 4.768e-5 = the 640x448 view). Without widening it the tiles outside the old view are never drawn.
    constexpr uint32_t kCullBuilder = 0x288A00u;
    PS2Runtime::RecompiledFunction g_cullOriginal = nullptr;

    void cullBuilder(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const uint32_t dest = getRegU32(ctx, 4);
        const uint32_t returnPc = getRegU32(ctx, 31);
        g_cullOriginal(rdram, ctx, runtime);
        const float scale = g_xScale.load(std::memory_order_relaxed);
        if (scale != 1.0f && dest == kCullMatrix && ctx->pc == returnPc)
        {
            applyCullScale(rdram, scale);
            std::cout << "[kessen1] widescreen: terrain cull matrix [0][0] -> " << readF(rdram, kCullMatrix) << " (scale " << scale
                      << ")" << std::endl;
        }
    }

    // Soldiers have a third 4:3 cull of their own: FUN_00277130 builds its matrix from the X scale at 0x4AFD48 before
    // each draw list (a half-width of 340 against the picture's 320), and FUN_002771D8 then drops every soldier group
    // outside it, so armies beside the old view showed flag and dust only. Only FUN_00277130 reads that constant, so it
    // is written (absolute, never multiplied in place) on the way in.
    constexpr uint32_t kSoldierCullBuilder = 0x00277130u;
    constexpr uint32_t kSoldierCullScaleGlobal = 0x004AFD48u;
    constexpr float kSoldierCullScale = 4.487947444431484e-05f;
    PS2Runtime::RecompiledFunction g_soldierCullOriginal = nullptr;

    void soldierCullBuilder(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        if (ctx->pc == kSoldierCullBuilder) // an entry, not a resume after a yield
        {
            const float v = kSoldierCullScale * g_xScale.load(std::memory_order_relaxed);
            writeF(rdram, kSoldierCullScaleGlobal, v);
            static float logged = 0.0f; // game thread only; one line per value
            if (logged != v)
                std::cout << "[kessen1] widescreen: soldier cull X scale -> " << (logged = v) << std::endl;
        }
        g_soldierCullOriginal(rdram, ctx, runtime);
    }

    // The game has a second camera, for cutscenes and clash views: one object with its own view and projection, which
    // the map's two hooks above never touch, so those scenes were stretched across a wide picture. Its projection is
    // rebuilt by the game (FUN_0036B908) and read by the three functions below, so each reader scales the X column first.
    // It follows the box really shown (4:3 while a movie plays), which wide2d tracks.
    constexpr uint32_t kCameraObject = 0x447930u;
    constexpr uint32_t kCameraColumns[] = {0x60u, 0x70u, 0xE0u, 0xF0u}; // X column of the projection and of the cull one
    float g_cameraBase[4] = {}, g_cameraWritten[4] = {}; // game thread only

    void widenCamera(uint8_t *rdram)
    {
        const float scale = kessen2::wide2d::shownScale();
        for (int i = 0; i < 4; ++i)
        {
            const uint32_t at = kCameraObject + kCameraColumns[i];
            const float cur = readF(rdram, at);
            // Not what was written last: the game has built the matrix again. Writing absolute values from the
            // remembered base cannot scale twice.
            if (std::memcmp(&cur, &g_cameraWritten[i], sizeof(cur)) != 0)
                g_cameraBase[i] = cur;
            const float want = g_cameraBase[i] * scale;
            if (want != cur)
                writeF(rdram, at, want);
            g_cameraWritten[i] = want;
        }
    }

    constexpr uint32_t kCameraReaders[] = {0x36B088u, 0x36B0D0u, 0x36B350u};
    PS2Runtime::RecompiledFunction g_cameraOriginal[3] = {};
    std::atomic<bool> g_cameraSeen{false};

    template <int N> void cameraReader(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        if (ctx->pc == kCameraReaders[N]) // an entry, not a resume after a yield
        {
            widenCamera(rdram);
            if (kessen2::wide2d::shownScale() != 1.0f && !g_cameraSeen.exchange(true))
                std::cout << "[kessen1] widescreen: cutscene camera X scale " << kessen2::wide2d::shownScale() << std::endl;
        }
        g_cameraOriginal[N](rdram, ctx, runtime);
    }

    // Ground striped after an in-battle cutscene (GitHub issue 2). The cutscene player draws through its own
    // double buffer in 32-bit colour. When it ends, the game reloads the ground textures, and its main loop can
    // send one battle scene before it has switched back to the battle's 16-bit buffers. That scene is then drawn
    // in 32 bits at the second buffer's address, twice the size, over the ground textures just reloaded (tile
    // slots 0-8). So: while the screen still belongs to another double buffer, the main loop's scene is not sent,
    // the same as the game's own frame-skip countdown does. Whether a real PS2 shows the fault is not verified.
    constexpr uint32_t kSwapDBuffDc = 0x003794B8u;   // sceGsSwapDBuffDc
    constexpr uint32_t kDmaSend = 0x0037A158u;       // sceDmaSend
    constexpr uint32_t kMainDBuff = 0x003A0260u;     // the main loop's sceGsDBuffDc
    constexpr uint32_t kSceneSendReturn = 0x00208364u; // FUN_002081e0's sceDmaSend of the frame's scene
    PS2Runtime::RecompiledFunction g_swapOriginal = nullptr;
    PS2Runtime::RecompiledFunction g_dmaSendOriginal = nullptr;
    std::atomic<bool> g_screenBorrowed{false};
    std::atomic<int> g_scenesHeld{0};
    // The hand-back takes one or two frames. The limit (the game's own countdown is 4) keeps any screen that never
    // swaps back from staying frozen: after it, scenes go out as before.
    constexpr int kMaxScenesHeld = 4;

    void swapDBuffDc(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        if (ctx->pc == kSwapDBuffDc)
        {
            const bool borrowed = getRegU32(ctx, 4) != kMainDBuff;
            g_screenBorrowed.store(borrowed, std::memory_order_relaxed);
            if (!borrowed)
                g_scenesHeld.store(0, std::memory_order_relaxed);
        }
        g_swapOriginal(rdram, ctx, runtime);
    }

    void dmaSend(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        if (ctx->pc == kDmaSend && getRegU32(ctx, 31) == kSceneSendReturn && g_screenBorrowed.load(std::memory_order_relaxed) &&
            g_scenesHeld.fetch_add(1, std::memory_order_relaxed) < kMaxScenesHeld)
        {
            static std::atomic<int> said{0};
            if (said.fetch_add(1, std::memory_order_relaxed) < 8)
                std::cout << "[kessen1] scene held back: the screen is still another routine's" << std::endl;
            setReturnS32(ctx, 0);
            ctx->pc = kSceneSendReturn;
            return;
        }
        g_dmaSendOriginal(rdram, ctx, runtime);
    }

    void installScreenHooks(PS2Runtime &runtime)
    {
        g_swapOriginal = runtime.hasFunction(kSwapDBuffDc) ? runtime.lookupFunction(kSwapDBuffDc) : nullptr;
        g_dmaSendOriginal = runtime.hasFunction(kDmaSend) ? runtime.lookupFunction(kDmaSend) : nullptr;
        const bool ok = g_swapOriginal && g_dmaSendOriginal && runtime.replaceFunction(kSwapDBuffDc, swapDBuffDc) &&
                        runtime.replaceFunction(kDmaSend, dmaSend);
        std::cout << "[kessen1] cutscene screen hand-back hooks: " << (ok ? "installed" : "FAILED") << std::endl;
    }

    void installCameraHooks(PS2Runtime &runtime)
    {
        const PS2Runtime::RecompiledFunction hooks[3] = {cameraReader<0>, cameraReader<1>, cameraReader<2>};
        for (int i = 0; i < 3; ++i)
        {
            const uint32_t at = kCameraReaders[i];
            g_cameraOriginal[i] = runtime.hasFunction(at) ? runtime.lookupFunction(at) : nullptr;
            const bool ok = g_cameraOriginal[i] && runtime.replaceFunction(at, hooks[i]);
            std::cout << "[kessen1] widescreen camera hook 0x" << std::hex << at << std::dec << ": "
                      << (ok ? "installed" : "FAILED") << std::endl;
        }
    }

    void applyKessen1(PS2Runtime &runtime)
    {
        if (g_projectionOriginal != nullptr || g_cullOriginal != nullptr)
            return; // already installed: never capture our own wrapper as the original
        g_cullOriginal = runtime.hasFunction(kCullBuilder) ? runtime.lookupFunction(kCullBuilder) : nullptr;
        const bool wc = g_cullOriginal && runtime.replaceFunction(kCullBuilder, cullBuilder);
        std::cout << "[kessen1] widescreen terrain-cull hook 0x288A00: " << (wc ? "installed" : "FAILED") << std::endl;
        g_soldierCullOriginal = runtime.hasFunction(kSoldierCullBuilder) ? runtime.lookupFunction(kSoldierCullBuilder) : nullptr;
        const bool wu = g_soldierCullOriginal && runtime.replaceFunction(kSoldierCullBuilder, soldierCullBuilder);
        std::cout << "[kessen1] widescreen soldier-cull hook 0x277130: " << (wu ? "installed" : "FAILED") << std::endl;
        g_projectionOriginal = runtime.hasFunction(kProjectionThunk) ? runtime.lookupFunction(kProjectionThunk) : nullptr;
        const bool ws = g_projectionOriginal && runtime.replaceFunction(kProjectionThunk, projectionBuilder);
        std::cout << "[kessen1] widescreen projection hook 0x20C7C8: " << (ws ? "installed" : "FAILED") << std::endl;
        installCameraHooks(runtime);
        installScreenHooks(runtime);
        const bool ok = runtime.replaceFunction(kFrameBusyGetter, frameBusyGetter);
        std::cout << "[kessen1] override frame-busy getter 0x208098: " << (ok ? "installed" : "FAILED")
                  << (g_idleSkip.load() ? "" : " (idle skip off)") << std::endl;
        // The IOP heap's init and allocate calls are the toolkit's host stand-ins (analyzer config), but its free
        // (sceSifFreeIopHeap 0x39E658) was left to the game's own code, which sees the heap as never started (word
        // 0x454400 stays -1) and frees nothing. Each movie then leaked its 0x28010-byte sound buffer; once the heap is
        // full, movie setup fails and the game silently goes on without the movie (same bug as Kessen II).
        std::cout << "[kessen1] override sceSifFreeIopHeap 0x39E658 (host IOP heap): "
                  << (runtime.replaceFunction(0x0039E658u, ps2_stubs::sceSifFreeIopHeap) ? "installed" : "FAILED")
                  << std::endl;
        std::cout << "[kessen1] boot ELF recognised (SLUS_200.98, entry 0x200008): no game overrides in B0 "
                     "(frame gate and pad words are candidates only)"
                  << std::endl;
        kessen2::k1InstrumentInstall();
        installTripwire(runtime);
    }
}

// CRC32 0: the fork then matches on name and entry only (the SHA-256 of the boot ELF is the identity that counts).
PS2_REGISTER_GAME_OVERRIDE("Kessen (SLUS-20098)", "SLUS_200.98", 0x00200008u, 0u, applyKessen1)

namespace kessen2
{
    void setIdleSkip(bool enabled)
    {
        g_idleSkip.store(enabled);
    }

    void setAspect(float aspect)
    {
        if (!std::isfinite(aspect) || aspect <= 0.0f)
            aspect = 4.0f / 3.0f;
        g_xScale.store((4.0f / 3.0f) / aspect);
        wide2d::setShownAspect(aspect); // K2 does the same: the 2D scale starts right even before any movie toggles the aspect
        std::cout << "[kessen1] aspect " << aspect << ", projection X scale " << (4.0f / 3.0f) / aspect << std::endl;
    }

    Stats stats()
    {
        return Stats{}; // K1 keeps no frame-gate counters yet (the getter hook feeds frameStats* only)
    }

    void installFrameRateOverlayHooks() {}
    void printFrameRateStats() {}
}
