// Periodic screenshots for unattended test runs.
#pragma once

#include <string>

namespace kessen2
{
    void configureScreenshots(const std::string &dir, double everySeconds);
    void screenshotTick();
    void screenshotBurstTrigger(); // test switch K1_SHOT_BURST: the picture box just changed; save the frames around it
}
