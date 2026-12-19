// See hd_movies.h. Windows only: it reads the disc image, runs FFmpeg as a process and writes MP4 files.
// The recipe and the pack layout follow Kessen II's app/ai_movies.cpp (our own code, same author team): K2's filter chain, h264_mf, the
// movie named by its first disc sector. Fresh Kessen I code for the rest: the pinned FFmpeg download, the exact ISO9660 file list
// (K2 scanned for stream starts), the idet check, the done mark, the lock and the launcher job follow app/hd_pictures.cpp.
#include "hd_movies.h"
#include "portable_fetch.h"
#include "settings.h"
#include "win_proc.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <set>
#include <sstream>
#include <thread>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using kessen2::winproc::Handle;
using kessen2::winproc::Run;

namespace kessen2
{
    namespace
    {
        // Change with anything that changes the movies: they are then all made again.
        constexpr const char *kRecipe = "1: deblock weak 8, lanczos x2, cas 0.6, h264_mf quality 80 8M, nv12, every frame kept (passthrough), no audio; yadif only when idet flags >= 90% of the classified frames as interlaced; named by first disc sector";
        constexpr const wchar_t *kFilter = L"deblock=filter=weak:block=8,scale=iw*2:ih*2:flags=lanczos,cas=0.6";
        constexpr const wchar_t *kFilterDeint = L"yadif=mode=send_frame:parity=auto:deint=all,deblock=filter=weak:block=8,scale=iw*2:ih*2:flags=lanczos,cas=0.6";
        // FFmpeg n7.1-241205, LGPL shared build (the pin of Kessen II). GitHub publishes no asset digest: this hash is OUR recorded pin.
        constexpr const char *kFfmpegUrl =
            "https://github.com/System233/ffmpeg-msvc-prebuilt/releases/download/n7.1-241205/ffmpeg-n7.1-241205-lgpl-amd64-shared.zip";
        constexpr const char *kFfmpegSha256 = "b985887dbca8c0a9a4c47f9d2bac7ec3ab994335b1b7fe7000bdb1dcd772ac68";
        constexpr size_t kMovieCount = 124;     // the US disc's MOVIE\*.PSS
        constexpr uint32_t kSector = 2048;
        constexpr double kInterlacedShare = 0.90; // of the classified (not "undetermined") frames
        constexpr uint64_t kNeedFreeBytes = uint64_t(13) << 30; // the pack is about 6 to 11 GB (measured sizes are in the result notes)

        constexpr unsigned kIdetTimeoutMs = 5 * 60 * 1000;
        constexpr unsigned kMovieTimeoutMs = 20 * 60 * 1000;       // one movie (the longest, STAFF, is 3 minutes of video)
        constexpr unsigned kDownloadTimeoutMs = 15 * 60 * 1000;    // the 35 MB download as a whole
        constexpr unsigned kUnzipTimeoutMs = 5 * 60 * 1000;
        constexpr unsigned kJobTimeoutMs = 4 * 60 * 60 * 1000;     // the launcher's whole step
        std::atomic<bool> g_stop{false};
        std::mutex g_mutex; // g_message, g_childJob
        std::atomic<bool> g_active{false};

        fs::path moviesRoot() { return exeDir() / "movies"; }
        fs::path markerFile() { return hdMoviesDir() / "done.txt"; }
        fs::path recipeFile() { return hdMoviesDir() / "recipe.txt"; }
        fs::path packLockFile() { return moviesRoot() / ".hd_movies.lock"; }
        fs::path workDir() { return moviesRoot() / "hd_work"; }
        bool usingEnvTool() { const wchar_t *v = _wgetenv(L"K1_FFMPEG_DIR"); return v && *v; }
        fs::path ffmpegRoot()
        {
            if (const wchar_t *v = _wgetenv(L"K1_FFMPEG_DIR"); v && *v) // tests: an existing unpacked copy, no download
                return fs::path(std::wstring(v));
            return exeDir() / "tools" / "ffmpeg";
        }
        // The folder that holds ffmpeg.exe: <root>\bin (the zip's layout) or the root itself.
        fs::path ffmpegBin(const fs::path &root)
        {
            std::error_code ec;
            return fs::is_regular_file(root / "bin" / "ffmpeg.exe", ec) ? root / "bin" : root;
        }
        std::wstring own() { return L"." + std::to_wstring(GetCurrentProcessId()); }
        std::wstring q(const fs::path &p) { return L"\"" + p.wstring() + L"\""; }

        double g_fraction = 0.0;
        void progress(double f, const std::string &text)
        {
            g_fraction = std::clamp(f, 0.0, 1.0);
            std::printf("progress %.4f %s\n", g_fraction, text.c_str());
            std::fflush(stdout);
        }
        void say(const std::string &text) { progress(g_fraction, text); }
        int fail(const std::string &text)
        {
            std::printf("%s\n", text.c_str());
            std::fflush(stdout);
            return 1;
        }

