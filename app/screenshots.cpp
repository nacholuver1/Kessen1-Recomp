// Periodic screenshots of the game window, for unattended test runs (--shots-dir, --shot-every).
// Kept apart from main.cpp so that raylib's names do not meet other headers.
#include "screenshots.h"

#include "raylib.h"
#include "rlgl.h"

#include <cstdio>
#include <cstdlib>
#include <deque>
#include <string>

namespace
{
    std::string g_dir;
    double g_everySeconds = 0.0;
    double g_nextShot = 0.0;
    int g_count = 0;

    // Test switch K1_SHOT_BURST=1: keep the last 30 presented frames (shrunk) and, when the picture box changes
    // (screenshotBurstTrigger), the 30 after it; write them as one contact sheet (6 x 10 cells of 256x144, row by row,
    // cell 30 = the first frame presented after the trigger call). Needs --shots-dir. Costs a read-back per frame.
    const bool g_burst = std::getenv("K1_SHOT_BURST") != nullptr;
    constexpr int kBefore = 30, kAfter = 30, kCellW = 256, kCellH = 144, kCols = 6;
    std::deque<Image> g_ring;
    int g_after = -1; // -1 = idle, else frames still to take
    int g_burstNo = 0;

    void writeBurst()
    {
        const int n = static_cast<int>(g_ring.size());
        const int rows = (n + kCols - 1) / kCols;
        Image sheet = GenImageColor(kCols * kCellW, rows * kCellH, BLACK);
        for (int i = 0; i < n; ++i)
            ImageDraw(&sheet, g_ring[i], {0, 0, (float)kCellW, (float)kCellH},
                      {(float)((i % kCols) * kCellW), (float)((i / kCols) * kCellH), (float)kCellW, (float)kCellH}, WHITE);
        char name[64];
        std::snprintf(name, sizeof(name), "/burst-%02d.png", g_burstNo++);
        ExportImage(sheet, (g_dir + name).c_str());
        UnloadImage(sheet);
    }
}

namespace kessen2
{
    void configureScreenshots(const std::string &dir, double everySeconds)
    {
        g_dir = dir;
        g_everySeconds = everySeconds;
    }

    // Called once per presented frame, between BeginDrawing and EndDrawing, after the game
    // picture has been drawn.
    void screenshotBurstTrigger()
    {
        if (g_burst && g_after < 0 && static_cast<int>(g_ring.size()) >= kBefore)
        {
            // keep exactly kBefore frames before the trigger
            while (static_cast<int>(g_ring.size()) > kBefore)
            {
                UnloadImage(g_ring.front());
                g_ring.pop_front();
            }
            g_after = kAfter;
        }
    }

    void screenshotTick()
    {
        if (g_burst && !g_dir.empty())
        {
            rlDrawRenderBatchActive();
            Image frame = LoadImageFromScreen();
            ImageResize(&frame, kCellW, kCellH);
            g_ring.push_back(frame);
            if (g_after < 0)
            {
                while (static_cast<int>(g_ring.size()) > kBefore + 8) // a few spare frames: the trigger can come mid-tick
                {
                    UnloadImage(g_ring.front());
                    g_ring.pop_front();
                }
            }
            else if (--g_after == 0)
            {
                writeBurst();
                for (Image &i : g_ring)
                    UnloadImage(i);
                g_ring.clear();
                g_after = -1;
            }
        }
        if (g_dir.empty() || g_everySeconds <= 0.0)
        {
            return;
        }
        const double now = GetTime();
        if (now < g_nextShot)
        {
            return;
        }
        g_nextShot = now + g_everySeconds;
        char name[64];
        std::snprintf(name, sizeof(name), "/shot-%04d-%06.1fs.png", g_count++, now);
        // raylib batches draw calls until EndDrawing; flush them so the picture just drawn is in the
        // framebuffer we read (without this every capture was black).
        rlDrawRenderBatchActive();
        Image image = LoadImageFromScreen();
        ExportImage(image, (g_dir + name).c_str());
        UnloadImage(image);
    }
}
