// One-click bug report: the newest logs and the settings file in one text file, user names masked.
#pragma once

#include <filesystem>
#include <string>

namespace kessen2
{
    // Writes logs\bug_reports\bug-report-<date>.txt (kessen1.log and .1-.3, then kessen1.ini). Returns the file, or an
    // empty path with `error` set. Disc paths and Windows user names in the text are masked (maskUserNames).
    std::filesystem::path makeBugReport(std::string &error);
}
