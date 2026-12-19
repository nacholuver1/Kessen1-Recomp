// Kessen I port, stage B0 (2026-12-15): off-by-default instrumentation for the first runtime. Nothing here runs unless
// K1_B0_LOG names it, and nothing changes the game: every hook only observes (the HLE return values stay as they are).
//
//   K1_B0_LOG=all | cdvd,imports,switch,jumps      (comma list; unset or empty = everything off, no hook installed)
//   K1_B0_LOG_LIMIT=N                               lines per category (default 400); counts and summaries stay exact
//
//   cdvd     every IOP call to cdvdman#39 (sceCdBreak) and cdvdman#51 (raw clock read): arguments, return value,
//            IOP cycles and host time; bursts of #39 calls that return 0 for >= 5.0 s of IOP time are flagged
//            ("TIMEOUT-REACHED": the Koei drivers poll #39 with a 0x0AFC8000-tick limit, see docs/stage-b0-results.md)
//   imports  every IOP import that no host handler or loaded module answers (disposition MISSING; v0 forced to 0)
//   switch   every dispatch of an UNBOUNDED jump-table site (tools/b0_gen_switch_inc.py, 15 sites) whose target is
//            not one of the table's extent entries = an index beyond the clipped extent (counts as a fail)
//   jumps    every indirect jump or call, and every return, whose target is not in the runtime's function table
//
// Hook points (all in .cpp files of the fork copy, none in a header the generated code includes: those are an ABI):
//   the fork's IOP emulator (ps2x/iop/iop_observer.h) and PS2Runtime::dispatchGuestBranch (ps2xSetBranchObserver).
#include "ps2_runtime.h"
#include "ps2x/iop/iop_observer.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <map>
#include <mutex>
#include <string>
#include <tuple>
#include <vector>

// Defined in the fork (src/lib/ps2_runtime.cpp); declared here, not in a header.
using Ps2BranchObserver = void (*)(PS2Runtime *, uint8_t *, R5900Context *, uint32_t target, uint32_t source, uint32_t kind);
void ps2xSetBranchObserver(Ps2BranchObserver observer);

namespace
{
    struct SwitchSite
    {
        uint32_t jr;      // the `jr` instruction
        uint32_t lw;      // the table load
        uint32_t table;   // table address
        int extent;       // clipped extent (entries)
        std::vector<uint32_t> targets;
    };

    const std::vector<SwitchSite> &sites()
    {
        static const std::vector<SwitchSite> v = {
#include "k1_switch_tables.inc"
        };
        return v;
    }

    struct State
    {
        bool cdvd = false, imports = false, sw = false, jumps = false;
        uint64_t limit = 400;
        std::mutex mu;
        std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
        // cdvdman#39 / #51
        struct Cd
        {
            uint64_t calls = 0, ret0 = 0, retNon0 = 0, lines = 0;
            uint64_t firstCycle = 0, lastCycle = 0;
            uint64_t burstStart = 0, burstCalls = 0; // consecutive zero returns of #39
            uint64_t bursts = 0, timeouts = 0, longestBurstCycles = 0;
        } cd39, cd51;
        // missing imports: (library, ordinal) -> count, first ra
        std::map<std::tuple<std::string, uint32_t>, std::pair<uint64_t, uint32_t>> missing;
        uint64_t missingLines = 0, missingTotal = 0;
        // switch
        uint64_t swSeen = 0, swIn = 0, swOut = 0, swLines = 0;
        std::map<uint32_t, uint64_t> swOutBySite;
        // jumps
        uint64_t dispatches[5] = {}, unknownTargets = 0, unknownLines = 0;
        std::map<std::tuple<uint32_t, uint32_t>, uint64_t> unknownBySite; // (source, target)
    };
    State g;
    std::atomic<bool> g_installed{false};

    constexpr uint64_t kIopHz = 36864000ull;
    constexpr uint64_t kBreakTimeoutCycles = 0x0AFC8000ull; // the drivers' limit, in IOP system-clock ticks (= 5.0 s at 36.864 MHz)
    constexpr uint64_t kBurstGapCycles = kIopHz / 10;        // calls further apart than 100 ms of IOP time are separate waits

