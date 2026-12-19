// Kessen I (stage B0): the few K2 features that player.cpp and sysinfo.cpp still call but K1 does not have. Each is
// inert; the K2 file behind them (AI battle HUD) is not part of the K1 build.
#include "ai_hud.h"

namespace kessen2
{
    void aiHudFrame() {}       // K2's battle HUD upscaler: not in K1
    void aiHudShutdown() {}
}