        bool toolComplete(const fs::path &root)
        {
            std::error_code ec;
            const fs::path bin = ffmpegBin(root);
            for (const char *f : {"ffmpeg.exe", "avcodec-61.dll", "avfilter-10.dll", "avformat-61.dll", "avutil-59.dll", "swscale-8.dll", "swresample-5.dll"})
            {
                const uintmax_t bytes = fs::file_size(bin / f, ec); // an error for a folder or a missing file
                if (ec || bytes == 0)
                    return false;
            }
            return true;
        }

        // FFmpeg, downloaded and unpacked by our own code (portable_fetch: WinHTTP and a zip reader), as the HD Pictures step does for
        // its upscaler: the SHA-256 pin is checked on the finished file BEFORE anything is unpacked (a mismatch deletes the file and
        // nothing is used), TLS check on, unpacked beside the real folder and renamed in whole.
        // K1_HD_MOVIES_TEST_URL (a file:// or http:// address) replaces only the address, never the pin.
        bool getFfmpeg(std::string &why)
        {
            std::error_code ec;
            if (toolComplete(ffmpegRoot()))
                return true;
            if (usingEnvTool())
                return why = "K1_FFMPEG_DIR does not hold a complete FFmpeg (ffmpeg.exe and its DLLs)", false;
            const fs::path tools = ffmpegRoot().parent_path();
            const fs::path zip = tools / (L"ffmpeg" + own() + L".zip");
            const fs::path part = tools / (L"ffmpeg" + own() + L".part");
            fs::create_directories(tools, ec);
            const auto bad = [&](const std::string &m)
            {
                fs::remove(zip, ec);
                fs::remove_all(part, ec);
                why = m;
                return false;
            };
            say("Downloading FFmpeg (35 MB)");
            std::string err;
            FetchOptions fo;
            fo.stop = &g_stop;
            fo.maxBytes = 300ull << 20; // the real file is 35 MB
            fo.totalTimeoutMs = kDownloadTimeoutMs;
            fo.userAgent = "Kessen1PC";
            std::string url = kFfmpegUrl;
            if (const char *t = std::getenv("K1_HD_MOVIES_TEST_URL"); t && *t)
                url = t, fo.allowTestUrls = true; // the pin below still applies
            fo.progress = [lastMb = ~0ull](uint64_t got, uint64_t total) mutable
            {
                const uint64_t mb = got >> 20;
                if (mb != lastMb && total && (mb % 4 == 0 || got == total))
                {
                    lastMb = mb;
                    say("Downloading FFmpeg (" + std::to_string(mb) + " of " + std::to_string(total >> 20) + " MB)");
                }
            };
            if (!httpDownload(url, zip, kFfmpegSha256, err, fo))
                return bad("Could not download FFmpeg: " + err);
            say("Unpacking FFmpeg");
            fs::create_directories(part, ec);
            if (!unzipTo(zip, part, err, 1ull << 30, &g_stop, kUnzipTimeoutMs) || !toolComplete(part))
                return bad("Could not unpack FFmpeg: " + (err.empty() ? std::string("files missing") : err));
            // One run publishes at a time, so none removes what another has just put there.
            Handle publish(CreateMutexW(nullptr, FALSE, L"Local\\Kessen1HdFfmpeg"));
            DWORD waited = publish.ok() ? WAIT_TIMEOUT : WAIT_FAILED;
            for (int i = 0; i < 600 && waited == WAIT_TIMEOUT; ++i)
                waited = WaitForSingleObject(publish, 100);
            const bool mine = waited == WAIT_OBJECT_0 || waited == WAIT_ABANDONED;
            if (mine && !toolComplete(ffmpegRoot())) // another run may have finished first
            {
                fs::remove_all(ffmpegRoot(), ec);
                fs::rename(part, ffmpegRoot(), ec);
            }
            if (mine)
                ReleaseMutex(publish);
            publish.reset();
            fs::remove(zip, ec);
            fs::remove_all(part, ec);
            if (!toolComplete(ffmpegRoot()))
                return why = "Could not put FFmpeg into the tools folder.", false;
            return true;
        }

        // ---- the movies on the disc: the exact file list of the ISO9660 volume (MOVIE\*.PSS), nothing is guessed ----
        struct Movie
        {
            std::string name; // "OPENING"
            uint32_t lbn = 0; // first sector: what the game's sceCdStStart names
            uint64_t bytes = 0;
        };

        uint32_t le32(const uint8_t *p) { return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24); }

        bool readAt(std::ifstream &f, uint64_t off, void *dst, size_t n)
        {
            f.clear();
            f.seekg(std::streamoff(off));
            f.read(static_cast<char *>(dst), std::streamsize(n));
            return bool(f) && size_t(f.gcount()) == n;
        }

        struct Rec
        {
            std::string name;
            uint32_t extent = 0, size = 0;
            bool dir = false;
        };