    double hostMs()
    {
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - g.t0).count();
    }
    bool wanted(const char *list, const char *name)
    {
        if (!list || !*list)
            return false;
        if (std::strstr(list, "all"))
            return true;
        return std::strstr(list, name) != nullptr;
    }
    void closeBurst(State::Cd &c)
    {
        if (c.burstCalls == 0)
            return;
        ++c.bursts;
        const uint64_t span = c.lastCycle - c.burstStart;
        c.longestBurstCycles = std::max(c.longestBurstCycles, span);
        if (span >= kBreakTimeoutCycles)
        {
            ++c.timeouts;
            std::cout << "[k1:cdvd] #39 TIMEOUT-REACHED: " << c.burstCalls << " calls returned 0 over " << span << " IOP cycles ("
                      << static_cast<double>(span) / kIopHz << " s) from cycle " << c.burstStart << std::endl;
        }
        c.burstCalls = 0;
    }

    void onIopImport(const ps2x::iop::IopImportEvent &e)
    {
        std::lock_guard<std::mutex> lock(g.mu);
        if (g.cdvd && _stricmp(e.library, "cdvdman") == 0 && (e.ordinal == 39u || e.ordinal == 51u))
        {
            State::Cd &c = e.ordinal == 39u ? g.cd39 : g.cd51;
            const uint64_t prev = c.lastCycle;
            if (c.calls == 0)
                c.firstCycle = e.iopCycles;
            ++c.calls;
            (e.v0 == 0u ? c.ret0 : c.retNon0)++;
            if (e.ordinal == 39u)
            {
                // A burst = calls closer than 100 ms of IOP time that all return 0; a non-zero return or a gap ends it.
                if (c.burstCalls != 0 && (e.iopCycles - prev > kBurstGapCycles))
                    closeBurst(c);
                if (e.v0 == 0u)
                {
                    if (c.burstCalls == 0)
                        c.burstStart = e.iopCycles;
                    ++c.burstCalls;
                    c.lastCycle = e.iopCycles;
                }
                else
                {
                    c.lastCycle = e.iopCycles;
                    closeBurst(c);
                }
            }
            else
                c.lastCycle = e.iopCycles;
            if (c.lines < g.limit)
            {
                ++c.lines;
                std::cout << "[k1:cdvd] #" << e.ordinal << " call=" << c.calls << " ra=0x" << std::hex << e.ra << " a0=0x" << e.a0
                          << " a1=0x" << e.a1 << " a2=0x" << e.a2 << " a3=0x" << e.a3 << " -> v0=0x" << e.v0 << std::dec
                          << " disp=" << (e.disposition == 0 ? "handled" : e.disposition == 1 ? "module" : "MISSING")
                          << " iop_cyc=" << e.iopCycles << " d_cyc=" << (c.calls > 1 ? e.iopCycles - prev : 0) << " host_ms=" << hostMs()
                          << std::endl;
            }
            else if (c.lines == g.limit)
            {
                ++c.lines;
                std::cout << "[k1:cdvd] #" << e.ordinal << ": line limit reached (K1_B0_LOG_LIMIT), counting on" << std::endl;
            }
        }
        if (g.imports && e.disposition == 2)
        {
            ++g.missingTotal;
            auto &slot = g.missing[{e.library, e.ordinal}];
            if (slot.first++ == 0)
                slot.second = e.ra;
            if (g.missingLines < g.limit && slot.first <= 3)
            {
                ++g.missingLines;
                std::cout << "[k1:import-missing] " << e.library << "#" << e.ordinal << " version=0x" << std::hex << e.version << " ra=0x"
                          << e.ra << " a0=0x" << e.a0 << " a1=0x" << e.a1 << " a2=0x" << e.a2 << " a3=0x" << e.a3 << std::dec
                          << " (v0 forced to 0) iop_cyc=" << e.iopCycles << " host_ms=" << hostMs() << " n=" << slot.first << std::endl;
            }
        }
    }

    uint32_t gpr32(const R5900Context *ctx, int i)
    {
        return static_cast<uint32_t>(_mm_cvtsi128_si32(ctx->r[i]));
    }

    void onBranch(PS2Runtime *rt, uint8_t *, R5900Context *ctx, uint32_t target, uint32_t source, uint32_t kind)
    {
        std::lock_guard<std::mutex> lock(g.mu);
        if (kind < 5)
            ++g.dispatches[kind];
        if (g.sw && kind == PS2_GUEST_BRANCH_INDIRECT_JUMP)
        {
            for (const SwitchSite &s : sites())
            {
                if (s.jr != source)
                    continue;
                ++g.swSeen;
                bool inExtent = false;
                for (uint32_t t : s.targets)
                    inExtent = inExtent || t == target;
                if (inExtent)
                {
                    ++g.swIn;
                    break;
                }
                ++g.swOut;
                ++g.swOutBySite[s.jr];
                if (g.swLines < g.limit)
                {
                    ++g.swLines;
                    // Candidate index: a register holding an address inside [table, table + 64 KB), 4-aligned (the lw address).
                    std::cout << "[k1:switch-oob] FAIL site jr=0x" << std::hex << s.jr << " table=0x" << s.table << " extent=" << std::dec
                              << s.extent << " target=0x" << std::hex << target;
                    for (int r = 1; r < 32; ++r)
                    {
                        const uint32_t v = gpr32(ctx, r);
                        if (v >= s.table && v < s.table + 0x10000u && (v & 3u) == 0)
                            std::cout << " index_candidate(r" << std::dec << r << ")=" << (v - s.table) / 4 << std::hex;
                    }
                    std::cout << std::dec << " host_ms=" << hostMs() << std::endl;
                }
                break;
            }
        }
        if (g.jumps && kind != PS2_GUEST_BRANCH_DIRECT_JUMP && kind != PS2_GUEST_BRANCH_DIRECT_CALL && !rt->hasFunction(target))
        {
            ++g.unknownTargets;
            const uint64_t n = ++g.unknownBySite[{source, target}];
            if (g.unknownLines < g.limit && n <= 3)
            {
                ++g.unknownLines;
                static const char *const names[5] = {"jump", "call", "indirect-jump", "indirect-call", "return"};
                std::cout << "[k1:unknown-target] " << (kind < 5 ? names[kind] : "?") << " source=0x" << std::hex << source << " target=0x"
                          << target << " ra=0x" << gpr32(ctx, 31) << std::dec << " n=" << n << " host_ms=" << hostMs() << std::endl;
            }
        }
    }
}

