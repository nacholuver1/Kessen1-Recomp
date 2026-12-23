#include "hd_tag.h"

#include <bitset>
#include <cstring>
#include <mutex>

namespace kessen2::hdtag
{
    namespace
    {
        constexpr int kBlockW = 16, kBlocksX = kWidth / kBlockW, kBlocksY = kShownRows / kBlockW;
        constexpr int kBlocks = kBlocksX * kBlocksY;
        constexpr size_t kBlockBytes = kBlockW * kBlockW * 4;
        constexpr uint32_t kBufferBlocks = kWidth * kShownRows / 64; // a 640 x 448 CT32 buffer in 64-word blocks

        uint64_t blockHash(const uint8_t *p, int bx, int by)
        {
            uint64_t h = 0xcbf29ce484222325ull ^ (uint64_t(by * kBlocksX + bx) * 0x9E3779B97F4A7C15ull);
            for (size_t i = 0; i < kBlockBytes; i += 8)
            {
                uint64_t w;
                std::memcpy(&w, p + i, 8);
                h = (h ^ w) * 0x100000001b3ull;
                h ^= h >> 32;
            }
            return h;
        }

        // The last pictures handed to the game. Identical pictures (black) hash alike: the newest is taken, and looks the same.
        struct Known
        {
            uint64_t hash = 0, tag = 0;
        };
        constexpr int kKnown = 32;
        std::mutex g_mu; // g_known: the HLE and the GS wrapper both run on the game thread today; the lock keeps it true if not
        Known g_known[kKnown];
        int g_next = 0;

        struct Buffer
        {
            uint32_t dbp = ~0u;
            uint64_t sum = 0, tag = 0;
            std::bitset<kBlocks> seen; // each block once; written again = no longer a known picture
        };
        Buffer g_buffers[4];
        std::mutex g_trackMu; // packets come from the game thread and the VU1 worker (ps2_host_gs.h); taken before g_mu

        struct Path // a GIF tag may be split over packets
        {
            uint32_t nloop = 0, flg = 0, nreg = 0, reg = 0;
            uint64_t regs = 0;
        };
        Path g_paths[3];

        uint32_t g_dbp = 0, g_dbw = 0, g_dpsm = 0, g_dx = 0, g_dy = 0, g_w = 0, g_h = 0;
        size_t g_want = 0, g_got = 0; // bytes of the running host-to-local transfer
        uint8_t g_block[kBlockBytes];
        uint32_t g_running = 0; // the buffer it goes into
        int g_bx = 0, g_by = 0; // and its place there (taken when it starts: TRXPOS may be written again meanwhile)

        bool g_isBlock = false; // the running transfer is one 16 x 16 piece of a movie picture

        void clearAll() // and the block being written: its bytes so far may no longer be what is there
        {
            for (Buffer &b : g_buffers)
                b = Buffer{};
            g_isBlock = false;
        }

        Buffer &buffer(uint32_t dbp)
        {
            for (Buffer &b : g_buffers)
                if (b.dbp == dbp)
                    return b;
            static int victim = 0;
            Buffer &b = g_buffers[victim++ % 4];
            b = Buffer{};
            b.dbp = dbp;
            return b;
        }

        // Forgets every buffer a write to [from, from + blocks) reaches, except the one that starts at keep.
        void spoil(uint32_t from, uint32_t blocks, uint32_t keep = ~0u)
        {
            for (Buffer &b : g_buffers)
                if (b.dbp != ~0u && b.dbp != keep && // video memory wraps at 0x4000 blocks
                    (((b.dbp - from) & 0x3FFF) < blocks || ((from - b.dbp) & 0x3FFF) < kBufferBlocks))
                    b = Buffer{};
        }

        void blockDone()
        {
            const int bx = g_bx, by = g_by;
            Buffer &b = buffer(g_running);
            const int at = by * kBlocksX + bx;
            if (at == 0)
                b.sum = 0, b.tag = 0, b.seen.reset();
            if (b.seen.test(at)) // a block overwritten: not the picture any more
            {
                b.tag = 0, b.seen.reset();
                return;
            }
            b.seen.set(at);
            b.sum += blockHash(g_block, bx, by);
            if (!b.seen.all())
                return;
            std::lock_guard<std::mutex> lock(g_mu);
            for (int i = 1; i <= kKnown; ++i) // newest first
            {
                const Known &k = g_known[(g_next - i + kKnown) % kKnown];
                if (k.tag && k.hash == b.sum)
                {
                    b.tag = k.tag;
                    return;
                }
            }
        }

        // A transfer that ends here, finished or not: a block left half written makes its buffer's picture unknown.
        void endTransfer()
        {
            if (g_isBlock && g_got < g_want)
                for (Buffer &b : g_buffers)
                    if (b.dbp == g_running)
                        b = Buffer{};
            g_isBlock = false;
        }

        void startTransfer()
        {
            g_want = size_t(g_w) * g_h * 4; // only the size of a 32-bit transfer matters: other formats never count as a block
            g_got = 0;
            g_running = g_dbp;
            g_bx = int(g_dx) / kBlockW, g_by = int(g_dy) / kBlockW;
            g_isBlock = g_dpsm == 0 && g_dbw == kWidth / 64 && g_w == kBlockW && g_h == kBlockW && g_dx % kBlockW == 0 &&
                        g_dy % kBlockW == 0 && g_dx < kWidth && g_dy < kShownRows;
            if (g_isBlock) // a picture block into another buffer that overlaps a tagged one spoils that one
            {
                spoil(g_dbp, kBufferBlocks, g_dbp);
                for (Buffer &b : g_buffers)
                    if (b.dbp == g_dbp)
                        b.tag = 0; // being written: known again only when every block has arrived
            }
            else
            {
                // anything else: how far it can reach, taken generously (32 bits a pixel, rounded up to a page row)
                const uint32_t stride = (g_dbw ? g_dbw : 1) * 64, reach = (g_dx + g_w + 63) / 64 * 64;
                const uint32_t width = reach > stride ? reach : stride, rows = (g_dy + g_h + 127) / 128 * 128;
                spoil(g_dbp, width * rows / 64);
            }
        }