        // The records of one directory extent. False when the data is not a plausible directory.
        bool listDir(std::ifstream &f, uint32_t extent, uint32_t size, uint64_t isoBytes, std::vector<Rec> &out, std::string &why)
        {
            if (size == 0 || size > (1u << 20) || uint64_t(extent) * kSector + size > isoBytes)
                return why = "a directory of the disc image is out of range", false;
            std::vector<uint8_t> d(size);
            if (!readAt(f, uint64_t(extent) * kSector, d.data(), d.size()))
                return why = "could not read a directory of the disc image", false;
            for (size_t o = 0; o < d.size();)
            {
                const size_t len = d[o];
                if (len == 0)
                {
                    o = (o / kSector + 1) * kSector; // records do not cross sectors
                    continue;
                }
                if (len < 34 || o + len > d.size())
                    return why = "a directory record of the disc image is damaged", false;
                const uint8_t *r = d.data() + o;
                const size_t nl = r[32];
                if (33 + nl > len)
                    return why = "a directory record of the disc image is damaged", false;
                Rec rec;
                rec.extent = le32(r + 2);
                rec.size = le32(r + 10);
                rec.dir = (r[25] & 2) != 0;
                if (r[1] != 0 || (r[25] & 0x80) || r[26] != 0) // extended attributes, multi-extent or interleaved: the sector maths would be wrong
                    rec.name = "\x01rejected";
                else
                    rec.name.assign(reinterpret_cast<const char *>(r + 33), nl);
                out.push_back(std::move(rec));
                o += len;
            }
            return true;
        }

        std::string upperNoVersion(std::string s)
        {
            for (char &c : s)
                c = char(std::toupper(static_cast<unsigned char>(c)));
            if (const size_t semi = s.find(';'); semi != std::string::npos)
                s.erase(semi);
            return s;
        }

        bool findMovies(const fs::path &iso, std::vector<Movie> &movies, std::string &why)
        {
            std::ifstream f(iso, std::ios::binary);
            if (!f)
                return why = "Could not open the disc image.", false;
            std::error_code ec;
            const uint64_t isoBytes = fs::file_size(iso, ec);
            uint8_t pvd[kSector];
            if (ec || !readAt(f, uint64_t(16) * kSector, pvd, sizeof pvd) || pvd[0] != 1 || std::memcmp(pvd + 1, "CD001", 5) != 0 ||
                pvd[128] != 0 || pvd[129] != 8) // logical block size 2048 (little-endian at 128)
                return why = "The disc image is not an ISO9660 image with 2048-byte blocks.", false;
            std::vector<Rec> root;
            if (!listDir(f, le32(pvd + 158), le32(pvd + 166), isoBytes, root, why))
                return false;
            const Rec *movieDir = nullptr;
            for (const Rec &r : root)
                if (r.dir && upperNoVersion(r.name) == "MOVIE")
                    movieDir = &r;
            if (!movieDir)
                return why = "The disc image has no MOVIE folder.", false;
            std::vector<Rec> files;
            if (!listDir(f, movieDir->extent, movieDir->size, isoBytes, files, why))
                return false;
            std::set<uint32_t> seen;
            for (const Rec &r : files)
            {
                const std::string n = upperNoVersion(r.name);
                if (r.dir || n.size() < 5 || n.compare(n.size() - 4, 4, ".PSS") != 0)
                    continue;
                if (r.name[0] == '\x01')
                    return why = "A movie of the disc image is stored in a way this step does not read.", false;
                if (r.size == 0 || uint64_t(r.extent) * kSector + r.size > isoBytes || !seen.insert(r.extent).second)
                    return why = "A movie of the disc image is out of range.", false;
                // The game's sceCdStStart names this sector: it must be the first pack of an MPEG program stream.
                uint8_t head[16];
                if (!readAt(f, uint64_t(r.extent) * kSector, head, sizeof head) || head[0] || head[1] || head[2] != 1 || head[3] != 0xBA)
                    return why = "A movie of the disc image does not start with an MPEG pack: this is not the US disc.", false;
                movies.push_back({n.substr(0, n.size() - 4), r.extent, r.size});
            }
            std::sort(movies.begin(), movies.end(), [](const Movie &a, const Movie &b) { return a.lbn < b.lbn; });
            return true;
        }

        bool copyMovie(const fs::path &iso, const Movie &m, const fs::path &out)
        {
            std::ifstream in(iso, std::ios::binary);
            std::ofstream o(out, std::ios::binary | std::ios::trunc);
            if (!in || !o)
                return false;
            in.seekg(std::streamoff(uint64_t(m.lbn) * kSector));
            std::vector<char> buf(size_t(1) << 20);
            for (uint64_t left = m.bytes; left;)
            {
                const size_t n = size_t(std::min<uint64_t>(left, buf.size()));
                in.read(buf.data(), std::streamsize(n));
                if (size_t(in.gcount()) != n)
                    return false;
                o.write(buf.data(), std::streamsize(n));
                left -= n;
            }
            o.close();
            return bool(o);
        }

