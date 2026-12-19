// Offline test of the IOP root-counter model (ps2xIOP iop_timer_counter.h). No game data.
// Build: tools\build_test_timer_counter.bat -> work\timerirq2\test_timer_counter.exe
#include "iop_timer_counter.h"

#include <cstdint>
#include <cstdio>

using ps2x::iop::detail::IopTimerCounter;

namespace
{
    int g_failures = 0;

    void check(bool ok, const char *what, unsigned long long got = 0, unsigned long long want = 0)
    {
        if (!ok)
        {
            ++g_failures;
            std::printf("FAIL: %s (got %llu, want %llu)\n", what, got, want);
        }
    }

    constexpr uint64_t kIop = 36'864'000ull;
    constexpr uint64_t kHline = 15'734ull;

    // IOP-clock 16-bit counter: 1 tick per cycle.
    IopTimerCounter cycleCounter()
    {
        IopTimerCounter t;
        t.configure(16u, kIop, kIop);
        return t;
    }

    void targetResetRepeat()
    {
        IopTimerCounter t = cycleCounter();
        t.setCompare(0u, 100u);
        t.writeMode(1000u, 0x58u); // reset on target, IRQ on target, repeat
        check(t.nextIrqCycle() == 1100u, "repeat: first deadline", t.nextIrqCycle(), 1100u);
        t.advance(1099u);
        check(!t.pending(), "repeat: nothing before target");
        check(t.counter(1099u) == 99u, "repeat: counter 99", t.counter(1099u), 99u);
        t.advance(1100u);
        check(t.pending(), "repeat: pending at target");
        check(t.counter(1100u) == 0u, "repeat: counter reset at target", t.counter(1100u), 0u);
        check(t.nextIrqCycle() == UINT64_MAX, "repeat: no deadline while pending");
        t.clearPending();
        check(t.nextIrqCycle() == 1200u, "repeat: next deadline from the scheduled event", t.nextIrqCycle(), 1200u);
        const uint32_t status = t.readStatus(1150u);
        check((status & 0x800u) != 0u && (status & 0x400u) != 0u, "repeat: status bits 11 and 10", status, 0xC58u);
        check((t.readStatus(1150u) & 0x800u) == 0u, "repeat: bit 11 cleared by the read");
        // Late service: 256 cycles late keeps the phase.
        t.advance(1456u);
        check(t.pending(), "late: pending");
        check(t.counter(1456u) == 56u, "late: phase kept", t.counter(1456u), 56u);
        check(t.coalesced() == 2u, "late: three targets coalesced into one request", t.coalesced(), 2u);
        t.clearPending();
        check(t.nextIrqCycle() == 1500u, "late: next deadline on the original grid", t.nextIrqCycle(), 1500u);
    }

    void oneShotKeepsCounting()
    {
        IopTimerCounter t = cycleCounter();
        t.setCompare(0u, 100u);
        t.writeMode(0u, 0x18u); // reset on target, IRQ on target, one-shot
        t.advance(100u);
        check(t.pending(), "one-shot: first IRQ");
        t.clearPending();
        check(t.nextIrqCycle() == UINT64_MAX, "one-shot: no second deadline");
        t.advance(350u);
        check(!t.pending(), "one-shot: no second IRQ");
        check(t.counter(350u) == 50u, "one-shot: counter keeps resetting at target", t.counter(350u), 50u);
        check((t.readStatus(350u) & 0x800u) != 0u, "one-shot: target flag still set");
        t.writeMode(400u, 0x18u);
        check(t.nextIrqCycle() == 500u, "one-shot: mode write re-arms", t.nextIrqCycle(), 500u);
    }

