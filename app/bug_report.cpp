#include "bug_report.h"

#include "settings.h"
#include "sysinfo.h"
#include "updater.h"

#include <cstdio>
#include <ctime>
#include <fstream>
#include <iterator>
#include <sstream>

namespace kessen2
{
    namespace
    {
        // The file's text, or "(missing)". Capped at the last 2 MB so a huge log still makes a postable file.
        std::string readCapped(const std::filesystem::path &p)
        {
            std::ifstream in(p, std::ios::binary);
            if (!in)
                return "(missing)\n";
            in.seekg(0, std::ios::end);
            const std::streamoff size = in.tellg();
            const std::streamoff cap = 2 * 1024 * 1024;
            in.seekg(size > cap ? size - cap : 0, std::ios::beg);
            std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            if (size > cap)
                text = "(cut: only the last 2 MB)\n" + text;
            return text;
        }
    }

    std::filesystem::path makeBugReport(std::string &error)
    {
        std::error_code ec;
        const std::filesystem::path dir = exeDir() / "logs" / "bug_reports";
        std::filesystem::create_directories(dir, ec);
        char stamp[32];
        const std::time_t now = std::time(nullptr);
        std::tm tmv{};
        localtime_s(&tmv, &now);
        std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", &tmv);
        const std::filesystem::path out = dir / (std::string("bug-report-") + stamp + ".txt");

        std::ostringstream text;
        text << "Kessen PC bug report, version " << versionString() << ", " << stamp << "\n"
             << "No game data is in this file. Windows user names are masked.\n\n";
        const char *names[] = {"kessen1.log", "kessen1.log.1", "kessen1.log.2", "kessen1.log.3"};
        for (const char *n : names)
        {
            const std::filesystem::path p = exeDir() / "logs" / n;
            if (!std::filesystem::exists(p, ec))
                continue;
            text << "===== logs\\" << n << " =====\n" << readCapped(p) << "\n";
        }
        text << "===== kessen1.ini =====\n" << readCapped(settingsPath()) << "\n";

        std::ofstream o(out, std::ios::binary);
        if (!o)
        {
            error = "Could not write " + out.string();
            return {};
        }
        o << maskUserNames(text.str());
        if (!o.good())
        {
            error = "Writing the report failed";
            return {};
        }
        return out;
    }
}