        std::string slurp(const fs::path &p)
        {
            std::ifstream f(p, std::ios::binary);
            std::ostringstream s;
            s << f.rdbuf();
            return s.str();
        }

        // idet's summary line of an `ffmpeg -vf idet` run: "Multi frame detection: TFF: 0 BFF: 0 Progressive: 290 Undetermined: 10".
        struct Idet
        {
            long tff = -1, bff = 0, prog = 0, undet = 0;
            bool parsed() const { return tff >= 0; }
            bool interlaced() const
            {
                const long classified = tff + bff + prog;
                return classified >= 20 && double(tff + bff) >= kInterlacedShare * double(classified);
            }
        };
        Idet parseIdet(const std::string &text)
        {
            Idet r;
            const std::string key = "Multi frame detection:";
            const size_t at = text.rfind(key);
            if (at == std::string::npos)
                return r;
            long t = 0, b = 0, p = 0, u = 0;
            if (std::sscanf(text.c_str() + at + key.size(), " TFF: %ld BFF: %ld Progressive: %ld Undetermined: %ld", &t, &b, &p, &u) == 4)
                r.tff = t, r.bff = b, r.prog = p, r.undet = u;
            return r;
        }
        long lastFrameCount(const std::string &text) // the last "frame=  1234" of ffmpeg's -stats
        {
            long n = -1;
            for (size_t at = 0; (at = text.find("frame=", at)) != std::string::npos; at += 6)
            {
                long v = 0;
                if (std::sscanf(text.c_str() + at + 6, " %ld", &v) == 1)
                    n = v;
            }
            return n;
        }

        bool mp4Whole(const fs::path &p, uint64_t expectBytes) // the size of the file as recorded, and an MP4 'ftyp' box at the start
        {
            std::error_code ec;
            const uintmax_t bytes = fs::file_size(p, ec);
            if (ec || bytes < 1024 || (expectBytes && bytes != expectBytes))
                return false;
            std::ifstream f(p, std::ios::binary);
            char head[8];
            return f.read(head, sizeof head) && std::memcmp(head + 4, "ftyp", 4) == 0;
        }

        bool removedFile(const fs::path &p) // gone afterwards (an error is a failure; a missing file is fine)
        {
            std::error_code ec;
            fs::remove(p, ec);
            return !ec && !fs::exists(p, ec);
        }

        // ---- the marker: recipe, then "<first sector> <bytes>" per movie ----
        struct Marker
        {
            std::string recipe;
            std::vector<std::pair<uint32_t, uint64_t>> files;
        };
        bool readMarker(Marker &m)
        {
            std::ifstream f(markerFile());
            if (!f)
                return false;
            std::getline(f, m.recipe);
            if (!m.recipe.empty() && m.recipe.back() == '\r')
                m.recipe.pop_back();
            std::string line;
            while (std::getline(f, line))
            {
                if (!line.empty() && line.back() == '\r')
                    line.pop_back();
                if (line.empty())
                    continue;
                unsigned long long lbn = 0, bytes = 0;
                char extra = 0;
                if (std::sscanf(line.c_str(), "%llu %llu%c", &lbn, &bytes, &extra) != 2 || lbn > 99999999ull)
                    return false;
                m.files.emplace_back(uint32_t(lbn), bytes);
            }
            return true;
        }
        fs::path movieFile(uint32_t lbn) { return hdMoviesDir() / (std::to_string(lbn) + ".mp4"); }

        std::string readLine(const fs::path &p)
        {
            std::ifstream f(p);
            std::string line;
            std::getline(f, line);
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            return line;
        }

        bool writeWhole(const fs::path &p, const std::string &text) // temp, then rename: a stopped run leaves no half file
        {
            std::error_code ec;
            const fs::path tmp = p.wstring() + own() + L".tmp";
            {
                std::ofstream o(tmp, std::ios::binary | std::ios::trunc);
                o.write(text.data(), std::streamsize(text.size()));
                o.flush();
                if (!o)
                {
                    o.close();
                    fs::remove(tmp, ec);
                    return false;
                }
            }
            fs::rename(tmp, p, ec);
            if (ec)
                fs::remove(tmp, ec);
            return !ec;
        }

        struct Made
        {
            bool ok = false, stopped = false;
            bool interlaced = false;
            long frames = -1;
            uint64_t bytes = 0;
            std::string why;
        };

