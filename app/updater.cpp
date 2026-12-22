// Status 2026-12-21: file swap and cleanup hardened (nine further Codex rounds ended with accepted edge cases only, see
// docs/first-start-build-k1.md), local round trip and real HTTPS download + SHA-256 pin tested. Not yet run against a
// published release of this project: check_updates stays off by default until then.
#include "updater.h"
#include "portable_fetch.h"

#include "settings.h"

#include <windows.h>
#include <bcrypt.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

#ifndef K2_VERSION
#define K2_VERSION "0.0.0"
#endif

namespace fs = std::filesystem;

namespace kessen2
{
    const char *versionString() { return K2_VERSION; }

    namespace
    {
        const char *kDefaultApi = "https://api.github.com/repos/nacholuver1/Kessen1-Recomp/releases/latest";
        const char *kAssetSuffix = "-Windows-x64.zip";

        // The value of the first  "key":"..."  at or after `from` (no escapes needed for what we read).
        std::string jsonString(const std::string &t, const std::string &key, size_t from, size_t *at = nullptr)
        {
            const std::string pat = "\"" + key + "\"";
            size_t p = t.find(pat, from);
            if (p == std::string::npos)
                return {};
            p = t.find('"', t.find(':', p + pat.size()) + 1);
            if (p == std::string::npos)
                return {};
            const size_t e = t.find('"', p + 1);
            if (e == std::string::npos)
                return {};
            if (at)
                *at = p;
            return t.substr(p + 1, e - p - 1);
        }

        // Stable releases only: "v1.2.3" or "1.2.3"; "1.0.1-rc.1" and anything else is ignored.
        bool stableTag(const std::string &t)
        {
            size_t i = (!t.empty() && (t[0] == 'v' || t[0] == 'V')) ? 1 : 0;
            const size_t i0 = i;
            int dots = 0;
            if (i >= t.size())
                return false;
            for (; i < t.size(); ++i)
            {
                if (t[i] == '.')
                    ++dots;
                else if (t[i] < '0' || t[i] > '9')
                    return false;
            }
            size_t run = 0; // each number at most 9 digits: atoi never overflows
            for (size_t k = i0; k < t.size(); ++k)
            {
                run = (t[k] == '.') ? 0 : run + 1;
                if (run > 9)
                    return false;
            }
            return dots == 2 && t.back() != '.' && t.find("..") == std::string::npos && t[i0] != '.';
        }

        std::vector<int> parseVersion(std::string v)
        {
            if (!v.empty() && (v[0] == 'v' || v[0] == 'V'))
                v.erase(0, 1);
            std::vector<int> out;
            std::stringstream ss(v);
            std::string part;
            while (std::getline(ss, part, '.'))
                out.push_back(std::atoi(part.c_str()));
            return out;
        }

        bool newer(const std::string &remote, const std::string &local)
        {
            return parseVersion(remote) > parseVersion(local); // lexicographic on ints; shorter prefix is older
        }

        struct Release
        {
            std::string tag, url, sha256;
        };

        bool fetchLatest(Release &r)
        {
            const char *override_ = std::getenv("K1_UPDATE_URL");
            const std::string api = override_ && *override_ ? override_ : kDefaultApi;
            // Our own WinHTTP client (portable_fetch): Wine and Proton ship no curl.exe. https only (also after redirects),
            // the certificate check on; the K1_UPDATE_URL test override may use http:// and file://.
            FetchOptions fo;
            fo.accept = "application/vnd.github+json";
            fo.totalTimeoutMs = 10000; // curl had 6 s overall; slow handheld Wi-Fi needs more
            fo.allowTestUrls = override_ && *override_;
            std::string t, err;
            if (!httpGet(api, t, err, fo))
            {
                std::cout << "[kessen1] update: check failed: " << err << std::endl;
                return false;
            }
            r.tag = jsonString(t, "tag_name", 0);
            if (r.tag.empty() || !stableTag(r.tag))
                return false;
            // Each asset lists "digest" before "browser_download_url": look back from the URL, within its own asset.
            size_t pos = 0, prev = 0;
            while (true)
            {
                size_t at = 0;
                const std::string u = jsonString(t, "browser_download_url", pos, &at);
                if (u.empty())
                    break;
                pos = at + u.size();
                if (u.size() > std::strlen(kAssetSuffix) &&
                    u.compare(u.size() - std::strlen(kAssetSuffix), std::string::npos, kAssetSuffix) == 0)
                {
                    size_t d = t.rfind("\"digest\"", at);
                    if (d == std::string::npos || d < prev)
                    {
                        const size_t next = t.find("\"browser_download_url\"", at + 1);
                        const size_t f = t.find("\"digest\"", at);
                        d = (f != std::string::npos && (next == std::string::npos || f < next)) ? f : std::string::npos;
                    }
                    if (d != std::string::npos)
                    {
                        std::string dg = jsonString(t, "digest", d);
                        if (dg.rfind("sha256:", 0) == 0 && dg.size() == 7 + 64)
                        {
                            r.url = u;
                            r.sha256 = dg.substr(7);
                            return true;
                        }
                    }
                    return false; // no digest: refuse
                }
                prev = at;
            }
            return false;
        }