namespace kessen2
{
    // Called once after the runtime exists (the IOP and the dispatcher read the observers when they run).
    void k1InstrumentInstall()
    {
        const char *list = std::getenv("K1_B0_LOG");
        if (!list || !*list)
            return;
        g.cdvd = wanted(list, "cdvd");
        g.imports = wanted(list, "imports");
        g.sw = wanted(list, "switch");
        g.jumps = wanted(list, "jumps");
        if (const char *v = std::getenv("K1_B0_LOG_LIMIT"); v && std::atoll(v) > 0)
            g.limit = static_cast<uint64_t>(std::atoll(v));
        if (g.cdvd || g.imports)
            ps2x::iop::iopSetImportObserver(&onIopImport);
        if (g.sw || g.jumps)
            ps2xSetBranchObserver(&onBranch);
        g_installed = true;
        std::cout << "[k1:b0] instrumentation on: K1_B0_LOG=" << list << " cdvd=" << g.cdvd << " imports=" << g.imports << " switch=" << g.sw
                  << " (" << sites().size() << " unbounded sites) jumps=" << g.jumps << " limit=" << g.limit << std::endl;
    }

    // At the end of a run: exact counts for every category that was switched on.
    void k1InstrumentReport()
    {
        if (!g_installed)
            return;
        std::lock_guard<std::mutex> lock(g.mu);
        closeBurst(g.cd39);
        if (g.cdvd)
        {
            for (int k = 0; k < 2; ++k)
            {
                const State::Cd &c = k == 0 ? g.cd39 : g.cd51;
                std::cout << "[k1:cdvd] summary #" << (k == 0 ? 39 : 51) << " calls=" << c.calls << " ret0=" << c.ret0 << " retNonZero=" << c.retNon0
                          << " first_cyc=" << c.firstCycle << " last_cyc=" << c.lastCycle;
                if (k == 0)
                    std::cout << " bursts=" << c.bursts << " timeouts_reached=" << c.timeouts << " longest_burst_s="
                              << static_cast<double>(c.longestBurstCycles) / kIopHz << (c.timeouts ? "  => FAIL (return 1 per plan)" : "");
                std::cout << std::endl;
            }
        }
        if (g.imports)
        {
            std::cout << "[k1:import-missing] summary total=" << g.missingTotal << " distinct=" << g.missing.size() << std::endl;
            for (const auto &[key, v] : g.missing)
                std::cout << "[k1:import-missing]   " << std::get<0>(key) << "#" << std::get<1>(key) << " calls=" << v.first << " first_ra=0x" << std::hex
                          << v.second << std::dec << std::endl;
        }
        if (g.sw)
        {
            std::cout << "[k1:switch] summary unbounded-site dispatches=" << g.swSeen << " in_extent=" << g.swIn << " out_of_extent=" << g.swOut
                      << (g.swOut ? "  => FAIL" : "  => ok") << std::endl;
            for (const auto &[site, n] : g.swOutBySite)
                std::cout << "[k1:switch]   site jr=0x" << std::hex << site << std::dec << " out_of_extent=" << n << std::endl;
        }
        if (g.jumps)
        {
            std::cout << "[k1:jumps] summary dispatches: jump=" << g.dispatches[0] << " call=" << g.dispatches[1] << " indirect-jump=" << g.dispatches[2]
                      << " indirect-call=" << g.dispatches[3] << " return=" << g.dispatches[4] << " unknown_targets=" << g.unknownTargets
                      << " distinct=" << g.unknownBySite.size() << std::endl;
        }
    }
}