        // One movie: out of the disc, an idet look, then filtered and encoded in one pass (every frame kept: the player counts them),
        // renamed into movies\hd only when whole.
        Made makeMovie(const fs::path &iso, const Movie &m, const fs::path &ffmpeg)
        {
            Made r;
            std::error_code ec;
            if (fs::exists(workDir(), ec) && winproc::isReparsePoint(workDir())) // never delete through a link
                return r.why = "the work folder is a link, not a folder of ours", r;
            fs::remove_all(workDir(), ec);
            fs::create_directories(workDir(), ec);
            const fs::path pss = workDir() / "movie.pss", out = workDir() / "movie.mp4", log = workDir() / "ffmpeg.log";
            if (!copyMovie(iso, m, pss))
                return r.why = "could not read the movie from the disc image (is the disk full?)", r;
            auto run = [&](const std::wstring &args, unsigned ms) { return winproc::runTool(ffmpeg, args, workDir(), ms, g_stop, &log); };
            // A whole decode pass first: idet's verdict over every frame, and the number of frames the encode must keep.
            Run rc = run(L"-hide_banner -v info -stats -i " + q(pss) + L" -an -vf idet -f null -", kIdetTimeoutMs);
            if (rc == Run::Stopped)
                return r.stopped = true, r;
            const Idet idet = parseIdet(slurp(log));
            const long sourceFrames = lastFrameCount(slurp(log));
            if (rc != Run::Ok || !idet.parsed() || sourceFrames <= 0)
                return r.why = "FFmpeg could not look at the movie (idet)", r;
            r.interlaced = idet.interlaced();
            if (const wchar_t *t = _wgetenv(L"K1_HD_MOVIES_TEST_FORCE_DEINT"); t && *t == L'1') // test hook: exercises the yadif graph
                r.interlaced = true;
            std::printf("[hd-movies] %s idet TFF=%ld BFF=%ld progressive=%ld undetermined=%ld -> %s\n", m.name.c_str(), idet.tff, idet.bff,
                        idet.prog, idet.undet, r.interlaced ? "deinterlace" : "progressive (no deinterlace)");
            std::fflush(stdout);
            const std::wstring args = L"-hide_banner -v error -stats -abort_on empty_output -y -i " + q(pss) +
                                      L" -an -fps_mode passthrough -vf " + (r.interlaced ? kFilterDeint : kFilter) +
                                      L" -c:v h264_mf -b:v 8M -rate_control quality -quality 80 -pix_fmt nv12 " + q(out);
            unsigned encodeMs = kMovieTimeoutMs;
            if (const wchar_t *t = _wgetenv(L"K1_HD_MOVIES_TEST_TIMEOUT_MS"); t && *t) // test hook: a deadline that must fire
                encodeMs = unsigned(std::wcstoul(t, nullptr, 10));
            rc = run(args, encodeMs);
            if (rc == Run::Stopped)
                return r.stopped = true, r;
            if (rc == Run::TimedOut)
                return r.why = "FFmpeg took too long on this movie and was stopped", r;
            if (rc != Run::Ok)
                return r.why = "FFmpeg could not make the movie (Windows' H.264 encoder, Media Foundation, is needed)", r;
            // The streams of some movies start on pictures whose references are missing (FFmpeg flags them corrupt, the game's decoder
            // shows them too), so decode warnings are expected and no -xerror: instead every frame must be kept, exactly.
            r.frames = lastFrameCount(slurp(log));
            if (r.frames != sourceFrames)
                return r.why = "the movie came out with " + std::to_string(r.frames) + " frames instead of " + std::to_string(sourceFrames), r;
            if (!mp4Whole(out, 0))
                return r.why = "FFmpeg wrote no usable file", r;
            r.bytes = fs::file_size(out, ec);
            fs::create_directories(hdMoviesDir(), ec);
            fs::rename(out, movieFile(m.lbn), ec);
            if (ec)
                return r.why = "could not write the movie into movies\\hd", r;
            fs::remove_all(workDir(), ec);
            r.ok = true;
            return r;
        }

        // ---- launcher job ----
        std::atomic<bool> g_killed{false}; // the launcher ended the step by force (Stop or time limit): the done mark must not survive it
        HANDLE g_childJob = nullptr;       // the running step and everything it starts (owned by the watcher thread)
        std::atomic<bool> g_running{false}, g_failed{false};
        std::atomic<double> g_progress{0.0};
        std::string g_message;
        fs::path g_iso;
        Handle g_playLock;

