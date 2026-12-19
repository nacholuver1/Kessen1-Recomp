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
#include "game_overrides.h"
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>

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

    void applyKessen1(PS2Runtime &runtime)
    {
        if (g_projectionOriginal != nullptr || g_cullOriginal != nullptr)
            return; // already installed: never capture our own wrapper as the original
        g_cullOriginal = runtime.hasFunction(kCullBuilder) ? runtime.lookupFunction(kCullBuilder) : nullptr;
        const bool wc = g_cullOriginal && runtime.replaceFunction(kCullBuilder, cullBuilder);
        std::cout << "[kessen1] widescreen terrain-cull hook 0x288A00: " << (wc ? "installed" : "FAILED") << std::endl;
        g_projectionOriginal = runtime.hasFunction(kProjectionThunk) ? runtime.lookupFunction(kProjectionThunk) : nullptr;
        const bool ws = g_projectionOriginal && runtime.replaceFunction(kProjectionThunk, projectionBuilder);
        std::cout << "[kessen1] widescreen projection hook 0x20C7C8: " << (ws ? "installed" : "FAILED") << std::endl;
        const bool ok = runtime.replaceFunction(kFrameBusyGetter, frameBusyGetter);
        std::cout << "[kessen1] override frame-busy getter 0x208098: " << (ok ? "installed" : "FAILED")
                  << (g_idleSkip.load() ? "" : " (idle skip off)") << std::endl;
        std::cout << "[kessen1] boot ELF recognised (SLUS_200.98, entry 0x200008): no game overrides in B0 "
                     "(frame gate and pad words are candidates only)"
                  << std::endl;
        kessen2::k1InstrumentInstall();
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