    void overflowWithoutIrq()
    {
        IopTimerCounter t = cycleCounter();
        t.setCompare(0u, 0x8000u);
        t.writeMode(0u, 0x40u); // free running, no IRQ bits
        check(t.nextIrqCycle() == UINT64_MAX, "no-irq: no deadline");
        const uint32_t status = t.readStatus(0x10000u + 5u);
        check((status & 0x1000u) != 0u && (status & 0x800u) != 0u, "no-irq: overflow and target flags", status, 0x1800u);
        check(!t.pending(), "no-irq: nothing pending");
        // Overflow IRQ with reset on target below 0xFFFF never overflows.
        IopTimerCounter r = cycleCounter();
        r.setCompare(0u, 100u);
        r.writeMode(0u, 0x68u);
        check(r.nextIrqCycle() == UINT64_MAX, "0x68: no overflow deadline");
        r.advance(1'000'000u);
        check(!r.pending(), "0x68: no spurious overflow IRQ");
        // Both due in one service: both flags.
        IopTimerCounter b = cycleCounter();
        b.setCompare(0u, 0xFFF0u);
        b.writeMode(0u, 0x70u); // IRQ on target and overflow, repeat, no reset
        check(b.nextIrqCycle() == 0xFFF0u, "both: target first", b.nextIrqCycle(), 0xFFF0u);
        b.advance(0x10010u);
        check(b.pending(), "both: pending");
        const uint32_t s2 = b.readStatus(0x10010u);
        check((s2 & 0x1800u) == 0x1800u, "both: both flags", s2, 0x1800u);
    }

    void maskedThenDelivered()
    {
        // The caller holds the request (line masked) by not clearing it: no deadlines meanwhile, the
        // counter runs on, and the request goes out once when cleared; the grid is unchanged afterwards.
        IopTimerCounter t = cycleCounter();
        t.setCompare(0u, 100u);
        t.writeMode(0u, 0x58u);
        t.advance(100u);
        check(t.pending(), "masked: latched");
        for (uint64_t c = 150u; c < 1000u; c += 50u)
        {
            t.advance(c);
            check(t.nextIrqCycle() == UINT64_MAX, "masked: no deadline while held");
        }
        check(t.assertions() == 1u, "masked: one assertion while held", t.assertions(), 1u);
        t.clearPending(); // delivered at 950 (last service)
        check(t.nextIrqCycle() == 1000u, "masked: grid resumes", t.nextIrqCycle(), 1000u);
    }

    void handlerWriteSupersedes()
    {
        IopTimerCounter t = cycleCounter();
        t.setCompare(0u, 100u);
        t.writeMode(0u, 0x58u);
        t.advance(100u); // the service applies the event before the handler runs
        check(t.counter(100u) == 0u, "handler: sees the reset counter", t.counter(100u), 0u);
        t.clearPending();
        t.setCounter(110u, 90u); // handler writes the counter
        check(t.counter(110u) == 90u, "handler: counter write stands", t.counter(110u), 90u);
        check(t.nextIrqCycle() == 120u, "handler: deadline follows the write", t.nextIrqCycle(), 120u);
        t.setCompare(115u, 200u); // and the compare
        check(t.nextIrqCycle() == 220u, "handler: deadline follows the new compare", t.nextIrqCycle(), 220u);
    }

    void toggleMode()
    {
        IopTimerCounter t = cycleCounter();
        t.setCompare(0u, 100u);
        t.writeMode(0u, 0xD8u); // toggle, repeat, IRQ on target, reset on target
        t.advance(100u);
        check(t.pending(), "toggle: first condition asserts");
        check((t.readStatus(100u) & 0x400u) == 0u, "toggle: bit 10 low after IRQ");
        t.clearPending();
        t.advance(200u);
        check(!t.pending(), "toggle: second condition only toggles back");
        check((t.readStatus(200u) & 0x400u) != 0u, "toggle: bit 10 high again");
        t.advance(300u);
        check(t.pending(), "toggle: third condition asserts");
    }

