// Host test of app/k1_tripwire.cpp with a fake RAM (no game data).
#include "../app/k1_tripwire.h"

#include <cstdio>
#include <cstring>
#include <vector>

static int g_failed = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); ++g_failed; } } while (0)

static void entry(std::vector<uint8_t> &ram, uint32_t i, uint32_t compressed)
{
    const uint32_t e = k1trip::kModelTable + i * 12u;
    std::memcpy(&ram[e + 4], &compressed, 4);
    ram[e + 8] = compressed != 0;
}

int main()
{
    std::vector<uint8_t> ram(k1trip::kRamSize, 0);
    k1trip::Tripwire t;
    constexpr uint32_t A = 0x010E9580u, B = 0x01200000u;

    entry(ram, 7, 0x00300000u); // resident, never read: not watched
    CHECK(t.check(ram.data()).empty());
    CHECK(t.unwatchedModels() == 1 && t.watchedModels() == 0);
    entry(ram, 7, 0);

    CHECK(t.noteRead(ram.data(), A, 73).empty());
    std::memset(&ram[A], 0x5A, 73 * 2048);
    entry(ram, 52, A);
    CHECK(t.check(ram.data()).empty());
    CHECK(t.watchedModels() == 1 && t.watchedBytes() == 73 * 2048);
    CHECK(t.check(ram.data()).empty()); // untouched

    ram[A + 0x798F] = 0x04;
    std::vector<std::string> m = t.check(ram.data());
    CHECK(m.size() == 1 && m[0].find("010F0F0F-010F0F0F") != std::string::npos && m[0].find("1 bytes") != std::string::npos);
    CHECK(t.check(ram.data()).empty()); // reported once

    entry(ram, 52, 0); // freed, memory reused: silent
    CHECK(t.check(ram.data()).empty());
    ram[A] = 1;
    CHECK(t.check(ram.data()).empty() && t.watchedModels() == 0);

    CHECK(t.noteRead(ram.data(), A, 73).empty()); // reloaded: silent
    std::memset(&ram[A], 0x33, 73 * 2048);
    entry(ram, 52, A);
    CHECK(t.check(ram.data()).empty() && t.watchedModels() == 1);

    CHECK(t.noteRead(ram.data(), A + 2048, 1).size() == 1); // read over a live model
    std::memset(&ram[A + 2048], 0x44, 2048);
    ram[A + 9000] ^= 1; // damage outside the read, same frame: still caught
    CHECK(t.check(ram.data()).size() == 1 && t.watchedModels() == 1); // still watched, the read bytes taken
    CHECK(t.check(ram.data()).empty());
    ram[A + 5000] ^= 1;
    CHECK(t.check(ram.data()).size() == 1);
    entry(ram, 52, 0); // after a partial read, a reload at the same place is still sized
    CHECK(t.check(ram.data()).empty());
    entry(ram, 52, A);
    CHECK(t.check(ram.data()).empty() && t.watchedModels() == 1 && t.watchedBytes() == 2048);

    // Freed and read over before the next check: silent.
    entry(ram, 52, 0);
    CHECK(t.noteRead(ram.data(), A, 73).empty());
    CHECK(t.check(ram.data()).empty() && t.watchedModels() == 0);

    // Two models in one read: the first ends where the second starts.
    CHECK(t.noteRead(ram.data(), B, 8).empty());
    entry(ram, 100, B);
    entry(ram, 101, B + 0x1000);
    CHECK(t.check(ram.data()).empty());
    CHECK(t.watchedBytes() == 8 * 2048);
    ram[B + 0x1000] = 9;
    m = t.check(ram.data());
    CHECK(m.size() == 1 && m[0].find("model 101") != std::string::npos);

    // A neighbour that shows up a frame later is cut off the first one's copy.
    entry(ram, 100, 0);
    entry(ram, 101, 0);
    CHECK(t.check(ram.data()).empty());
    entry(ram, 100, B);
    CHECK(t.check(ram.data()).empty());
    entry(ram, 101, B + 0x1000);
    CHECK(t.noteRead(ram.data(), B + 0x1000, 1).empty()); // neighbour not yet watched: no trip on the first one
    CHECK(t.check(ram.data()).empty());
    CHECK(t.noteRead(ram.data(), B + 0x1000, 1).size() == 1); // only the neighbour is read over
    CHECK(t.check(ram.data()).empty());
    ram[B + 0x1001] = 7;
    m = t.check(ram.data());
    CHECK(m.size() == 1 && m[0].find("model 101") != std::string::npos);

    std::printf(g_failed ? "%d FAILED\n" : "all tripwire tests passed\n", g_failed);
    return g_failed != 0;
}