        void imageData(const uint8_t *p, size_t n)
        {
            if (!g_isBlock || g_got >= g_want)
                return;
            const size_t take = n < g_want - g_got ? n : g_want - g_got;
            std::memcpy(g_block + g_got, p, take);
            g_got += take;
            if (g_got == g_want)
                blockDone();
        }

        bool isVertex(uint32_t reg) { return reg == 0x4 || reg == 0x5 || reg == 0xC || reg == 0xD; }

        void addressData(uint32_t addr, uint64_t v)
        {
            if (isVertex(addr))
                clearAll();
            else if (addr == 0x50)
                g_dbp = uint32_t(v >> 32) & 0x3FFF, g_dbw = uint32_t(v >> 48) & 0x3F, g_dpsm = uint32_t(v >> 56) & 0x3F;
            else if (addr == 0x51)
                g_dx = uint32_t(v >> 32) & 0x7FF, g_dy = uint32_t(v >> 48) & 0x7FF;
            else if (addr == 0x52)
                g_w = uint32_t(v) & 0xFFF, g_h = uint32_t(v >> 32) & 0xFFF;
            else if (addr == 0x54) // transfer data by register, not followed here
            {
                clearAll();
            }
            else if (addr == 0x53)
            {
                endTransfer();
                if ((v & 3) == 0)
                    startTransfer();
                else if ((v & 3) == 2) // a copy inside video memory: no telling what it overwrote
                    clearAll();
            }
        }
    }

    void picture(uint64_t picture, const uint8_t *rgba, uint32_t width, uint32_t height)
    {
        if (!rgba || width != kWidth || height < kShownRows)
            return;
        const uint32_t top = (height - kShownRows) / 2; // the game shows the middle rows
        uint8_t block[kBlockBytes];
        uint64_t sum = 0;
        for (int by = 0; by < kBlocksY; ++by)
            for (int bx = 0; bx < kBlocksX; ++bx)
            {
                for (int y = 0; y < kBlockW; ++y)
                    std::memcpy(block + y * kBlockW * 4, rgba + (size_t(top + by * kBlockW + y) * width + bx * kBlockW) * 4, kBlockW * 4);
                for (size_t a = 3; a < kBlockBytes; a += 4)
                    block[a] = 0x80; // as the HLE writes it to guest memory
                sum += blockHash(block, bx, by);
            }
        std::lock_guard<std::mutex> lock(g_mu);
        g_known[g_next] = {sum, picture | kValid};
        g_next = (g_next + 1) % kKnown;
    }

    void packet(int path, const uint8_t *data, size_t bytes)
    {
        if (path < 1 || path > 3)
            return;
        std::lock_guard<std::mutex> lock(g_trackMu);
        Path &p = g_paths[path - 1];
        p.nloop = 0; // every call starts with a GIFtag, as the GS reads it (kzgs self-contained packets)
        size_t o = 0;
        while (o + 16 <= bytes)
        {
            if (!p.nloop)
            {
                uint64_t lo, hi;
                std::memcpy(&lo, data + o, 8);
                std::memcpy(&hi, data + o + 8, 8);
                o += 16;
                p.nloop = uint32_t(lo & 0x7FFF);
                p.flg = uint32_t(lo >> 58) & 3;
                p.nreg = uint32_t(lo >> 60) ? uint32_t(lo >> 60) : 16;
                p.regs = hi;
                p.reg = 0;
                if (p.nloop && p.flg < 2)
                    for (uint32_t i = 0; i < p.nreg; ++i)
                        if (isVertex(uint32_t(p.regs >> (4 * i)) & 15))
                            clearAll(); // this tag draws
                continue;
            }
            if (p.flg >= 2) // IMAGE
            {
                const size_t room = (bytes - o) / 16, take = p.nloop < room ? p.nloop : room;
                imageData(data + o, take * 16);
                o += take * 16;
                p.nloop -= uint32_t(take);
            }
            else if (p.flg == 0) // PACKED: a qword per register
            {
                if ((uint32_t(p.regs >> (4 * p.reg)) & 15) == 0xE) // A+D
                {
                    uint64_t lo, hi;
                    std::memcpy(&lo, data + o, 8);
                    std::memcpy(&hi, data + o + 8, 8);
                    addressData(uint32_t(hi & 0xFF), lo);
                }
                o += 16;
                if (++p.reg == p.nreg)
                    p.reg = 0, --p.nloop;
            }
            else // REGLIST: two registers per qword, the tag's data padded to a qword
            {
                for (int half = 0; half < 2 && p.nloop; ++half)
                    if (++p.reg == p.nreg)
                        p.reg = 0, --p.nloop;
                o += 16;
            }
        }
    }

    uint64_t bufferTag(uint32_t fbp)
    {
        std::lock_guard<std::mutex> lock(g_trackMu);
        for (const Buffer &b : g_buffers)
            if (b.dbp == fbp * 32u) // FBP counts 2048 words, DBP 64 words
                return b.tag;
        return 0;
    }
}