        // UTF-8 bytes of a path with ASCII letters lower-cased. Never .string(): that is the ANSI code page, which
        // throws (or loses characters) for file names outside it.
        std::string lowerU8(const fs::path &p)
        {
            const std::u8string u = p.u8string();
            std::string t(u.begin(), u.end());
            for (char &c : t)
                if (c >= 'A' && c <= 'Z')
                    c = char(c - 'A' + 'a');
            return t;
        }

        bool skipped(const fs::path &rel)
        {
            const std::string first = lowerU8(*rel.begin());
            const std::string name = lowerU8(rel.filename());
            // The game code (game/code) is built on the player's PC from their disc (app/first_start_build.cpp), and the
            // rest of game/ (the boot ELF extracted from the disc, the memory cards) is theirs too: game/ is never updated.
            const bool gameData = first == "game";
            return name == "kessen1.ini" || first == "logs" || first == "mc0" || first == "mc1" || first == "backups" ||
                   gameData || first == "update" || first == "movies" || first == "textures" || first == "maps";
        }

        // Paths updaterCleanup() never deletes (the player's cards, logs, settings...). `rel` is relative to the install.
        bool cleanupProtected(const fs::path &rel)
        {
            const std::string a = lowerU8(*rel.begin()); // Windows paths are case-insensitive; UTF-8, not the ANSI page
            const std::string fn = lowerU8(rel.filename());
            // A '~' in any part could be an 8.3 alias ("SCREEN~1") that dodges the name checks: never acted on.
            for (const auto &part : rel)
                if (part.native().find(L'~') != std::wstring::npos)
                    return true;
            return a == "backups" || a == "logs" || a == "screenshots" || a == "game" || a == "mc0" || a == "mc1" ||
                   fn.find(".ini") != std::string::npos;
        }

        void say(const char *m) { std::cout << "[kessen1] update: " << m << std::endl; }

        // 0: nothing there, 1: a plain file or folder, 2: a link / junction / other reparse point, 3: unreadable.
        // Callers treat >= 2 as "do not touch". GetFileAttributesW looks at the entry itself and does not follow links.
        int linkState(const fs::path &p)
        {
            const DWORD a = GetFileAttributesW(p.c_str());
            if (a == INVALID_FILE_ATTRIBUTES)
            {
                const DWORD e = GetLastError();
                return (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND) ? 0 : 3;
            }
            return (a & FILE_ATTRIBUTE_REPARSE_POINT) ? 2 : 1;
        }

        // One entry per file being replaced, pushed BEFORE anything is done to the file, so the rollback list and the
        // old-file list can never get out of step.
        struct Replaced
        {
            fs::path dst, old;
            bool renamed = false;   // dst was moved to old
            bool copyTried = false; // a copy to dst was started (it may be partial)
        };

        struct Txn
        {
            std::vector<Replaced> done;
            std::vector<fs::path> madeDirs; // folders this update created, in creation order
        };

        // Undo, newest first. False when a file could not be put back. Never throws, and is called once per update.
        bool rollBack(Txn &t) noexcept
        {
            bool all = true;
            for (size_t i = t.done.size(); i-- > 0;)
            {
                try
                {
                    Replaced &d = t.done[i];
                    std::error_code e1, e2;
                    if (d.copyTried)
                    {
                        fs::remove(d.dst, e1); // false without an error when it is already gone
                        if (e1)
                            all = false;
                    }
                    if (d.renamed)
                    {
                        fs::rename(d.old, d.dst, e2);
                        if (e2)
                            all = false;
                    }
                }
                catch (...)
                {
                    all = false;
                }
            }
            for (size_t i = t.madeDirs.size(); i-- > 0;)
            {
                try
                {
                    std::error_code e;
                    fs::remove(t.madeDirs[i], e); // only removes an empty folder; a leftover empty folder is harmless
                }
                catch (...)
                {
                }
            }
            return all;
        }

