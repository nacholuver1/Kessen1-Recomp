#include "k1_tripwire.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace k1trip
{
    namespace
    {
        uint32_t read32(const uint8_t *ram, uint32_t address)
        {
            uint32_t v = 0;
            std::memcpy(&v, ram + address, 4);
            return v;
        }

        // The compressed copy of model i, or 0 when the entry holds none.
        uint32_t compressedAddress(const uint8_t *ram, uint32_t i)
        {
            const uint32_t entry = kModelTable + i * 12u;
            if (ram[entry + 8] == 0)
                return 0;
            return read32(ram, entry + 4) & (kRamSize - 1u);
        }

        std::string hexBytes(const uint8_t *p, size_t n)
        {
            std::string s;
            char b[4];
            for (size_t i = 0; i < n; ++i)
            {
                std::snprintf(b, sizeof(b), "%02x", p[i]);
                s += b;
            }
            return s;
        }
    }

    std::vector<std::string> Tripwire::noteRead(const uint8_t *ram, uint32_t dest, uint32_t sectors)
    {
        std::vector<std::string> out;
        const uint32_t begin = dest & (kRamSize - 1u);
        if (sectors == 0 || sectors > kRamSize / 2048u)
            return out;
        const uint32_t end = std::min(kRamSize, begin + sectors * 2048u);
        cutAtNeighbours(ram);
        for (uint32_t i = 0; i < kModelCount; ++i)
        {
            Watch &w = m_watch[i];
            if (w.address == 0 || begin >= w.address + w.copy.size() || end <= w.address)
                continue;
            if (compressedAddress(ram, i) != w.address) // freed: the memory is being reused
            {
                w = Watch{};
                continue;
            }
            char line[160]; // still in use: nothing should be read over it
            std::snprintf(line, sizeof(line), "TRIPPED model %u: disc read of %u sectors into %08X requested over it (%08X, %zu bytes)",
                          i, sectors, begin, w.address, w.copy.size());
            out.push_back(line);
            const uint32_t from = std::max(begin, w.address) - w.address;
            const uint32_t to = std::min<uint32_t>(end - w.address, static_cast<uint32_t>(w.copy.size()));
            w.refresh.push_back({from, to});
        }
        // Older reads keep the parts this one does not cover.
        std::vector<Range> kept;
        for (const Range &r : m_reads)
        {
            if (r.begin < begin)
                kept.push_back({r.begin, std::min(r.end, begin)});
            if (r.end > end)
                kept.push_back({std::max(r.begin, end), r.end});
        }
        kept.push_back({begin, end});
        m_reads.swap(kept);
        return out;
    }

    void Tripwire::cutAtNeighbours(const uint8_t *ram)
    {
        for (uint32_t j = 0; j < kModelCount; ++j)
        {
            const uint32_t a = compressedAddress(ram, j);
            for (Watch &w : m_watch)
                if (w.address != 0 && a > w.address && a - w.address < w.copy.size())
                    w.copy.resize(a - w.address);
        }
    }

    std::vector<std::string> Tripwire::check(const uint8_t *ram)
    {
        std::vector<std::string> out;
        uint32_t address[kModelCount];
        for (uint32_t i = 0; i < kModelCount; ++i)
            address[i] = compressedAddress(ram, i);
        m_unwatched = 0;
        cutAtNeighbours(ram);
        for (uint32_t i = 0; i < kModelCount; ++i)
        {
            Watch &w = m_watch[i];
            const uint32_t a = address[i];
            if (a == 0)
            {
                w = Watch{};
                continue;
            }
            if (w.address != a)
            {
                w = Watch{};
                uint32_t end = 0;
                for (const Range &r : m_reads)
                    if (a >= r.begin && a < r.end)
                        end = r.end;
                for (uint32_t j = 0; j < kModelCount; ++j) // several models in one read: stop at the next one
                    if (address[j] > a)
                        end = std::min(end, address[j]);
                if (end <= a || end - a > kMaxModelBytes)
                {
                    ++m_unwatched;
                    continue;
                }
                w.address = a;
                w.copy.assign(ram + a, ram + end);
                continue;
            }
            const uint8_t *now = ram + a;
            const size_t n = w.copy.size();
            for (const Range &r : w.refresh)
                if (r.begin < n)
                    std::memcpy(w.copy.data() + r.begin, now + r.begin, std::min<size_t>(r.end, n) - r.begin);
            w.refresh.clear();
            if (std::memcmp(now, w.copy.data(), n) == 0)
                continue;
            size_t first = 0, last = n - 1, changed = 0;
            while (first < last && now[first] == w.copy[first])
                ++first;
            while (last > first && now[last] == w.copy[last])
                --last;
            for (size_t k = first; k <= last; ++k)
                changed += now[k] != w.copy[k];
            const size_t show = std::min<size_t>(48, last - first + 1);
            char line[200];
            std::snprintf(line, sizeof(line), "TRIPPED model %u at %08X: %zu bytes changed, %08X-%08X", i, a, changed,
                          a + static_cast<uint32_t>(first), a + static_cast<uint32_t>(last));
            out.push_back(std::string(line) + " old " + hexBytes(w.copy.data() + first, show) + " new " + hexBytes(now + first, show));
            w.copy.assign(now, now + n);
        }
        return out;
    }

    std::vector<std::pair<uint32_t, uint32_t>> Tripwire::watchedRanges() const
    {
        std::vector<std::pair<uint32_t, uint32_t>> out;
        for (const Watch &w : m_watch)
            if (w.address != 0)
                out.emplace_back(w.address, w.address + static_cast<uint32_t>(w.copy.size()));
        return out;
    }

    uint32_t Tripwire::watchedModels() const
    {
        uint32_t n = 0;
        for (const Watch &w : m_watch)
            n += w.address != 0;
        return n;
    }

    uint64_t Tripwire::watchedBytes() const
    {
        uint64_t n = 0;
        for (const Watch &w : m_watch)
            n += w.copy.size();
        return n;
    }
}