    void kessoundTick()
    {
        // KESSOUND: 16-bit HLINE timer, mode 0x158, compare 0x42: 238.39 Hz, no drift over 10 s.
        IopTimerCounter t;
        t.configure(16u, kHline, kIop);
        t.setCompare(0u, 0x42u);
        t.writeMode(0u, 0x158u);
        uint64_t count = 0u;
        uint64_t now = 0u;
        while (now < 10u * kIop)
        {
            const uint64_t due = t.nextIrqCycle();
            now = due + 200u; // serviced late every time
            t.advance(now);
            if (t.pending())
            {
                ++count;
                t.clearPending();
            }
        }
        const uint64_t want = (10u * kIop * kHline) / (66u * kIop); // 2383 periods in 10 s
        check(count >= want && count <= want + 1u, "kessound: 238 Hz", count, want);
        check(t.coalesced() == 0u, "kessound: nothing coalesced", t.coalesced(), 0u);
        check(t.counter(now) < 0x42u, "kessound: counter stays below compare", t.counter(now), 0x42u);
    }

    void thirtyTwoBit()
    {
        IopTimerCounter t;
        t.configure(32u, kIop, kIop * 256u); // prescale 256
        t.setCompare(0u, 0x10000u);           // above 16 bits: must survive
        t.writeMode(0u, 0x58u);
        check(t.compare() == 0x10000u, "32-bit: compare kept", t.compare(), 0x10000u);
        check(t.nextIrqCycle() == 0x10000ull * 256u, "32-bit: deadline", t.nextIrqCycle(), 0x10000ull * 256u);
        // Hours of run time do not overflow the tick maths.
        t.advance(100ull * 3600u * kIop);
        check(t.pending(), "32-bit: pending after hours");
    }

    // Round 3 (work/review/timerirq2-codex.md) cases.
    void writeAllOnes32()
    {
        IopTimerCounter t;
        t.configure(32u, 1u, 1u);
        t.writeMode(0u, 0x60u); // IRQ on overflow, repeat
        t.setCounter(10u, 0xFFFFFFFFu);
        check(t.counter(10u) == 0xFFFFFFFFu, "32-bit: 0xFFFFFFFF written", t.counter(10u), 0xFFFFFFFFu);
        check(t.nextIrqCycle() == 11u, "32-bit: overflow one tick later", t.nextIrqCycle(), 11u);
        t.advance(11u);
        check(t.pending(), "32-bit: overflow IRQ at 11");
    }

    void pixelClockPhase()
    {
        // Pixel clock tick edges: 3, 6, 9, 11, 14 cycles. Compare rewrites must not move them.
        IopTimerCounter t;
        t.configure(16u, 13'500'000u, kIop);
        t.setCompare(0u, 0x8000u);
        t.writeMode(0u, 0x40u);
        t.setCompare(3u, 0x8000u);
        check(t.counter(11u) == 4u, "pixel: fourth tick still at cycle 11", t.counter(11u), 4u);
        t.setCompare(6u, 0x8000u);
        t.setCompare(9u, 0x8000u);
        t.setCounter(9u, 3u);
        check(t.counter(10u) == 3u && t.counter(11u) == 4u, "pixel: repeated writes keep the edges", t.counter(11u), 4u);
        check(t.counter(14u) == 5u, "pixel: fifth tick at 14", t.counter(14u), 5u);
    }