        // The swap itself. Returns nullptr on success, else a short reason (a literal; nothing here allocates it).
        const char *doInstall(const fs::path &src, const fs::path &root, Txn &t)
        {
            std::error_code ec;
            const fs::path updateDir = root / "update";
            if (linkState(updateDir) != 1 || !fs::is_directory(updateDir, ec))
                return "the update folder is missing or is a link";
            if (linkState(src) != 1) // the unpacked release folder itself (a top folder could be a junction)
                return "the download folder is a link";
            std::vector<fs::path> files;
            {
                fs::recursive_directory_iterator it(src, ec), end;
                if (ec)
                    return "could not list the downloaded files";
                while (it != end)
                {
                    const fs::path &ep = it->path();
                    if (linkState(ep) >= 2) // a link or junction in the download is never followed
                        return "the download holds a link";
                    std::error_code ec2;
                    const bool reg = it->is_regular_file(ec2);
                    if (ec2)
                        return "could not list the downloaded files"; // a status error must not drop a file silently
                    if (reg)
                        files.push_back(ep);
                    it.increment(ec);
                    if (ec)
                        return "could not list the downloaded files"; // the list would be incomplete
                }
            }
            t.done.reserve(files.size());
            for (const fs::path &from : files)
            {
                const fs::path rel = from.lexically_relative(src);
                bool bad = rel.empty() || rel.is_absolute() || rel.has_root_name();
                for (const auto &part : rel)
                    if (part == ".." || part == ".")
                        bad = true;
                if (bad)
                    return "the download holds an unsafe path";
                if (skipped(rel))
                    continue;
                if (cleanupProtected(rel)) // updaterCleanup() would never delete its backup: do not create one
                    continue;
                // ".old" is ours: a release file with that ending could overwrite a recovery copy.
                const std::string lname = lowerU8(rel.filename());
                if (lname.size() >= 4 && lname.compare(lname.size() - 4, 4, ".old") == 0)
                    return "the download holds a .old file";
                // Every folder from the install root down must be a real folder (or made now), and so must the
                // target: a link anywhere on the way could send the file outside the install.
                fs::path cur = root;
                for (const auto &part : rel.parent_path())
                {
                    cur /= part;
                    const int s = linkState(cur);
                    if (s == 0)
                    {
                        t.madeDirs.push_back(cur); // recorded first: a failed create is harmless to undo
                        fs::create_directory(cur, ec);
                        if (ec || linkState(cur) != 1)
                            return "could not make a folder, or it is a link";
                    }
                    else if (s >= 2 || !fs::is_directory(cur, ec))
                        return "a folder in the install is a link or not a folder";
                }
                const fs::path dst = root / rel;
                const int ds = linkState(dst);
                if (ds >= 2 || (ds == 1 && !fs::is_regular_file(dst, ec)))
                    return "a file in the install is a link or not a file";
                t.done.emplace_back();
                Replaced &d = t.done.back();
                d.dst = dst;
                d.old = fs::path(dst.native() + L".old");
                if (ds == 1)
                {
                    // A .old left by an earlier update (or a failed rollback) is the recovery copy: never touch it.
                    // MoveFileExW without a replace flag also fails if one appears in between.
                    if (linkState(d.old) != 0)
                        return "an older .old backup is still in the way; remove or rename it first";
                    if (!MoveFileExW(dst.c_str(), d.old.c_str(), 0))
                        return "could not move an existing file aside";
                    d.renamed = true;
                }
                d.copyTried = true;
                fs::copy_file(from, dst, fs::copy_options::none, ec);
                if (ec)
                {
                    if (ec == std::errc::file_exists)
                        d.copyTried = false; // somebody else's file appeared there: not ours to delete
                    return "could not copy a new file in";
                }
            }
            // The list the next start uses to delete the .old files: existing lines (a cleanup that could not finish)
            // plus ours, written whole to a temporary file and moved into place, so it is complete or unchanged.
            std::string content;
            const fs::path listPath = updateDir / "old-files.txt", tmpPath = updateDir / "old-files.txt.new";
            bool any = false;
            for (const auto &d : t.done)
                any = any || d.renamed;
            if (!any)
                return nullptr;
            const int ls = linkState(listPath);
            if (ls >= 2)
                return "the old-files list is a link";
            if (ls == 1)
            {
                std::ifstream in(listPath, std::ios::binary);
                if (!in)
                    return "could not read the old-files list";
                char buf[4096];
                while (in.read(buf, sizeof buf), in.gcount() > 0)
                    content.append(buf, size_t(in.gcount()));
                if (in.bad() || !in.eof())
                    return "could not read the old-files list";
                if (!content.empty() && content.back() != '\n')
                    content += '\n';
            }
            // A leftover temporary file is removed by name (a hard link to another file is only unlinked, never truncated).
            fs::remove(tmpPath, ec);
            if (linkState(tmpPath) != 0)
                return "could not clear the temporary old-files list";
            for (const auto &d : t.done)
                if (d.renamed)
                {
                    const std::u8string u = d.old.u8string(); // not string(): the ANSI code page throws on some names
                    content.append(reinterpret_cast<const char *>(u.data()), u.size());
                    content += '\n';
                }
            bool wrote = false;
            {
                std::ofstream out(tmpPath, std::ios::trunc | std::ios::binary);
                if (out)
                {
                    out.write(content.data(), std::streamsize(content.size()));
                    out.flush();
                    out.close();
                    wrote = !out.fail();
                }
            }
            if (!wrote || !MoveFileExW(tmpPath.c_str(), listPath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            {
                fs::remove(tmpPath, ec);
                return "could not write the list of old files";
            }
            return nullptr;
        }

        // Lists the regular files under src, then swaps them into root: each existing file is kept as "<name>.old", the
        // new one is copied in, any failure rolls everything back (once). On success the .old paths are in
        // update\old-files.txt for updaterCleanup(). `partial`: a failure that could not be fully rolled back.
        bool installTree(const fs::path &src, const fs::path &root, std::string &why, bool &partial)
        {
            partial = false;
            Txn t;
            const char *reason = nullptr;
            try
            {
                reason = doInstall(src, root, t);
            }
            catch (...)
            {
                reason = "unexpected error while replacing files";
            }
            if (!reason)
                return true;
            const bool restored = rollBack(t);
            partial = !restored;
            try
            {
                why = reason;
                if (!restored)
                    why += "; could not fully roll back: the previous files are kept as .old next to them";
                else if (!t.done.empty())
                    why += "; rolled back";
            }
            catch (...)
            {
            }
            return false;
        }

        bool applyImpl(const Release &r)
        {
            const fs::path root = exeDir(), work = root / "update";
            const std::string tag = std::to_string(GetTickCount64());
            const fs::path zip = work / ("release-" + tag + ".zip"), stage = work / ("stage-" + tag);
            std::error_code ec;
            if (linkState(work) != 1) // nothing is staged, downloaded or unpacked through a link (or a missing folder)
            {
                fs::create_directories(work, ec);
                if (linkState(work) != 1)
                {
                    say("the update folder is a link or cannot be made");
                    MessageBoxW(nullptr, L"The update could not be installed. The game was not changed.", L"Kessen I PC",
                                MB_OK | MB_ICONWARNING);
                    return false;
                }
            }
            fs::remove_all(stage, ec);
            const bool stageClear = linkState(stage) == 0; // a stale or linked folder here must not be unpacked into
            if (stageClear)
                fs::create_directories(stage, ec);
            const auto bail = [&](const char *why, bool incompleteRollback = false) {
                fs::remove(zip, ec);
                fs::remove_all(stage, ec);
                say(why);
                MessageBoxW(nullptr,
                            incompleteRollback
                                ? L"The update could not be installed, and the previous files could not all be put back. "
                                  L"Some of them are kept next to the new ones with the extra ending .old. "
                                  L"Please reinstall the game from the download page (your settings, saves and game files are kept)."
                                : L"The update could not be installed. The game was not changed.",
                            L"Kessen I PC", MB_OK | MB_ICONWARNING);
                return false;
            };
            if (!stageClear || linkState(stage) != 1 || !fs::is_directory(stage, ec) || !fs::is_empty(stage, ec))
                return bail("cannot make a fresh folder for the update");
            FetchOptions fo;
            fo.totalTimeoutMs = 20 * 60 * 1000;
            const char *testUrl = std::getenv("K1_UPDATE_URL");
            fo.allowTestUrls = testUrl && *testUrl; // the same rule as the metadata request
            fo.maxBytes = 1ull << 30;
            if (r.sha256.size() != 64) // fetchLatest only sets 64-character digests; refuse anything else outright
                return bail("the release has no usable SHA-256: not installed");
            std::string err;
            if (!httpDownload(r.url, zip, r.sha256, err, fo)) // the pin is GitHub's SHA-256 of the asset
            {
                std::cout << "[kessen1] update: " << err << std::endl;
                return bail(err.find("checksum") != std::string::npos ? "the download did not match GitHub's SHA-256: not installed"
                                                                      : "download failed");
            }
            if (!unzipTo(zip, stage, err, 2ull << 30, nullptr, 5 * 60 * 1000))
            {
                std::cout << "[kessen1] update: " << err << std::endl;
                return bail("could not unpack the download");
            }
            // A release may keep the files in one top folder.
            fs::path src = stage;
            if (!fs::exists(stage / "kessen1.exe"))
                for (const auto &e : fs::directory_iterator(stage, ec))
                    if (e.is_directory() && fs::exists(e.path() / "kessen1.exe"))
                        src = e.path();
            if (!fs::is_regular_file(src / "kessen1.exe", ec) || !fs::is_regular_file(src / "compiler" / "manifest.txt", ec))
                return bail("the download is incomplete (needs kessen1.exe and compiler/manifest.txt)");

            std::string why;
            bool partial = false;
            if (!installTree(src, root, why, partial))
                return bail(why.c_str(), partial);
            fs::remove(zip, ec);
            fs::remove_all(stage, ec);
            return true;
        }

        // Any filesystem exception ends the update with a message, never the player's start.
        bool apply(const Release &r)
        {
            try
            {
                return applyImpl(r);
            }
            catch (...)
            {
                say("unexpected error while installing");
                MessageBoxW(nullptr, L"The update could not be installed. Some files may be left next to the originals with the extra ending .old; "
                                     L"if the game does not start, reinstall it from the download page (your settings, saves and game files are kept).",
                            L"Kessen I PC", MB_OK | MB_ICONWARNING);
                return false;
            }
        }
    }

    bool updaterInstallTree(const fs::path &src, const fs::path &root, std::string &why, bool &partial)
    {
        return installTree(src, root, why, partial);
    }

    namespace
    {
        void cleanupOldFiles();
    }

    void updaterCleanup()
    {
        try
        {
            cleanupOldFiles();
        }
        catch (...)
        {
            // A name or path the filesystem layer rejects must never stop the game from starting.
        }
    }

    namespace
    {
    void cleanupOldFiles()
    {
        std::error_code ec;
        const fs::path root = fs::path(exeDir()).lexically_normal();
        const fs::path list = root / "update" / "old-files.txt";
        if (linkState(root / "update") != 1 || linkState(list) != 1) // no list, or a link: nothing to do
            return;
        std::ifstream f(list, std::ios::binary);
        if (!f)
            return;
        std::string line;
        // Lines whose file could not be deleted yet. Only these stay in the list: a line that was done must not stay,
        // or a later update that recreates the same .old (a recovery copy) would be deleted by the stale entry.
        std::vector<std::string> kept;
        bool keepAll = false, warned = false;
        while (std::getline(f, line))
        {
            try
            {
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            if (line.empty() || line.find('\0') != std::string::npos) // a NUL would cut the name short in the Win32 calls
                continue;
            // Only "<program folder>\...\*.old" files are ours to delete; any other line is ignored. The path is judged
            // as written (lexically), never resolved first: a link on the way must not widen what it can reach.
            const fs::path p = fs::path(std::u8string(line.begin(), line.end())).lexically_normal();
            const fs::path rel = p.lexically_relative(root);
            const bool inside = !rel.empty() && rel.is_relative() && !rel.has_root_name() && *rel.begin() != ".." &&
                                *rel.begin() != "." && lowerU8(p.extension()) == ".old";
            if (!inside)
                continue;
            // Never touch cards, discs, backups, logs or settings, even if the list names them.
            if (cleanupProtected(rel))
            {
                if (!warned)
                    std::cout << "[kessen1] update cleanup: skipped a protected path in old-files.txt" << std::endl;
                warned = true;
                continue;
            }
            int worst = 1;
            fs::path cur = root;
            for (const auto &part : rel)
            {
                cur /= part;
                worst = (std::max)(worst, linkState(cur)); // 0 (gone) counts as plain: nothing to delete
            }
            if (worst == 3)
            {
                kept.push_back(line); // could not even read an entry: try again next start
                continue;
            }
            if (worst == 2)
            {
                std::cout << "[kessen1] update cleanup: skipped a path through a link in old-files.txt" << std::endl;
                continue;
            }
            if (linkState(p) == 0)
                continue; // already gone (an earlier, partly finished cleanup)
            ec.clear();
            if (!fs::is_regular_file(p, ec)) // files only (fs::remove would also delete an empty folder)
            {
                if (ec)
                    kept.push_back(line);
                continue;
            }
            fs::remove(p, ec);
            if (ec)
                kept.push_back(line); // could not delete (in use, no rights): keep this line for the next start
            }
            catch (...)
            {
                // A line the filesystem layer rejects (invalid UTF-8...) is ignored; the rest are still processed.
            }
        }
        if (f.bad())
            keepAll = true; // a read error is not the end of the list: leave it exactly as it is
        f.close();
        if (keepAll)
            return;
        if (kept.empty())
        {
            fs::remove(list, ec);
            return;
        }
        // Rewrite the list with the unfinished lines only (temporary file, then moved into place).
        std::string content;
        for (const std::string &k : kept)
            content += k + "\n";
        const fs::path tmp = root / "update" / "old-files.cleanup.new"; // not the installer's temporary name
        fs::remove(tmp, ec);
        if (linkState(tmp) != 0)
            return;
        bool wrote = false;
        {
            std::ofstream out(tmp, std::ios::trunc | std::ios::binary);
            if (out)
            {
                out.write(content.data(), std::streamsize(content.size()));
                out.flush();
                out.close();
                wrote = !out.fail();
            }
        }
        if (!wrote || !MoveFileExW(tmp.c_str(), list.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            fs::remove(tmp, ec);
    }
    }


    bool updaterCheckAndApply(bool enabled)
    {
        const char *managed = std::getenv("RECOMPLAUNCHER");
        if (!enabled || (managed && *managed && std::string(managed) != "0"))
            return false;
        const HANDLE once = CreateMutexW(nullptr, TRUE, L"Local\\KessenIUpdater");
        if (!once)
            return false;
        if (GetLastError() == ERROR_ALREADY_EXISTS)
        {
            CloseHandle(once); // the other copy's mutex must not outlive it through our handle
            return false;
        }
        struct Guard // released on every way out except a successful update (the caller exits at once then)
        {
            HANDLE h;
            bool keep = false;
            ~Guard() { if (!keep) CloseHandle(h); }
        } guard{once}; // another copy is already checking or installing (or no way to tell): do not update
        Release r;
        if (!fetchLatest(r))
        {
            say("no release information (offline, or the newest release has no checked download)");
            return false;
        }
        if (!newer(r.tag, K2_VERSION))
        {
            say("up to date");
            return false;
        }
        const std::wstring msg = L"Kessen I PC " + std::wstring(r.tag.begin(), r.tag.end()) +
                                 L" is available (you have " + std::wstring(K2_VERSION, K2_VERSION + std::strlen(K2_VERSION)) +
                                 L").\n\nUpdate now? Your settings, saves and game files are not changed.";
        if (MessageBoxW(nullptr, msg.c_str(), L"Kessen I PC update", MB_YESNO | MB_DEFBUTTON2 | MB_ICONINFORMATION) != IDYES)
            return false;
        if (!apply(r))
            return false;
        guard.keep = true; // installed: the caller exits now, the mutex goes with the process
        STARTUPINFOW si{};
        si.cb = sizeof si;
        PROCESS_INFORMATION pi{};
        std::wstring cmd = GetCommandLineW();
        if (!CreateProcessW((exeDir() / "kessen1.exe").c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr,
                            nullptr, &si, &pi)) // nullptr: the new process inherits the current folder, so relative arguments keep their meaning
        {
            MessageBoxW(nullptr, L"Updated. Please start the game again.", L"Kessen I PC", MB_OK);
            return true;
        }
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        return true;
    }
}
