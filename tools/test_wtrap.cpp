// Host test of app/k1_wtrap.cpp on a fake guest RAM (no game data).
#include "../app/k1_wtrap.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstdio>

static int g_failed = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); ++g_failed; } } while (0)

static void capture(k1trap::Record &r) { r.pc = 0x1234; }

int main()
{
    constexpr size_t kSize = 0x02000000u;
    uint8_t *ram = new uint8_t[kSize]();
    volatile uint8_t *v = ram;
    CHECK(k1trap::install(ram, kSize, capture));
    CHECK(!k1trap::install(ram, kSize, capture));

    k1trap::arm({{0x010E9580u, 0x010E9580u + 73 * 2048}});
    CHECK(k1trap::armedPages() > 30);
    v[0x010F0F0Fu] = 7;
    CHECK(ram[0x010F0F0Fu] == 7); // the write went through
    std::vector<k1trap::Record> r = k1trap::drain();
    CHECK(r.size() == 1 && r[0].address == 0x010F0F0Fu && r[0].pc == 0x1234 && r[0].frames > 1);
    v[0x010F0F10u] = 8; // same page, already open
    v[0x00181818u] = 9; // never protected
    CHECK(k1trap::drain().empty());
    k1trap::arm({{0x010E9580u, 0x010E9580u + 73 * 2048}});
    v[0x010F0F10u] = 1;
    CHECK(k1trap::drain().size() == 1);

    // A file read into a protected page fails in the kernel; after release() it works.
    wchar_t dir[MAX_PATH], path[MAX_PATH];
    GetTempPathW(MAX_PATH, dir);
    GetTempFileNameW(dir, L"k1w", 0, path);
    HANDLE f = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    CHECK(f != INVALID_HANDLE_VALUE);
    DWORD n = 0;
    CHECK(WriteFile(f, ram + 0x00200000u, 16384, &n, nullptr) && n == 16384);
    k1trap::arm({{0x010E9580u, 0x010E9580u + 73 * 2048}});
    SetFilePointer(f, 0, nullptr, FILE_BEGIN);
    CHECK(!ReadFile(f, ram + 0x010F0000u, 16384, &n, nullptr));
    k1trap::release(0x010F0000u, 16384);
    SetFilePointer(f, 0, nullptr, FILE_BEGIN);
    CHECK(ReadFile(f, ram + 0x010F0000u, 16384, &n, nullptr) && n == 16384);
    CloseHandle(f);

    // An open buffer keeps its pages writable while the rest is protected.
    k1trap::arm({{0x010E9580u, 0x010E9580u + 73 * 2048}}, {{0x010F0000u, 4096u}});
    v[0x010F0004u] = 3;
    CHECK(k1trap::drain().empty());
    k1trap::arm({});
    CHECK(k1trap::armedPages() == 0);
    v[0x010F0F0Fu] = 2;
    CHECK(k1trap::drain().empty());
    delete[] ram;

    std::printf(g_failed ? "%d FAILED\n" : "all write-trap tests passed\n", g_failed);
    return g_failed != 0;
}