    void toggleAndOneShotAccounting()
    {
        IopTimerCounter t = cycleCounter();
        t.setCompare(0u, 100u);
        t.writeMode(0u, 0xD8u); // toggle repeat: three late conditions = two assertions
        t.advance(300u);
        check(t.pending() && t.assertions() == 1u, "toggle-late: one pending request", t.assertions(), 1u);
        check(t.coalesced() == 1u, "toggle-late: one coalesced", t.coalesced(), 1u);
        IopTimerCounter o = cycleCounter();
        o.setCompare(0u, 100u);
        o.writeMode(0u, 0x18u); // one-shot over 100 periods
        o.advance(10'000u);
        check(o.assertions() == 1u && o.coalesced() == 0u, "one-shot-late: one assertion, none coalesced",
              o.coalesced(), 0u);
    }

    void horizon()
    {
        IopTimerCounter t = cycleCounter();
        t.setCompare(0u, 0xFFF0u);
        t.writeMode(0u, 0x70u);
        const uint64_t late = UINT64_MAX - 10u;
        check(t.counter(late) == (late & 0xFFFFu), "horizon: counter", t.counter(late), late & 0xFFFFu);
        t.advance(late);
        t.clearPending();
        check(t.nextIrqCycle() == UINT64_MAX, "horizon: deadline saturates", t.nextIrqCycle(), UINT64_MAX);
    }

    void horizonFractional()
    {
        // Round 4: prescale 256, next overflow deadline at tick 2^56 = cycle 2^64 (whole * den plus a
        // non-zero fractional part wrapped to cycle 0 before the saturation check).
        IopTimerCounter t;
        t.configure(32u, kIop, kIop * 256u);
        t.setCompare(0u, 0u);
        t.writeMode(0u, 0x60u); // IRQ on overflow, repeat
        const uint64_t now = UINT64_MAX - 2559u; // = 2^64 - 2560 -> tick 2^56 - 10
        t.advance(now);
        t.clearPending();
        check(t.counter(now) == 0xFFFFFFF6u, "horizon-frac: counter 2^32 - 10", t.counter(now), 0xFFFFFFF6u);
        check(t.nextIrqCycle() == UINT64_MAX, "horizon-frac: deadline at 2^64 saturates", t.nextIrqCycle(),
              UINT64_MAX);
    }

    void irqGate()
    {
        using Gate = ps2x::iop::detail::IopIrqGate;
        const uint64_t limit = kIop / 20u; // 50 ms
        const uint64_t ms = kIop / 1000u;
        // Line masked 60 ms with CPU interrupts on, then a fresh CpuSuspendIntr and the line enabled.
        Gate g;
        for (uint64_t t = 0u; t <= 60u * ms; t += ms)
            check(g.decide(false, true, 0u, t, limit, false) == Gate::Decision::Hold, "gate: masked line holds");
        check(g.decide(true, false, 1u, 60u * ms + 1u, limit, false) == Gate::Decision::Hold,
              "gate: fresh suspension is not forced");
        check(g.decide(true, false, 1u, 60u * ms + 40u * ms, limit, false) == Gate::Decision::Hold,
              "gate: 40 ms off holds");
        check(g.decide(true, false, 1u, 60u * ms + 51u * ms, limit, false) == Gate::Decision::DeliverForced,
              "gate: 51 ms continuous off forces (compat)");
        check(g.decide(true, false, 1u, 60u * ms + 51u * ms, limit, true) == Gate::Decision::Hold,
              "gate: strict never forces");
        check(g.decide(false, false, 1u, 200u * ms, limit, false) == Gate::Decision::Hold,
              "gate: masked line never forced, even with CPU off long");
        // Two separate off stretches (on->off twice between observations) do not add up.
        Gate d;
        d.observeCpu(false, 1u, 0u);
        d.observeCpu(false, 2u, 30u * ms); // re-enabled and suspended again in between
        check(d.decide(true, false, 2u, 60u * ms, limit, false) == Gate::Decision::Hold,
              "gate: discontinuous off stretches do not force");
        d.observeCpu(true, 2u, 61u * ms);
        check(d.decide(true, true, 2u, 61u * ms, limit, false) == Gate::Decision::Deliver, "gate: CPU on delivers");
    }
}

int main()
{
    writeAllOnes32();
    pixelClockPhase();
    toggleAndOneShotAccounting();
    horizon();
    horizonFractional();
    irqGate();
    targetResetRepeat();
    oneShotKeepsCounting();
    overflowWithoutIrq();
    maskedThenDelivered();
    handlerWriteSupersedes();
    toggleMode();
    kessoundTick();
    thirtyTwoBit();
    if (g_failures == 0)
        std::printf("test_timer_counter: all passed\n");
    return g_failures == 0 ? 0 : 1;
}