        void setMessage(const std::string &m)
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            g_message = m;
        }

        // The child's lines: "progress <f> <text>" moves the bar; other lines that are not log lines are shown. Polls the pipe, so it
        // ends when the child does, and a step that runs far too long is killed (its job: FFmpeg goes with it).
        void readLines(HANDLE pipe, HANDLE proc, HANDLE job)
        {
            std::string pending;
            char buf[512];
            ULONGLONG deadline = GetTickCount64() + kJobTimeoutMs;
            for (;;)
            {
                if (GetTickCount64() > deadline)
                {
                    g_killed = true;
                    TerminateJobObject(job, 1);
                    setMessage("The HD movies step took too long and was stopped.");
                    deadline = ~0ull;
                }
                DWORD avail = 0, n = 0;
                if (!PeekNamedPipe(pipe, nullptr, 0, nullptr, &avail, nullptr))
                    break; // every writer has closed
                if (!avail)
                {
                    if (WaitForSingleObject(proc, 50) == WAIT_OBJECT_0)
                    {
                        if (PeekNamedPipe(pipe, nullptr, 0, nullptr, &avail, nullptr) && avail)
                            continue; // the last lines
                        break;
                    }
                    continue;
                }
                if (!ReadFile(pipe, buf, std::min<DWORD>(avail, sizeof buf), &n, nullptr) || !n)
                    break;
                pending.append(buf, n);
                for (size_t nl; (nl = pending.find('\n')) != std::string::npos;)
                {
                    std::string line = pending.substr(0, nl);
                    pending.erase(0, nl + 1);
                    if (!line.empty() && line.back() == '\r')
                        line.pop_back();
                    double f = 0.0;
                    int used = 0;
                    if (std::sscanf(line.c_str(), "progress %lf %n", &f, &used) == 1 && used > 0)
                    {
                        g_progress = f;
                        setMessage(line.substr(size_t(used)));
                    }
                    else if (!line.empty() && line[0] != '[' && line.rfind("INFO", 0) != 0)
                        setMessage(line);
                }
            }
        }

        BOOL WINAPI onConsoleEnd(DWORD)
        {
            g_stop = true; // Ctrl+C or a closing console: the step stops at its next check and leaves no marker
            return TRUE;
        }

        uint64_t freeBytes(const fs::path &p)
        {
            ULARGE_INTEGER avail{};
            return GetDiskFreeSpaceExW(p.c_str(), &avail, nullptr, nullptr) ? avail.QuadPart : 0;
        }
    }

    fs::path hdMoviesDir() { return exeDir() / "movies" / "hd"; }

    bool hdMoviesBuilt()
    {
        Marker m;
        if (!readMarker(m) || m.recipe != kRecipe || m.files.size() != kMovieCount)
            return false;
        std::set<uint32_t> seen;
        for (const auto &f : m.files)
            if (!seen.insert(f.first).second || !mp4Whole(movieFile(f.first), f.second))
                return false;
        return true;
    }

    bool hdMoviesBuiltCached()
    {
        static ULONGLONG at = 0;
        static bool value = false;
        const ULONGLONG now = GetTickCount64();
        if (at == 0 || now - at > 2000)
        {
            value = hdMoviesBuilt();
            at = now;
        }
        return value;
    }

    bool hdMoviesHoldForPlay(std::string &why)
    {
        if (g_playLock.ok())
            return true;
        std::error_code ec;
        const fs::path lockFile = packLockFile();
        Handle h(CreateFileW(lockFile.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
        if (!h.ok() && GetLastError() == ERROR_FILE_NOT_FOUND && fs::is_directory(moviesRoot(), ec)) // first use: make the lock file
            h.reset(CreateFileW(lockFile.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
        if (!h.ok())
        {
            const DWORD e = GetLastError();
            why = e == ERROR_SHARING_VIOLATION ? "the HD movies are being made right now"
                  : (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND) ? "no HD movies have been made yet"
                                                                              : "the pack lock cannot be opened";
            return false;
        }
        g_playLock.reset(h.h);
        h.h = nullptr;
        return true;
    }
    void hdMoviesReleasePlay() { g_playLock.reset(); }
    void hdMoviesActivate() { g_active = true; }
    bool hdMoviesActive() { return g_active; } // used by hd_movies_play.cpp (declared there)

    int hdMoviesBuild(const fs::path &iso)
    {
        std::error_code ec;
        SetConsoleCtrlHandler(onConsoleEnd, TRUE);
        // Test hooks (never set by players): build only some movies, named ("OPENING,STAFF") or the first N by sector. No done mark then.
        std::set<std::string> only;
        size_t limit = 0;
        if (const char *o = std::getenv("K1_HD_MOVIES_ONLY"); o && *o)
        {
            std::string t = o;
            for (size_t p = 0; p <= t.size();)
            {
                const size_t c = t.find(',', p);
                only.insert(t.substr(p, c == std::string::npos ? std::string::npos : c - p));
                if (c == std::string::npos)
                    break;
                p = c + 1;
            }
        }
        if (const char *o = std::getenv("K1_HD_MOVIES_LIMIT"); o && *o)
            limit = size_t(std::strtoul(o, nullptr, 10));
        const bool subset = !only.empty() || limit;

        // One maker at a time per install, and none while a game has the pack open: the exclusive pack lock.
        fs::create_directories(moviesRoot(), ec);
        Handle lock(CreateFileW(packLockFile().c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
        if (!lock.ok())
            return fail("The HD movies cannot be made now: the game (or another HD movies step) is using them, or the movies folder cannot be written. Close the game and run the step again; nothing was changed.");
        if (!winproc::isReparsePoint(workDir()))
            fs::remove_all(workDir(), ec); // the leftover of a run that was killed (we hold the lock: it is nobody's)
        progress(0.01, "Finding the movies on the disc");
        std::vector<Movie> movies;
        std::string why;
        if (!findMovies(iso, movies, why))
            return fail(why);
        if (!subset && movies.size() != kMovieCount)
            return fail("The disc image holds " + std::to_string(movies.size()) + " movies, not " + std::to_string(kMovieCount) + ": is it the US disc?");
        if (subset)
        {
            std::vector<Movie> keep;
            for (const Movie &m : movies)
                if (only.empty() ? true : only.count(m.name) != 0)
                    keep.push_back(m);
            if (limit && keep.size() > limit)
                keep.resize(limit);
            if (keep.empty())
                return fail("The test selection matches no movie.");
            movies = keep;
        }
        if (g_stop)
            return fail("Stopped.");
        progress(0.02, "Getting FFmpeg");
        if (!getFfmpeg(why))
            return fail(g_stop ? std::string("Stopped.") : why);
        const fs::path ffmpeg = ffmpegBin(ffmpegRoot()) / "ffmpeg.exe";
        if (g_stop)
            return fail("Stopped.");

        // The old done mark goes first (checked: without it the game never uses the folder). Movies of the same recipe stay, so a
        // stopped run carries on; a different recipe purges them (a purge that fails stops the step).
        const std::string oldRecipe = readLine(recipeFile());
        if (!removedFile(markerFile()))
            return fail("Could not remove the old done mark from the movies folder: close the game and try again.");
        if (oldRecipe != kRecipe)
        {
            fs::remove_all(hdMoviesDir(), ec);
            if (ec || fs::exists(hdMoviesDir(), ec))
                return fail("Could not replace the old HD movies: close the game and try again.");
        }
        fs::create_directories(hdMoviesDir(), ec);
        if (ec || !fs::is_directory(hdMoviesDir()))
            return fail("Could not write into the movies folder.");
        if (oldRecipe != kRecipe && !writeWhole(recipeFile(), std::string(kRecipe) + "\n"))
            return fail("Could not write into the movies folder.");
        if (!subset)
        {
            uint64_t have = 0;
            for (const Movie &m : movies)
                if (mp4Whole(movieFile(m.lbn), 0))
                    have += fs::file_size(movieFile(m.lbn), ec);
            const uint64_t free = freeBytes(hdMoviesDir()), need = kNeedFreeBytes > have ? kNeedFreeBytes - have : 0;
            if (free < need)
                return fail("There is not enough free disk space for the HD movies: about " + std::to_string((need + (1ull << 30) - 1) >> 30) +
                            " GB more is needed here and " + std::to_string(free >> 30) + " GB is free. Nothing was made.");
        }

        uint64_t totalBytes = 0, doneBytes = 0;
        for (const Movie &m : movies)
            totalBytes += m.bytes;
        int failures = 0;
        size_t index = 0;
        std::vector<std::pair<uint32_t, uint64_t>> written;
        const ULONGLONG t0 = GetTickCount64();
        for (const Movie &m : movies)
        {
            ++index;
            progress(0.03 + 0.96 * double(doneBytes) / double(totalBytes), "Sharpening movie " + std::to_string(index) + " of " + std::to_string(movies.size()));
            if (mp4Whole(movieFile(m.lbn), 0))
            {
                written.emplace_back(m.lbn, fs::file_size(movieFile(m.lbn), ec));
                doneBytes += m.bytes;
                std::printf("[hd-movies] %s lbn=%u already made\n", m.name.c_str(), m.lbn);
                continue;
            }
            const ULONGLONG m0 = GetTickCount64();
            const Made r = makeMovie(iso, m, ffmpeg);
            if (r.stopped || g_stop)
            {
                fs::remove_all(workDir(), ec);
                return fail("Stopped.");
            }
            doneBytes += m.bytes;
            if (!r.ok)
            {
                std::printf("[hd-movies] %s lbn=%u FAILED: %s\n", m.name.c_str(), m.lbn, r.why.c_str());
                std::fflush(stdout);
                ++failures;
                continue;
            }
            std::printf("[hd-movies] %s lbn=%u frames=%ld bytes=%llu interlaced=%d seconds=%.1f\n", m.name.c_str(), m.lbn, r.frames,
                        static_cast<unsigned long long>(r.bytes), r.interlaced ? 1 : 0, double(GetTickCount64() - m0) / 1000.0);
            std::fflush(stdout);
            written.emplace_back(m.lbn, r.bytes);
        }
        fs::remove_all(workDir(), ec);
        std::printf("[hd-movies] %zu movies in %.1f minutes\n", movies.size(), double(GetTickCount64() - t0) / 60000.0);
        if (failures || written.size() != movies.size())
        {
            std::printf("%d of %zu movies could not be made; no pack is marked finished. Run the step again to retry.\n",
                        failures ? failures : int(movies.size() - written.size()), movies.size());
            return 1;
        }
        if (subset)
        {
            std::printf("[hd-movies] test selection of %zu movies made; no done mark is written for a partial set.\n", written.size());
            progress(1.0, "Done (test selection)");
            return 0;
        }
        std::ostringstream mk;
        mk << kRecipe << "\n";
        for (const auto &w : written)
            mk << w.first << " " << w.second << "\n";
        if (g_stop)
            return fail("Stopped.");
        if (!writeWhole(markerFile(), mk.str()))
            return fail("Could not write the done mark: run the step again.");
        if (const wchar_t *t = _wgetenv(L"K1_HD_MOVIES_TEST_CANCEL_AT_PUBLISH"); t && *t == L'1')
            g_stop = true; // test hook: a cancel that arrives during publication
        if (const wchar_t *t = _wgetenv(L"K1_HD_MOVIES_TEST_HOLD_AT_PUBLISH_MS"); t && *t) // test hook: lets a kill land after the mark
            Sleep(DWORD(std::wcstoul(t, nullptr, 10)));
        const std::string noMark = "The done mark could not be removed (the pack may count as finished although the step failed): close the game and run the step again.";
        if (g_stop)
            return removedFile(markerFile()) ? fail("Stopped.") : fail("Stopped. " + noMark);
        if (!hdMoviesBuilt())
            return removedFile(markerFile()) ? fail("The finished pack did not pass its own check: run the step again.")
                                             : fail("The finished pack did not pass its own check. " + noMark);
        progress(1.0, "Done: " + std::to_string(written.size()) + " movies");
        return 0;
    }

    void hdMoviesSetIso(const fs::path &iso) { g_iso = fs::absolute(iso); }

    void hdMoviesJobStart()
    {
        if (g_running)
            return;
        std::wstring self(MAX_PATH, L'\0');
        for (;;)
        {
            const DWORD n = GetModuleFileNameW(nullptr, self.data(), DWORD(self.size()));
            if (n && n < self.size())
            {
                self.resize(n);
                break;
            }
            if (!n || self.size() >= 32768)
            {
                g_failed = true;
                setMessage("Could not start the HD movies step.");
                return;
            }
            self.resize(self.size() * 2);
        }
        const std::wstring cmd = L"\"" + self + L"\" --build-hd-movies --iso " + q(g_iso);
        SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
        HANDLE readRaw = nullptr, writeRaw = nullptr;
        const auto failed = [](const char *why)
        {
            g_failed = true;
            setMessage(why);
        };
        if (!CreatePipe(&readRaw, &writeRaw, &sa, 0))
            return failed("Could not start the HD movies step.");
        Handle read(readRaw), write(writeRaw), job;
        SetHandleInformation(read, HANDLE_FLAG_INHERIT, 0);
        PROCESS_INFORMATION pi{};
        // Only the pipe's write end is inherited (and goes to the child's stdout/stderr); the child's own child gets even less.
        if (!winproc::spawnSuspended(cmd, exeDir(), CREATE_NO_WINDOW, nullptr, write, write, pi))
            return failed("Could not start the HD movies step.");
        write.reset();
        Handle process(pi.hProcess), thread(pi.hThread);
        // In a job before it runs: whatever it starts is in the job from birth, so Stop cannot miss FFmpeg.
        if (!winproc::jobOwn(job, process) || ResumeThread(thread) == DWORD(-1))
        {
            TerminateProcess(process, 1); // still suspended: it never ran
            return failed("Could not start the HD movies step.");
        }
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            g_childJob = job.h;
        }
        g_progress = 0.0;
        g_failed = false;
        g_killed = false;
        g_running = true;
        setMessage("Starting");
        // The watcher thread owns all four handles from here.
        const HANDLE hRead = read.h, hProc = process.h, hJob = job.h;
        read.h = process.h = job.h = nullptr;
        std::thread([hRead, hProc, hJob]
                    {
            readLines(hRead, hProc, hJob);
            if (WaitForSingleObject(hProc, 10000) != WAIT_OBJECT_0) // the pipe closed but the step lingers
            {
                g_killed = true;
                TerminateJobObject(hJob, 1);
                WaitForSingleObject(hProc, 5000);
            }
            DWORD code = 1;
            GetExitCodeProcess(hProc, &code);
            bool markFailed = false;
            if (g_killed && code != 0) // forced end: a mark published just before the kill is not a finished, checked pack
            {
                markFailed = !removedFile(markerFile());
                if (markFailed)
                    setMessage("The step was stopped but the done mark could not be removed: run the step again.");
            }
            {
                std::lock_guard<std::mutex> lock(g_mutex);
                g_childJob = nullptr;
            }
            CloseHandle(hRead);
            CloseHandle(hProc);
            CloseHandle(hJob); // kills anything still in the job
            g_failed = code != 0 || markFailed;
            g_running = false; })
            .detach();
    }

    void hdMoviesJobStop()
    {
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            if (g_childJob)
            {
                g_killed = true;
                TerminateJobObject(g_childJob, 1); // the step and FFmpeg (the watcher then removes the done mark)
            }
        }
        for (int i = 0; i < 1000 && g_running; ++i) // the watcher sees the end within a poll; never wait forever
            Sleep(10);
    }

    bool hdMoviesJobRunning() { return g_running; }
    bool hdMoviesJobFailed() { return g_failed; }
    double hdMoviesJobProgress() { return g_progress; }
    std::string hdMoviesJobMessage()
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        return g_message;
    }
}
