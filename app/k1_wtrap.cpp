#include "k1_wtrap.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <atomic>

namespace k1trap
{
    namespace
    {
        constexpr size_t kPage = 4096;
        constexpr size_t kMaxPages = 16384;
        constexpr uint32_t kMaxRecords = 256;

        uint8_t *g_ram = nullptr;
        size_t g_size = 0;
        uint8_t *g_first = nullptr; // first whole page inside guest RAM
        size_t g_pages = 0;
        Capture g_capture = nullptr;
        std::atomic<uint8_t> g_armed[kMaxPages]; // 1 while the page is read-only by us
        std::atomic<uint8_t> g_ours[kMaxPages];  // 1 once we ever tried to protect it (set before protecting)
        SRWLOCK g_lock = SRWLOCK_INIT;           // page protection and records
        Record g_records[kMaxRecords];
        uint32_t g_count = 0;
        std::atomic<uint32_t> g_dropped{0};

        void setPage(size_t page, bool readOnly)
        {
            DWORD old = 0;
            if (readOnly)
                g_ours[page].store(1); // before the page can fault
            if (VirtualProtect(g_first + page * kPage, kPage, readOnly ? PAGE_READONLY : PAGE_READWRITE, &old))
                g_armed[page].store(readOnly);
        }

        int unwind(const CONTEXT &at, uint64_t *out)
        {
            CONTEXT c = at;
            int n = 0;
            while (n < kFrames && c.Rip)
            {
                out[n++] = c.Rip;
                DWORD64 base = 0;
                if (PRUNTIME_FUNCTION fn = RtlLookupFunctionEntry(c.Rip, &base, nullptr))
                {
                    void *handlerData = nullptr;
                    DWORD64 establisher = 0;
                    RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, fn, &c, &handlerData, &establisher, nullptr);
                }
                else // a leaf function: the return address is on top of the stack
                {
                    MEMORY_BASIC_INFORMATION mbi;
                    if (!VirtualQuery(reinterpret_cast<const void *>(c.Rsp), &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT ||
                        (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)))
                        break;
                    c.Rip = *reinterpret_cast<const DWORD64 *>(c.Rsp);
                    c.Rsp += 8;
                }
            }
            return n;
        }

        bool writable(const void *at)
        {
            MEMORY_BASIC_INFORMATION mbi;
            return VirtualQuery(at, &mbi, sizeof(mbi)) && mbi.Protect == PAGE_READWRITE;
        }

        LONG CALLBACK onFault(EXCEPTION_POINTERS *ep)
        {
            const EXCEPTION_RECORD &er = *ep->ExceptionRecord;
            if (er.ExceptionCode != EXCEPTION_ACCESS_VIOLATION || er.NumberParameters < 2 || er.ExceptionInformation[0] != 1)
                return EXCEPTION_CONTINUE_SEARCH;
            uint8_t *at = reinterpret_cast<uint8_t *>(er.ExceptionInformation[1]);
            if (at < g_first || at >= g_first + g_pages * kPage)
                return EXCEPTION_CONTINUE_SEARCH;
            const size_t page = static_cast<size_t>(at - g_first) / kPage;
            if (!g_ours[page].load())
                return EXCEPTION_CONTINUE_SEARCH;
            Record r; // filled before the lock: unwinding and the callback must not run under it
            r.address = static_cast<uint32_t>(at - g_ram);
            r.frames = unwind(*ep->ContextRecord, r.stack);
            if (g_capture)
                g_capture(r);
            LONG answer = EXCEPTION_CONTINUE_EXECUTION;
            AcquireSRWLockExclusive(&g_lock);
            if (g_armed[page].load())
            {
                setPage(page, false);
                if (g_armed[page].load())
                    answer = EXCEPTION_CONTINUE_SEARCH; // could not reopen: never retry forever
            }
            else if (!writable(at)) // else another thread opened it meanwhile: just retry
                answer = EXCEPTION_CONTINUE_SEARCH; // someone else's protection, not ours
            if (answer == EXCEPTION_CONTINUE_EXECUTION) // the write happens, so record it whoever opened the page
            {
                if (g_count < kMaxRecords)
                    g_records[g_count++] = r;
                else
                    ++g_dropped;
            }
            ReleaseSRWLockExclusive(&g_lock);
            return answer;
        }
    }

    bool install(uint8_t *ram, size_t size, Capture capture)
    {
        if (g_ram || !ram || size < 2 * kPage) // at least one whole page inside
            return false;
        g_first = reinterpret_cast<uint8_t *>((reinterpret_cast<uintptr_t>(ram) + kPage - 1) & ~(kPage - 1));
        g_pages = std::min(kMaxPages, static_cast<size_t>(ram + size - g_first) / kPage);
        g_size = size;
        g_capture = capture;
        g_ram = ram;
        if (AddVectoredExceptionHandler(1, onFault))
            return true;
        g_ram = nullptr; // nothing may be protected without the handler
        return false;
    }

    void arm(const std::vector<std::pair<uint32_t, uint32_t>> &ranges, const std::vector<std::pair<uint32_t, uint32_t>> &open)
    {
        if (!g_ram)
            return;
        std::vector<uint8_t> want(g_pages, 0);
        for (const auto &[begin, end] : ranges)
        {
            const uint8_t *a = g_ram + std::min<size_t>(begin, g_size), *b = g_ram + std::min<size_t>(end, g_size);
            size_t page = a <= g_first ? 0 : (static_cast<size_t>(a - g_first) + kPage - 1) / kPage;
            for (; page < g_pages && g_first + (page + 1) * kPage <= b; ++page)
                want[page] = 1;
        }
        for (const auto &[begin, bytes] : open)
        {
            const uint8_t *a = g_ram + std::min<size_t>(begin, g_size),
                          *b = g_ram + std::min<size_t>(g_size, static_cast<size_t>(begin) + bytes);
            for (size_t page = a <= g_first ? 0 : static_cast<size_t>(a - g_first) / kPage;
                 bytes != 0 && page < g_pages && g_first + page * kPage < b; ++page)
                want[page] = 0;
        }
        AcquireSRWLockExclusive(&g_lock);
        for (size_t page = 0; page < g_pages; ++page)
            if (want[page] != g_armed[page].load(std::memory_order_relaxed))
                setPage(page, want[page] != 0);
        ReleaseSRWLockExclusive(&g_lock);
    }

    void release(uint32_t begin, uint32_t bytes)
    {
        if (!g_ram || bytes == 0 || begin >= g_size)
            return;
        const uint8_t *a = g_ram + begin, *b = g_ram + std::min<size_t>(g_size, static_cast<size_t>(begin) + bytes);
        AcquireSRWLockExclusive(&g_lock);
        for (size_t page = a <= g_first ? 0 : static_cast<size_t>(a - g_first) / kPage;
             page < g_pages && g_first + page * kPage < b; ++page)
            if (g_armed[page].load(std::memory_order_relaxed))
                setPage(page, false);
        ReleaseSRWLockExclusive(&g_lock);
    }

    std::vector<Record> drain()
    {
        std::vector<Record> out;
        out.reserve(kMaxRecords); // no allocation while the lock is held
        AcquireSRWLockExclusive(&g_lock);
        out.assign(g_records, g_records + g_count);
        g_count = 0;
        ReleaseSRWLockExclusive(&g_lock);
        return out;
    }

    uint32_t armedPages()
    {
        uint32_t n = 0;
        for (size_t page = 0; page < g_pages; ++page)
            n += g_armed[page].load(std::memory_order_relaxed);
        return n;
    }

    uint32_t dropped() { return g_dropped; }
}
