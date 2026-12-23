// See hd_pictures.h. Windows only: it reads the disc image, runs the upscaler as a process and writes PNG files.
// Fresh Kessen I code. The download/unpack/process recipe follows Kessen II's app/ai_hud.cpp (our own code, same author
// team; Real-ESRGAN ncnn Vulkan v0.2.5.0, program MIT, ncnn BSD-3-Clause, models BSD-3-Clause), the back-projection follows
// the 8a proof of concept (work\review\upscale-poc.md): the 4x picture is shrunk back to the original size, the difference
// to the original is enlarged (bicubic, as PIL's) and added, 12 rounds; so the shrunk-back copy equals the original and
// only the edges change.
#include "hd_pictures.h"
#include "hd_pictures_list.h"
#include "hd_battle_list.h"
#include "hd_disc.h"
#include "portable_fetch.h"
#include "settings.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define NOGDI  // raylib's Rectangle
#define NOUSER // raylib's CloseWindow, ShowCursor, LoadImage
#include <windows.h>

#include "raylib.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <mutex>
#include <random>
#include <set>
#include <sstream>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace kessen2
{
    namespace
    {
        // Change with anything that changes the pictures: they are then all made again.
        constexpr const char *kRecipe = "2: back-projection 12 rounds to the original, 2x, alpha = original (each texel doubled, so the shrunk-back alpha is exact), straight colour (grey of the network input removed, original colour kept below 50% alpha); plain = bicubic; ai = realesrgan-x4plus x4, pad 8; limits on the final file (alpha>0 pixels, over grey) mean<=4 max<=12";
        // Real-ESRGAN ncnn Vulkan v0.2.5.0, the pin of Kessen II's app/ai_hud.cpp (the same file Crimson Skies PC pins).
        constexpr const char *kEsrganUrl =
            "https://github.com/xinntao/Real-ESRGAN/releases/download/v0.2.5.0/realesrgan-ncnn-vulkan-20220424-windows.zip";
        constexpr const char *kEsrganSha256 = "abc02804e17982a3be33675e4d471e91ea374e65b70167abc09e31acb412802d";
        constexpr int kPad = 8, kRounds = 12;
        // Per-sheet limits (restated B7cr, before the batch): after shrinking the 2x picture to the original size.
        constexpr double kMaxMean = 4.0, kMaxMax = 12.0, kMinPsnr = 32.0, kMinSharp = 0.5, kMaxSharp = 2.0, kMinHp = 0.7071;

        constexpr unsigned kSheetTimeoutMs = 3 * 60 * 1000;      // one upscaler run (one sheet takes seconds)
        constexpr unsigned kAiStepTimeoutMs = 10 * 60 * 1000;    // all sheets of the AI step; then the plain pack is made instead
        constexpr unsigned kDownloadTimeoutMs = 15 * 60 * 1000;  // the 45 MB download as a whole
        constexpr unsigned kJobTimeoutMs = 45 * 60 * 1000;       // the launcher's whole step (download + AI + plain fallback)
        std::atomic<bool> g_stop{false};
        std::atomic<bool> g_diag{false};                         // K1_HD_PICTURES_DIAG=1: the extra plain-reference comparison
        std::mutex g_mutex; // g_message, g_job

        fs::path toolsDir()
        {
            if (const wchar_t *v = _wgetenv(L"K1_REALESRGAN_DIR"); v && *v) // tests: an existing unpacked copy, no download
                return fs::absolute(fs::path(std::wstring(v))); // tools may run in another folder
            return exeDir() / "tools" / "realesrgan";
        }
        bool usingEnvTool() { const wchar_t *v = _wgetenv(L"K1_REALESRGAN_DIR"); return v && *v; }
        fs::path upscalerExe() { return toolsDir() / "realesrgan-ncnn-vulkan.exe"; }
        fs::path replacementsDir() { return hdPicturesDir() / "replacements"; }
        fs::path markerFile() { return hdPicturesDir() / "hd_pictures_done.txt"; }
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

        bool toolComplete(const fs::path &dir)
        {
            std::error_code ec;
            for (const char *f : {"realesrgan-ncnn-vulkan.exe", "models/realesrgan-x4plus.param", "models/realesrgan-x4plus.bin"})
            {
                const uintmax_t bytes = fs::file_size(dir / f, ec); // an error for a folder or a missing file
                if (ec || bytes == 0)
                    return false;
            }
            return true;
        }

        // ---- handles owned by scope ----
        struct Handle
        {
            HANDLE h = nullptr;
            Handle() = default;
            explicit Handle(HANDLE x) : h(x) {}
            Handle(const Handle &) = delete;
            Handle &operator=(const Handle &) = delete;
            ~Handle() { reset(); }
            bool ok() const { return h && h != INVALID_HANDLE_VALUE; }
            void reset(HANDLE x = nullptr)
            {
                if (ok())
                    CloseHandle(h);
                h = x;
            }
            operator HANDLE() const { return h; }
        };

        // CreateProcessW, suspended, where the child inherits ONLY the handles listed (STARTUPINFOEX handle list): never the
        // launcher's progress pipe or any other inheritable handle of this process. Listed handles must be inheritable.
        bool spawnSuspended(std::wstring cmd, const fs::path &cwd, DWORD flags, HANDLE in, HANDLE out, HANDLE err, PROCESS_INFORMATION &pi)
        {
            HANDLE list[3];
            DWORD n = 0;
            for (HANDLE h : {in, out, err})
                if (h && std::find(list, list + n, h) == list + n)
                    list[n++] = h;
            SIZE_T bytes = 0;
            InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
            std::vector<char> storage(bytes);
            auto *attrs = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
            if (!bytes || !InitializeProcThreadAttributeList(attrs, 1, 0, &bytes))
                return false;
            bool ok = n && UpdateProcThreadAttribute(attrs, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, list, n * sizeof(HANDLE), nullptr, nullptr);
            if (ok)
            {
                STARTUPINFOEXW si{};
                si.StartupInfo.cb = sizeof si;
                si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
                si.StartupInfo.hStdInput = in;
                si.StartupInfo.hStdOutput = out;
                si.StartupInfo.hStdError = err;
                si.lpAttributeList = attrs;
                ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, flags | CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT, nullptr,
                                    cwd.c_str(), &si.StartupInfo, &pi) != FALSE;
            }
            DeleteProcThreadAttributeList(attrs);
            return ok;
        }

        // A job that kills everything in it when closed or terminated; the process is in it before it runs.
        bool jobOwn(Handle &job, HANDLE process)
        {
            job.reset(CreateJobObjectW(nullptr, nullptr));
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION li{};
            li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
            return job.ok() && SetInformationJobObject(job, JobObjectExtendedLimitInformation, &li, sizeof li) &&
                   AssignProcessToJobObject(job, process);
        }

        // ---- running the upscaler: hidden, low priority, in its own job, with a time limit ----
        enum class Run { Ok, Failed, TimedOut, Stopped };
        Run runTool(const fs::path &exe, const std::wstring &args, const fs::path &cwd, unsigned timeoutMs)
        {
            std::wstring cmd = L"\"" + exe.wstring() + L"\" " + args;
            SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
            Handle nul(CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr));
            if (!nul.ok())
                return Run::Failed;
            PROCESS_INFORMATION pi{};
            if (!spawnSuspended(cmd, cwd, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, nul, nul, nul, pi))
                return Run::Failed;
            Handle process(pi.hProcess), thread(pi.hThread), job;
            if (g_stop || !jobOwn(job, process))
            {
                TerminateProcess(process, 1); // still suspended: it never runs
                return g_stop ? Run::Stopped : Run::Failed;
            }
            if (ResumeThread(thread) == DWORD(-1))
                return Run::Failed; // the job's close kills it
            const ULONGLONG deadline = GetTickCount64() + timeoutMs;
            for (;;)
            {
                if (WaitForSingleObject(process, 100) == WAIT_OBJECT_0)
                    break;
                const bool stop = g_stop, late = GetTickCount64() >= deadline;
                if (stop || late)
                {
                    TerminateJobObject(job, 1);
                    WaitForSingleObject(process, 5000);
                    return stop ? Run::Stopped : Run::TimedOut;
                }
            }
            DWORD code = 1;
            GetExitCodeProcess(process, &code);
            return code == 0 ? Run::Ok : Run::Failed;
        }

        bool isReparsePoint(const fs::path &p)
        {
            const DWORD a = GetFileAttributesW(p.c_str());
            return a == INVALID_FILE_ATTRIBUTES || (a & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
        }

        // Real-ESRGAN's program, downloaded and unpacked by our own code (portable_fetch: WinHTTP and a zip reader). The SHA-256
        // pin is checked on the finished file BEFORE anything is unpacked (a mismatch deletes the file and nothing is used), and
        // the TLS check stays on. Unpacked beside the real folder and renamed in whole: a stopped run leaves nothing that
        // looks installed. K1_HD_PICTURES_TEST_URL (a file:// or http:// address) replaces only the address, never the pin.
        bool getUpscaler(std::string &why, std::atomic<bool> &stop, void (*tell)(const std::string &))
        {
            std::error_code ec;
            if (toolComplete(toolsDir()))
                return true;
            if (usingEnvTool())
                return why = "K1_REALESRGAN_DIR does not hold a complete Real-ESRGAN (exe and the two models)", false;
            const fs::path tools = toolsDir().parent_path();
            const fs::path zip = tools / (L"realesrgan" + own() + L".zip");
            const fs::path part = tools / (L"realesrgan" + own() + L".part");
            fs::create_directories(tools, ec);
            const auto bad = [&](const std::string &m)
            {
                fs::remove(zip, ec);
                fs::remove_all(part, ec);
                why = m;
                return false;
            };
            tell("Downloading Real-ESRGAN (45 MB)");
            std::string err;
            FetchOptions fo;
            fo.stop = &stop;
            fo.maxBytes = 200ull << 20; // the real file is 45 MB
            fo.totalTimeoutMs = kDownloadTimeoutMs;
            fo.userAgent = "Kessen1PC";
            std::string url = kEsrganUrl;
            if (const char *t = std::getenv("K1_HD_PICTURES_TEST_URL"); t && *t)
                url = t, fo.allowTestUrls = true; // the pin below still applies
            fo.progress = [tell, lastMb = ~0ull](uint64_t got, uint64_t total) mutable
            {
                const uint64_t mb = got >> 20;
                if (mb != lastMb && total && (mb % 4 == 0 || got == total))
                {
                    lastMb = mb;
                    tell("Downloading Real-ESRGAN (" + std::to_string(mb) + " of " + std::to_string(total >> 20) + " MB)");
                }
            };
            if (!httpDownload(url, zip, kEsrganSha256, err, fo))
                return bad("Could not download Real-ESRGAN: " + err);
            tell("Unpacking Real-ESRGAN");
            fs::create_directories(part, ec);
            if (!unzipTo(zip, part, err, 1ull << 30, &stop, 5 * 60 * 1000) || !toolComplete(part))
                return bad("Could not unpack Real-ESRGAN: " + (err.empty() ? std::string("files missing") : err));
            // One run publishes at a time, so none removes what another has just put there.
            Handle publish(CreateMutexW(nullptr, FALSE, L"Local\\Kessen1HdUpscaler"));
            DWORD waited = publish.ok() ? WAIT_TIMEOUT : WAIT_FAILED;
            for (int i = 0; i < 600 && waited == WAIT_TIMEOUT; ++i)
                waited = WaitForSingleObject(publish, 100);
            const bool mine = waited == WAIT_OBJECT_0 || waited == WAIT_ABANDONED;
            if (mine && !toolComplete(toolsDir())) // another run may have finished first
            {
                fs::remove_all(toolsDir(), ec);
                fs::rename(part, toolsDir(), ec);
            }
            if (mine)
                ReleaseMutex(publish);
            publish.reset();
            fs::remove(zip, ec);
            fs::remove_all(part, ec);
            if (!toolComplete(toolsDir()))
                return why = "Could not put Real-ESRGAN into the tools folder.", false;
            return true;
        }

        // ---- picture maths (float images, interleaved channels) ----
        struct Img
        {
            int w = 0, h = 0, c = 0;
            std::vector<float> d;
            Img() = default;
            Img(int w_, int h_, int c_) : w(w_), h(h_), c(c_), d(size_t(w_) * size_t(h_) * size_t(c_), 0.0f) {}
            float &at(int x, int y, int k) { return d[(size_t(y) * w + x) * c + k]; }
            float at(int x, int y, int k) const { return d[(size_t(y) * w + x) * c + k]; }
        };

        double cubicWeight(double x) // PIL's BICUBIC (a = -0.5)
        {
            constexpr double a = -0.5;
            x = std::fabs(x);
            if (x < 1.0)
                return ((a + 2.0) * x - (a + 3.0)) * x * x + 1.0;
            if (x < 2.0)
                return (((x - 5.0) * x + 8.0) * x - 4.0) * a;
            return 0.0;
        }

        struct Taps
        {
            int start = 0;
            std::vector<float> w;
        };
        std::vector<Taps> bicubicTaps(int src, int dst) // upscale: PIL's window and normalised weights
        {
            std::vector<Taps> t(static_cast<size_t>(dst));
            const double scale = double(src) / dst;
            for (int o = 0; o < dst; ++o)
            {
                const double center = (o + 0.5) * scale;
                const int lo = std::max(int(center - 2.0 + 0.5), 0), hi = std::min(int(center + 2.0 + 0.5), src);
                Taps &tp = t[size_t(o)];
                tp.start = lo;
                double sum = 0.0;
                for (int x = lo; x < hi; ++x)
                {
                    const double w = cubicWeight(x - center + 0.5);
                    tp.w.push_back(float(w));
                    sum += w;
                }
                for (float &w : tp.w)
                    w = float(w / sum);
            }
            return t;
        }

        Img bicubicUp(const Img &s, int dw, int dh) // horizontal pass, then vertical (as PIL)
        {
            const std::vector<Taps> tx = bicubicTaps(s.w, dw), ty = bicubicTaps(s.h, dh);
            Img mid(dw, s.h, s.c);
            for (int y = 0; y < s.h; ++y)
                for (int x = 0; x < dw; ++x)
                    for (int k = 0; k < s.c; ++k)
                    {
                        float acc = 0.0f;
                        const Taps &tp = tx[size_t(x)];
                        for (size_t i = 0; i < tp.w.size(); ++i)
                            acc += tp.w[i] * s.at(tp.start + int(i), y, k);
                        mid.at(x, y, k) = acc;
                    }
            Img out(dw, dh, s.c);
            for (int y = 0; y < dh; ++y)
            {
                const Taps &tp = ty[size_t(y)];
                for (int x = 0; x < dw; ++x)
                    for (int k = 0; k < s.c; ++k)
                    {
                        float acc = 0.0f;
                        for (size_t i = 0; i < tp.w.size(); ++i)
                            acc += tp.w[i] * mid.at(x, tp.start + int(i), k);
                        out.at(x, y, k) = acc;
                    }
            }
            return out;
        }

        Img boxDown(const Img &s, int f) // mean of f x f blocks
        {
            Img o(s.w / f, s.h / f, s.c);
            const float inv = 1.0f / float(f * f);
            for (int y = 0; y < o.h; ++y)
                for (int x = 0; x < o.w; ++x)
                    for (int k = 0; k < s.c; ++k)
                    {
                        float acc = 0.0f;
                        for (int dy = 0; dy < f; ++dy)
                            for (int dx = 0; dx < f; ++dx)
                                acc += s.at(x * f + dx, y * f + dy, k);
                        o.at(x, y, k) = acc * inv;
                    }
            return o;
        }

        // x (f times the size of flat) is pulled onto flat: its f-box shrunk copy equals flat afterwards (to rounding).
        void backProject(const Img &flat, Img &x, int f)
        {
            for (int round = 0; round < kRounds; ++round)
            {
                Img err = boxDown(x, f);
                for (size_t i = 0; i < err.d.size(); ++i)
                    err.d[i] = flat.d[i] - err.d[i];
                const Img e = bicubicUp(err, x.w, x.h);
                for (size_t i = 0; i < x.d.size(); ++i)
                    x.d[i] = std::clamp(x.d[i] + e.d[i], 0.0f, 255.0f);
            }
        }

        Img lumaOf(const Img &c)
        {
            Img l(c.w, c.h, 1);
            for (int y = 0; y < c.h; ++y)
                for (int x = 0; x < c.w; ++x)
                    l.at(x, y, 0) = 0.299f * c.at(x, y, 0) + 0.587f * c.at(x, y, 1) + 0.114f * c.at(x, y, 2);
            return l;
        }

        // |gradient| of a luma plane (central differences, one-sided at the border, as numpy.gradient).
        Img gradMag(const Img &l)
        {
            Img g(l.w, l.h, 1);
            for (int y = 0; y < l.h; ++y)
                for (int x = 0; x < l.w; ++x)
                {
                    const float gx = x == 0 ? l.at(1, y, 0) - l.at(0, y, 0)
                                   : x == l.w - 1 ? l.at(x, y, 0) - l.at(x - 1, y, 0)
                                                  : (l.at(x + 1, y, 0) - l.at(x - 1, y, 0)) * 0.5f;
                    const float gy = y == 0 ? l.at(x, 1, 0) - l.at(x, 0, 0)
                                   : y == l.h - 1 ? l.at(x, y, 0) - l.at(x, y - 1, 0)
                                                  : (l.at(x, y + 1, 0) - l.at(x, y - 1, 0)) * 0.5f;
                    g.at(x, y, 0) = std::sqrt(gx * gx + gy * gy);
                }
            return g;
        }

        double meanOf(const Img &i)
        {
            double s = 0;
            for (float v : i.d)
                s += v;
            return i.d.empty() ? 0.0 : s / double(i.d.size());
        }

        double highPassEnergy(const Img &l) // luma minus its 3x3 mean, edges clamped
        {
            double e = 0;
            for (int y = 0; y < l.h; ++y)
                for (int x = 0; x < l.w; ++x)
                {
                    double m = 0;
                    for (int dy = -1; dy <= 1; ++dy)
                        for (int dx = -1; dx <= 1; ++dx)
                            m += l.at(std::clamp(x + dx, 0, l.w - 1), std::clamp(y + dy, 0, l.h - 1), 0);
                    const double d = l.at(x, y, 0) - m / 9.0;
                    e += d * d;
                }
            return e;
        }

        // Transparent texels take their neighbours' colour, so a filter never pulls in grey or black from them.
        void dilateInto(Img &rgb, std::vector<uint8_t> known)
        {
            for (int pass = 0; pass < 6; ++pass)
            {
                std::vector<uint8_t> next = known;
                Img out = rgb;
                bool any = false;
                for (int y = 0; y < rgb.h; ++y)
                    for (int x = 0; x < rgb.w; ++x)
                    {
                        if (known[size_t(y) * rgb.w + x])
                            continue;
                        float sum[3] = {};
                        int n = 0;
                        const int nx[4] = {x - 1, x + 1, x, x}, ny[4] = {y, y, y - 1, y + 1};
                        for (int i = 0; i < 4; ++i)
                        {
                            if (nx[i] < 0 || ny[i] < 0 || nx[i] >= rgb.w || ny[i] >= rgb.h || !known[size_t(ny[i]) * rgb.w + nx[i]])
                                continue;
                            for (int k = 0; k < 3; ++k)
                                sum[k] += rgb.at(nx[i], ny[i], k);
                            ++n;
                        }
                        if (!n)
                            continue;
                        for (int k = 0; k < 3; ++k)
                            out.at(x, y, k) = sum[k] / float(n);
                        next[size_t(y) * rgb.w + x] = 1;
                        any = true;
                    }
                rgb = std::move(out);
                known = std::move(next);
                if (!any)
                    break;
            }
        }

        // ---- PNG files through raylib ----
        bool writeBytes(const fs::path &p, const void *data, size_t bytes)
        {
            fs::path tmp = p; // never through a narrow string: the folder's name may not fit the code page
            tmp += own() + L".tmp";
            std::error_code ec;
            {
                std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
                f.write(static_cast<const char *>(data), std::streamsize(bytes));
                f.flush();
                if (!f)
                    ec = std::make_error_code(std::errc::io_error);
            }
            if (!ec)
            {
                fs::remove(p, ec); // rename over an existing file is refused on some systems
                ec.clear();
                fs::rename(tmp, p, ec);
            }
            if (!ec)
                return true;
            fs::remove(tmp, ec);
            return false;
        }

        bool writePng(const fs::path &p, const uint8_t *px, int w, int h, int format)
        {
            const Image picture{const_cast<uint8_t *>(px), w, h, 1, format};
            int bytes = 0;
            unsigned char *png = ExportImageToMemory(picture, ".png", &bytes);
            const bool ok = png && bytes > 0 && writeBytes(p, png, size_t(bytes));
            MemFree(png);
            return ok;
        }

        // 8-bit RGB of a PNG file; false if missing or not the size given.
        bool readPngRgb(const fs::path &p, int w, int h, Img &out)
        {
            std::ifstream f(p, std::ios::binary);
            std::vector<unsigned char> file((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
            Image im = file.empty() ? Image{} : LoadImageFromMemory(".png", file.data(), int(file.size()));
            if (!im.data || im.width != w || im.height != h)
            {
                UnloadImage(im);
                return false;
            }
            ImageFormat(&im, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
            const uint8_t *px = static_cast<const uint8_t *>(im.data);
            out = Img(w, h, 3);
            for (int i = 0; i < w * h; ++i)
                for (int k = 0; k < 3; ++k)
                    out.d[size_t(i) * 3 + k] = px[size_t(i) * 4 + k];
            UnloadImage(im);
            return true;
        }

        std::string readLine(const fs::path &p)
        {
            std::ifstream f(p);
            std::string s;
            std::getline(f, s);
            if (!s.empty() && s.back() == '\r')
                s.pop_back();
            return s;
        }

        std::atomic<ULONGLONG> g_aiDeadline{0}; // tick count by which the whole AI step must be done (0: none yet)

        // The upscaler on the grey-flattened sheet, padded by kPad (edge copy); returns the 4x picture cropped of the pad.
        Run runModel(const Img &flat, const std::wstring &model, const fs::path &runDir, Img &big, std::string &why)
        {
            const int w = flat.w, h = flat.h, pw = w + 2 * kPad, ph = h + 2 * kPad;
            std::vector<uint8_t> in(size_t(pw) * ph * 3);
            for (int y = 0; y < ph; ++y)
                for (int x = 0; x < pw; ++x)
                    for (int k = 0; k < 3; ++k)
                        in[(size_t(y) * pw + x) * 3 + k] =
                            uint8_t(std::clamp(flat.at(std::clamp(x - kPad, 0, w - 1), std::clamp(y - kPad, 0, h - 1), k) + 0.5f, 0.0f, 255.0f));
            const fs::path inFile = runDir / L"in.png", outFile = runDir / L"out.png";
            std::error_code ec;
            fs::remove(outFile, ec);
            if (!writePng(inFile, in.data(), pw, ph, PIXELFORMAT_UNCOMPRESSED_R8G8B8))
                return why = "could not write the work folder (is the disk full?)", Run::Failed;
            const ULONGLONG now = GetTickCount64(), end = g_aiDeadline;
            if (end && now >= end)
                return why = "the AI step took too long", Run::TimedOut;
            unsigned sheetMs = kSheetTimeoutMs; // K1_HD_PICTURES_TIMEOUT_MS: tests only (a hung stand-in tool)
            if (const wchar_t *t = _wgetenv(L"K1_HD_PICTURES_TIMEOUT_MS"); t && *t)
                sheetMs = unsigned(std::max(1000L, _wtol(t)));
            const unsigned timeout = end ? unsigned(std::min<ULONGLONG>(sheetMs, end - now)) : sheetMs;
            const Run run = runTool(upscalerExe(), L"-i " + q(inFile) + L" -o " + q(outFile) + L" -n " + model + L" -s 4 -f png -m " + q(toolsDir() / "models"),
                                    runDir, timeout);
            if (run == Run::TimedOut)
                return why = "Real-ESRGAN did not finish in time", run;
            if (run != Run::Ok)
                return why = "Real-ESRGAN failed (it needs a Vulkan graphics driver)", run;
            Img full;
            if (!readPngRgb(outFile, pw * 4, ph * 4, full))
                return why = "Real-ESRGAN gave no picture of the expected size", Run::Failed;
            big = Img(w * 4, h * 4, 3);
            for (int y = 0; y < big.h; ++y)
                for (int x = 0; x < big.w; ++x)
                    for (int k = 0; k < 3; ++k)
                        big.at(x, y, k) = full.at(x + kPad * 4, y + kPad * 4, k);
            fs::remove(inFile, ec);
            fs::remove(outFile, ec);
            return Run::Ok;
        }

        struct SheetResult
        {
            bool made = false;       // a PNG was produced (limits met)
            bool failed = false;     // tool failure: the AI step falls back to plain (or the step fails)
            bool stopped = false;    // cancelled
            std::string why;         // fallback reason or failure cause
            double psnr = 0, mean = 0, maxd = 0, sharp = 0, hp = 0, edgeVsPlain = -1;
            std::vector<uint8_t> rgba; // 2x, straight alpha 0..128 as the renderer's dumps
            int w2 = 0, h2 = 0;
        };

        void quantise(Img &i)
        {
            for (float &v : i.d)
                v = std::floor(std::clamp(v, 0.0f, 255.0f) + 0.5f);
        }

        SheetResult makeSheet(const hd_disc::Texture &t, HdCategory, bool ai, const fs::path &runDir)
        {
            SheetResult r;
            const int w = t.width, h = t.height, w2 = w * 2, h2 = h * 2;
            std::vector<uint8_t> src;
            hd_disc::flattenRgba(t, src);
            // The network sees the picture composited onto grey (flat); the file gets straight colour back (below).
            Img flat(w, h, 3);
            for (int i = 0; i < w * h; ++i)
            {
                const float a = std::min(float(src[size_t(i) * 4 + 3]) / 128.0f, 1.0f);
                for (int k = 0; k < 3; ++k)
                    flat.d[size_t(i) * 3 + k] = float(src[size_t(i) * 4 + k]) * a + 128.0f * (1.0f - a);
            }
            Img out2; // 2x, composited onto grey like flat
            Img plain;
            if (!ai || g_diag)
            {
                plain = bicubicUp(flat, w2, h2); // bicubic 2x, then back-projection: the plain pack, and the diagnostic reference
                backProject(flat, plain, 2);
            }
            if (ai)
            {
                Img big;
                const Run run = runModel(flat, L"realesrgan-x4plus", runDir, big, r.why);
                if (run != Run::Ok)
                {
                    r.failed = true, r.stopped = run == Run::Stopped;
                    return r;
                }
                backProject(flat, big, 4);
                out2 = boxDown(big, 2);
            }
            else
                out2 = plain;
            quantise(out2);

            // ---- the file: alpha = the original's, each texel doubled (a smoothed alpha would not shrink back to the original: at
            // a cut-out edge the shrunk-back alpha would differ by up to 1/8 of the range, and the limits below could not hold).
            // Colour: opaque texels (alpha 128): the picture's colour. Alpha 50-99%: its colour with the grey taken out again.
            // Alpha under 50%: the original colour of the texel (never grey, never overwritten). Alpha 0: neighbours' colour. ----
            std::vector<uint8_t> a8(size_t(w2) * h2), known(size_t(w2) * h2);
            Img rgb(w2, h2, 3);
            for (int y = 0; y < h2; ++y)
                for (int x = 0; x < w2; ++x)
                {
                    const size_t i = size_t(y) * w2 + x, o = (size_t(y / 2) * w + x / 2) * 4;
                    const uint8_t q8 = uint8_t(std::min<int>(src[o + 3], 128));
                    a8[i] = q8;
                    known[i] = q8 > 0;
                    if (!q8)
                        continue;
                    const float af = float(q8) / 128.0f;
                    for (int k = 0; k < 3; ++k)
                        rgb.at(x, y, k) = q8 >= 128 ? out2.at(x, y, k)
                                        : af >= 0.5f ? std::clamp((out2.at(x, y, k) - 128.0f * (1.0f - af)) / af, 0.0f, 255.0f)
                                                     : float(src[o + k]);
                }
            dilateInto(rgb, known); // only alpha-0 texels are filled
            r.rgba.resize(size_t(w2) * h2 * 4);
            for (int i = 0; i < w2 * h2; ++i)
            {
                for (int k = 0; k < 3; ++k)
                    r.rgba[size_t(i) * 4 + k] = uint8_t(std::clamp(rgb.d[size_t(i) * 3 + k] + 0.5f, 0.0f, 255.0f));
                r.rgba[size_t(i) * 4 + 3] = a8[size_t(i)];
            }
            r.w2 = w2, r.h2 = h2;

            // ---- the limits, on the FINAL file as the renderer shows it: composited onto grey, shrunk 2x, against the original
            // composited the same way. mean / max: every texel where the original or any of its four enlarged texels has alpha > 0
            // (texels with alpha 0 on both sides are grey = grey and would only dilute the mean); PSNR: all texels. ----
            Img comp(w2, h2, 3);
            for (int i = 0; i < w2 * h2; ++i)
            {
                const float af = std::min(float(a8[size_t(i)]) / 128.0f, 1.0f);
                for (int k = 0; k < 3; ++k)
                    comp.d[size_t(i) * 3 + k] = float(r.rgba[size_t(i) * 4 + k]) * af + 128.0f * (1.0f - af);
            }
            const Img back = boxDown(comp, 2);
            double sum = 0, mx = 0, sqAll = 0;
            size_t n = 0, nAll = 0;
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                {
                    const bool visible = src[(size_t(y) * w + x) * 4 + 3] > 0 || a8[size_t(2 * y) * w2 + 2 * x] || a8[size_t(2 * y) * w2 + 2 * x + 1] ||
                                         a8[size_t(2 * y + 1) * w2 + 2 * x] || a8[size_t(2 * y + 1) * w2 + 2 * x + 1];
                    for (int k = 0; k < 3; ++k)
                    {
                        const double d = std::fabs(double(back.at(x, y, k)) - flat.at(x, y, k));
                        sqAll += d * d, ++nAll;
                        if (visible)
                            sum += d, mx = std::max(mx, d), ++n;
                    }
                }
            r.mean = n ? sum / double(n) : 0.0;
            r.maxd = mx;
            const double mse = nAll ? sqAll / double(nAll) : 0.0;
            r.psnr = mse > 0 ? 10.0 * std::log10(255.0 * 255.0 / mse) : 99.0;
            // Sharpness against a plain bicubic enlargement of the original (no back-projection).
            Img bic = bicubicUp(flat, w2, h2);
            quantise(bic);
            const double gb = meanOf(gradMag(lumaOf(bic)));
            const Img gOut = gradMag(lumaOf(comp));
            r.sharp = gb > 0 ? meanOf(gOut) / gb : 1.0;
            const double e0 = highPassEnergy(lumaOf(flat));
            r.hp = e0 > 0 ? std::sqrt(highPassEnergy(lumaOf(back)) / e0) : 1.0;
            // Diagnostic only, APPROXIMATE: the final 2x picture's edge strength against the plain reference BEFORE the final alpha/colour
            // reconstruction (the reference is the grey-composited bicubic back-projection), so even the plain pack can read slightly
            // above 0 at transparent edges. It is a relative indicator, not a baseline of zero. Printed as edge_vs_plain_approx_pre_alpha.
            if (g_diag && !plain.d.empty())
            {
                quantise(plain);
                const Img gPlain = gradMag(lumaOf(plain));
                double ed = 0;
                for (size_t i = 0; i < gOut.d.size(); ++i)
                    ed += std::fabs(double(gOut.d[i]) - gPlain.d[i]);
                r.edgeVsPlain = gOut.d.empty() ? 0.0 : ed / double(gOut.d.size());
            }

            std::string why;
            if (r.mean > kMaxMean) why += " mean change " + std::to_string(r.mean) + " > 4;";
            if (r.maxd > kMaxMax) why += " max change " + std::to_string(r.maxd) + " > 12;";
            if (r.psnr < kMinPsnr) why += " PSNR < 32;";
            if (r.sharp < kMinSharp || r.sharp > kMaxSharp) why += " sharpness outside 0.5-2.0;";
            if (r.hp < kMinHp) why += " grain lost (high-pass < 0.707);";
            if (!why.empty())
            {
                r.why = why; // rejected: no file, and the step fails (a pack is complete only with every sheet)
                return r;
            }
            r.made = true;
            return r;
        }

        // ---- the marker: recipe, method, then the files of the pack ----
        struct Marker
        {
            std::string recipe, method;
            std::vector<std::string> files;
        };
        bool readMarker(Marker &m)
        {
            std::ifstream f(markerFile());
            if (!f)
                return false;
            std::string line;
            std::getline(f, m.recipe);
            std::getline(f, m.method);
            while (std::getline(f, line))
            {
                if (!line.empty() && line.back() == '\r')
                    line.pop_back();
                if (!line.empty())
                    m.files.push_back(line);
            }
            for (std::string *s : {&m.recipe, &m.method})
                if (!s->empty() && s->back() == '\r')
                    s->pop_back();
            return true;
        }

        // A file name of the pack is exactly "<texture hash>-<palette hash>-<8 hex digits>.png" (lower-case hex, no leading zeros
        // in the hashes: the renderer's names) of a row of the allow-list. Anything else (a path, "..", a drive, a UNC name) is no
        // name of ours: it is never opened, measured or deleted. Returns the row, or -1.
        int allowedRow(const std::string &f)
        {
            const auto hex = [](const std::string &t, size_t lo, size_t hi)
            {
                if (t.empty() || t.size() < lo || t.size() > hi)
                    return false;
                return std::all_of(t.begin(), t.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
            };
            if (f.size() < 4 || f.compare(f.size() - 4, 4, ".png") != 0)
                return -1;
            const std::string stem = f.substr(0, f.size() - 4);
            const size_t d1 = stem.find('-'), d2 = d1 == std::string::npos ? d1 : stem.find('-', d1 + 1);
            if (d2 == std::string::npos || stem.find('-', d2 + 1) != std::string::npos)
                return -1;
            const std::string tex = stem.substr(0, d1), pal = stem.substr(d1 + 1, d2 - d1 - 1), tex0 = stem.substr(d2 + 1);
            if (!hex(tex, 1, 16) || !hex(pal, 1, 16) || !hex(tex0, 8, 8) || tex[0] == '0' || pal[0] == '0')
                return -1;
            const uint64_t th = std::strtoull(tex.c_str(), nullptr, 16), ph = std::strtoull(pal.c_str(), nullptr, 16);
            const uint32_t t0 = uint32_t(std::strtoul(tex0.c_str(), nullptr, 16));
            for (size_t i = 0; i < kHdPictureCount; ++i) // all three parts must be the row's: a name with other TEX0 bits is no name of ours
                if (kHdPictureList[i].texHash == th && kHdPictureList[i].paletteHash == ph && kHdPictureList[i].tex0 == t0)
                    return int(i);
            return -1;
        }

        // (4) A cheap integrity check of a finished picture, without decoding it: the PNG signature, an IHDR whose size is exactly
        // 2x the sheet's recorded size, a plausible file size, and the IEND chunk at the very end (a truncated file has none).
        bool pngComplete(const fs::path &p, int w2, int h2)
        {
            std::error_code ec;
            const uintmax_t bytes = fs::file_size(p, ec);
            if (ec || bytes < 128)
                return false;
            std::ifstream f(p, std::ios::binary);
            unsigned char head[33], tail[12];
            if (!f.read(reinterpret_cast<char *>(head), sizeof head))
                return false;
            f.seekg(-std::streamoff(sizeof tail), std::ios::end);
            if (!f.read(reinterpret_cast<char *>(tail), sizeof tail))
                return false;
            static const unsigned char sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
            static const unsigned char iend[12] = {0, 0, 0, 0, 'I', 'E', 'N', 'D', 0xAE, 0x42, 0x60, 0x82};
            const auto be32 = [&](int o) { return (uint32_t(head[o]) << 24) | (uint32_t(head[o + 1]) << 16) | (uint32_t(head[o + 2]) << 8) | head[o + 3]; };
            return std::memcmp(head, sig, 8) == 0 && be32(8) == 13 && std::memcmp(head + 12, "IHDR", 4) == 0 &&
                   be32(16) == uint32_t(w2) && be32(20) == uint32_t(h2) && std::memcmp(tail, iend, 12) == 0;
        }

        // (1) The work folders this code makes are exactly "work.<pid>.<tick>" (decimal digits); the one older layout is exactly
        // "work". Compared as native wide strings (never through a narrow one). Anything else is the user's and is never touched.
        bool isOurWorkDirName(const std::wstring &n)
        {
            if (n == L"work")
                return true;
            if (n.rfind(L"work.", 0) != 0)
                return false;
            const size_t dot = n.find(L'.', 5);
            if (dot == std::wstring::npos || dot == 5 || dot + 1 >= n.size())
                return false;
            const auto digits = [&](size_t lo, size_t hi)
            {
                for (size_t i = lo; i < hi; ++i)
                    if (n[i] < L'0' || n[i] > L'9')
                        return false;
                return true;
            };
            return digits(5, dot) && digits(dot + 1, n.size());
        }

        // (2) The pack lock: textures\SLUS-20098\.hd_pictures.lock. The game holds it (shared with other games) from before it checks
        // the pack until it exits; the builder takes it exclusively before it touches the marker or any picture. So a pack that
        // passed the game's check cannot change under it, and a builder never starts while a game uses the pack.
        fs::path packLockFile() { return hdPicturesDir() / ".hd_pictures.lock"; }
        Handle g_playLock;

        bool removedFile(const fs::path &p) // gone afterwards (an error is a failure; a missing file is fine)
        {
            std::error_code ec;
            fs::remove(p, ec);
            if (ec)
                return false;
            const bool there = fs::exists(p, ec);
            return !ec && !there; // an error of the existence query is no proof that it is gone
        }

        // Publication ownership: before the builder touches the old mark or pictures it writes this sentinel with a unique token (128
        // random bits made by the launcher per launch and handed over in K1_HD_PICTURES_JOB_TOKEN; a hand-run step makes its own), and
        // removes it again when it returns by itself. The launcher's watcher, after a forced kill, removes the done mark only if the
        // sentinel holds the token it launched, and only while it holds the exclusive pack lock. A sentinel that is still there while
        // nobody runs a builder is stale (its owner was killed): the pack counts as unchecked (hdPicturesBuiltMethod) until the next
        // step, which rewrites everything, so an unchecked mark never loads.
        fs::path sentinelFile() { return hdPicturesDir() / ".hd_pictures.publishing"; }
        std::string newToken()
        {
            std::random_device rd; // cryptographic on MSVC (rand_s)
            char buf[40];
            std::snprintf(buf, sizeof buf, "%08x%08x%08x%08x", rd(), rd(), rd(), rd());
            return buf;
        }
        bool writeSentinel(const std::string &token) // replaced atomically (temp, then MoveFileEx over it): never a moment without one
        {
            const fs::path tmp = sentinelFile().wstring() + own() + L".tmp";
            {
                std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
                f.write(token.data(), std::streamsize(token.size()));
                f.flush();
                f.close();
                if (f.fail())
                {
                    std::error_code ec;
                    fs::remove(tmp, ec); // the stream is closed now, so Windows can delete it
                    return false;
                }
            }
            if (MoveFileExW(tmp.c_str(), sentinelFile().c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
                return true;
            std::error_code ec;
            fs::remove(tmp, ec);
            return false;
        }
        // After the child is confirmed dead. False = indeterminate or failed: the mark may still be there although the step was killed
        // (the stale sentinel then keeps the pack invalid until the next step).
        bool cleanupAfterKill(const std::string &token)
        {
            if (const wchar_t *t = _wgetenv(L"K1_HD_TEST_WATCHER_DELAY_MS"); t && *t) // test hook: lets another holder take the lock first
                Sleep(DWORD(std::wcstoul(t, nullptr, 10)));
            Handle lock;
            for (int i = 0; i < 50 && !lock.ok(); ++i)
            {
                lock.reset(CreateFileW(packLockFile().c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
                if (!lock.ok())
                    Sleep(100);
            }
            if (!lock.ok())
                return false; // cannot tell what is there: failure, never success
            std::error_code ec;
            const bool has = fs::exists(sentinelFile(), ec);
            if (ec)
                return false;
            if (!has)
                return true; // the child never began changing the pack: the old pack stays
            std::string owner;
            {
                std::ifstream f(sentinelFile());
                if (!f || !std::getline(f, owner))
                    return false;
            }
            if (owner != token)
                return true; // an older run's leftover: not ours, left alone (it keeps the pack unchecked until the next step)
            if (!removedFile(markerFile()))
                return false;
            return removedFile(sentinelFile());
        }

        // ---- launcher job ----
        std::atomic<bool> g_killed{false}; // the launcher ended the step by force (Stop or time limit): the done mark must not survive it
        HANDLE g_childJob = nullptr; // the running step and everything it starts (owned by the watcher thread)
        std::atomic<bool> g_running{false}, g_failed{false}, g_jobTextures{false};
        std::atomic<double> g_progress{0.0};
        std::string g_message;
        fs::path g_iso;

        void setMessage(const std::string &m)
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            g_message = m;
        }

        // The child's lines: "progress <f> <text>" moves the bar; other lines that are not log lines are shown. Polls the pipe, so
        // it ends when the child does, and a step that runs far too long is killed (its job: the upscaler goes with it).
        void readLines(HANDLE pipe, HANDLE proc, HANDLE job)
        {
            std::string pending;
            char buf[512];
            ULONGLONG deadline = GetTickCount64() + kJobTimeoutMs;
            for (;;)
            {
                if (GetTickCount64() > deadline) // independent of the pipe: a child that never stops talking is killed too
                {
                    g_killed = true;
                    TerminateJobObject(job, 1);
                    setMessage("The HD pictures step took too long and was stopped.");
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

#include "hd_battle.inl"
    }

    bool hdUpscalerGet(std::atomic<bool> &stop, void (*tell)(const std::string &), std::string &why, fs::path &dir)
    {
        dir = toolsDir();
        return getUpscaler(why, stop, tell);
    }

    fs::path hdPicturesDir() { return exeDir() / "textures" / "SLUS-20098"; }
    bool hdPicturesModeValid(const std::string &m) { return m == "off" || m == "plain" || m == "ai"; }

    static std::string builtMethodImpl(bool ignoreSentinel)
    {
        std::error_code sec;
        if (!ignoreSentinel && (fs::exists(sentinelFile(), sec) || sec)) // a step is (or was killed) mid-way: the pack is unchecked
            return std::string();
        Marker m;
        if (!readMarker(m) || m.recipe != kRecipe || (m.method != "plain" && m.method != "ai") || m.files.size() != kHdPictureCount)
            return std::string();
        std::set<int> rows;
        for (const std::string &f : m.files)
        {
            const int row = allowedRow(f);
            if (row < 0 || !rows.insert(row).second)
                return std::string();
            if (!pngComplete(replacementsDir() / fs::path(f), int(kHdPictureList[row].width) * 2, int(kHdPictureList[row].height) * 2))
                return std::string();
        }
        return m.method;
    }
    std::string hdPicturesBuiltMethod() { return builtMethodImpl(false); }

    bool hdPicturesHoldForPlay(std::string &why)
    {
        if (g_playLock.ok())
            return true;
        std::error_code ec;
        const fs::path lockFile = packLockFile();
        Handle h(CreateFileW(lockFile.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
        if (!h.ok() && GetLastError() == ERROR_FILE_NOT_FOUND && fs::is_directory(hdPicturesDir(), ec)) // first use: make the lock file
            h.reset(CreateFileW(lockFile.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
        if (!h.ok())
        {
            why = GetLastError() == ERROR_SHARING_VIOLATION ? "the HD pictures are being made right now" : "the pack lock cannot be opened";
            return false;
        }
        g_playLock.reset(h.h);
        h.h = nullptr;
        return true;
    }
    void hdPicturesReleasePlay() { g_playLock.reset(); }

    int hdBattleBuild(const fs::path &iso) { return battleBuild(iso); }
    bool hdBattleBuilt() { return battleBuilt(); }
    bool hdPicturesJobIsTextures() { return g_jobTextures; }

    bool hdPicturesBuilt(const std::string &method) { return !method.empty() && hdPicturesBuiltMethod() == method; }

    int hdPicturesBuild(const fs::path &iso, const std::string &method)
    {
        if (method != "plain" && method != "ai")
            return fail("HD Pictures: the method must be plain or ai.");
        bool ai = method == "ai";
        std::string used = method; // becomes "plain" when the AI tool cannot be installed or run (said plainly below)
        std::error_code ec;
        g_diag = _wgetenv(L"K1_HD_PICTURES_DIAG") != nullptr;
        SetConsoleCtrlHandler(onConsoleEnd, TRUE);
        SetTraceLogLevel(LOG_WARNING); // raylib narrates every picture otherwise
        // One maker at a time per install, and none while a game has the pack open: the exclusive pack lock (see packLockFile).
        // Nothing (no marker, no picture) has been touched yet when it is refused.
        fs::create_directories(hdPicturesDir(), ec);
        Handle lock(CreateFileW(packLockFile().c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
        if (!lock.ok())
            return fail("The HD pictures cannot be made now: the game (or another HD pictures step) is using the pack, or the textures folder cannot be written. Close the game and run the step again; nothing was changed.");
        fs::create_directories(replacementsDir(), ec);
        if (ec || !fs::is_directory(replacementsDir()))
            return fail("Could not write into the textures folder.");
        progress(0.01, "Finding the pictures on the disc");
        std::vector<hd_disc::Texture> textures;
        hd_disc::Summary summary;
        std::string error;
        hd_disc::Options opt;
        if (!hd_disc::scanDisc(iso, opt, textures, summary, error))
            return fail("Could not read the pictures from the disc image (is it the right disc?): " + error);
        struct Job
        {
            const hd_disc::Texture *tex;
            HdCategory cat;
            std::string file;
        };
        std::vector<Job> jobs;
        for (const HdPictureEntry &e : kHdPictureList)
        {
            const hd_disc::Texture *found = nullptr;
            for (const hd_disc::Texture &t : textures)
                if (t.texHash == e.texHash && t.paletteHash == e.paletteHash && !t.name.empty() && !t.indices.empty() &&
                    allowedRow(t.name + ".png") == int(&e - kHdPictureList) && t.width == e.width && t.height == e.height)
                {
                    found = &t;
                    break;
                }
            if (!found)
                return fail("A picture the pack needs is not on this disc image (is it the US disc?).");
            if (allowedRow(found->name + ".png") < 0)
                return fail("A picture of this disc has a name the pack does not accept.");
            jobs.push_back({found, e.category, found->name + ".png"});
        }
        if (const wchar_t *t = _wgetenv(L"K1_HD_PICTURES_TEST_HOLD_AFTER_SCAN_MS"); t && *t) // test hook: lets a kill land during the scan phase
            Sleep(DWORD(std::wcstoul(t, nullptr, 10)));
        if (g_stop) // cancelled during the scan: the old pack is still whole and stays
            return fail("Stopped.");
        std::string token;
        if (const wchar_t *t = _wgetenv(L"K1_HD_PICTURES_JOB_TOKEN"); t && *t)
            for (const wchar_t *c = t; *c; ++c)
                token += char(*c < 128 ? *c : '?');
        else
            token = "manual-" + newToken();
        _putenv_s("K1_HD_PICTURES_JOB_TOKEN", ""); // not inherited by the upscaler
        if (!writeSentinel(token))
            return fail("Could not write into the textures folder.");
        // The sentinel stays on EVERY failure path (the pack is then unchecked and never loads until the next step) and is removed
        // only at the very end of a fully successful step, checked.
        // The old pack goes first, in this order: (1) the done mark (checked: without it the game never loads the folder),
        // (2) the pack's own files, exactly the allow-listed names (an earlier mark's names count only when they are allow-listed).
        std::set<std::string> oldFiles;
        for (const Job &j : jobs)
            oldFiles.insert(j.file);
        if (Marker old; readMarker(old))
            for (const std::string &f : old.files)
                if (allowedRow(f) >= 0)
                    oldFiles.insert(f);
        if (!removedFile(markerFile()))
            return fail("Could not remove the old done mark from the textures folder: close the game and try again.");
        for (const std::string &f : oldFiles)
            if (!removedFile(replacementsDir() / fs::path(f)))
                return fail("Could not replace the old HD pictures: close the game and try again.");
        if (ai)
        {
            progress(0.02, "Getting the AI upscaler");
            std::string why;
            if (!getUpscaler(why, g_stop, &say))
            {
                if (g_stop)
                    return fail("Stopped.");
                std::printf("The AI upscaler is not available (%s). Making the plain pictures instead.\n",
                            why.empty() ? "no reason given" : why.c_str());
                ai = false, used = "plain";
            }
        }
        // The tool's working folder: new, empty and ours (never the unpacked tool folder, never one that existed before).
        const fs::path base = hdPicturesDir();
        for (fs::directory_iterator it(base, ec), end; !ec && it != end; it.increment(ec)) // leftovers of runs that were killed
        {
            if (isOurWorkDirName(it->path().filename().native()) && !isReparsePoint(it->path()) && it->is_directory(ec))
                fs::remove_all(it->path(), ec);
        }
        ec.clear();
        const fs::path runDir = base / (L"work" + own() + L"." + std::to_wstring(GetTickCount64()));
        struct Cleanup
        {
            fs::path p;
            ~Cleanup() { std::error_code e; fs::remove_all(p, e); }
        } cleanup; // armed below, only for a folder this run created
        const bool created = fs::create_directory(runDir, ec);
        if (ec || !created)
            return fail("Could not create a private work folder in the textures folder.");
        cleanup.p = runDir;
        if (isReparsePoint(runDir))
            return fail("Could not create a private work folder in the textures folder.");
        g_aiDeadline = ai ? GetTickCount64() + kAiStepTimeoutMs : 0;
        std::vector<std::string> written;
        int failures = 0;
        for (size_t i = 0; i < jobs.size(); ++i)
        {
            const Job &j = jobs[i];
            progress(0.03 + 0.96 * double(i) / double(jobs.size()),
                     "Making pictures: " + std::to_string(i) + " of " + std::to_string(jobs.size()));
            SheetResult r = makeSheet(*j.tex, j.cat, ai, runDir);
            if (r.stopped || g_stop)
                return fail("Stopped.");
            if (r.failed && ai)
            {
                // The upscaler would not run or did not finish (no Vulkan graphics driver, a damaged tool, a hang): the whole pack
                // is made plain instead, from the first picture, so the pack is never half AI and half plain. Sheets already
                // written by the AI go first (and if one cannot be removed the step fails, never a mixed pack).
                std::printf("The AI upscaler could not run (%s). Making the plain pictures instead.\n", r.why.c_str());
                for (const std::string &f : written)
                    if (!removedFile(replacementsDir() / fs::path(f)))
                        return fail("Could not remove the AI pictures made so far: close the game and try again.");
                ai = false, used = "plain";
                g_aiDeadline = 0;
                written.clear(), failures = 0;
                i = size_t(-1); // the loop's ++i starts again at picture 0
                continue;
            }
            if (r.failed)
            {
                std::printf("[hd-pictures] %s (%s): FAILED: %s\n", j.tex->name.c_str(), hdCategoryName(j.cat), r.why.c_str());
                ++failures;
                continue;
            }
            char edge[40] = "n/a";
            if (r.edgeVsPlain >= 0)
                std::snprintf(edge, sizeof edge, "%.3f", r.edgeVsPlain);
            std::printf("[hd-pictures] %s %s method=%s %dx%d psnr=%.1f mean=%.3f max=%.1f sharp=%.2f hp=%.3f edge_vs_plain_approx_pre_alpha=%s -> %s%s\n",
                        j.tex->name.c_str(), hdCategoryName(j.cat), used.c_str(), j.tex->width, j.tex->height, r.psnr, r.mean, r.maxd,
                        r.sharp, r.hp, edge, r.made ? "written" : "REJECTED (limits)", r.made ? "" : r.why.c_str());
            std::fflush(stdout);
            if (!r.made)
            {
                ++failures; // a rejected sheet is a failed sheet: the pack is complete only with every sheet
                continue;
            }
            if (!writePng(replacementsDir() / fs::path(j.file), r.rgba.data(), r.w2, r.h2, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8))
            {
                std::printf("[hd-pictures] %s: could not write the file (is the disk full?)\n", j.tex->name.c_str());
                ++failures;
                continue;
            }
            written.push_back(j.file);
        }
        if (failures || written.size() != jobs.size())
        {
            std::printf("%d of %zu pictures could not be made; no pack is marked finished. Run the step again to retry.\n",
                        failures ? failures : int(jobs.size() - written.size()), jobs.size());
            return 1;
        }
        std::ostringstream m;
        m << kRecipe << "\n" << used << "\n";
        for (const std::string &f : written)
            m << f << "\n";
        const std::string text = m.str();
        if (g_stop)
            return fail("Stopped.");
        if (!writeBytes(markerFile(), text.data(), text.size()))
            return fail("Could not write the done mark: run the step again.");
        if (const wchar_t *t = _wgetenv(L"K1_HD_PICTURES_TEST_CANCEL_AT_PUBLISH"); t && *t == L'1')
            g_stop = true; // test hook: a cancel that arrives during publication
        if (const wchar_t *t = _wgetenv(L"K1_HD_PICTURES_TEST_HOLD_AT_PUBLISH_MS"); t && *t) // test hook: lets a kill land after the mark
            Sleep(DWORD(std::wcstoul(t, nullptr, 10)));
        const std::string noMark = "The done mark could not be removed (the pack may count as finished although the step failed): close the game and run the step again.";
        if (g_stop) // cancelled while publishing: the mark must not stay (the pack is then not complete)
            return removedFile(markerFile()) ? fail("Stopped.") : fail("Stopped. " + noMark);
        if (builtMethodImpl(true) != used) // the builder's own sentinel is still there (removed on return)
            return removedFile(markerFile()) ? fail("The finished pack did not pass its own check: run the step again.")
                                             : fail("The finished pack did not pass its own check. " + noMark);
        if (g_stop) // last look before reporting success
            return removedFile(markerFile()) ? fail("Stopped.") : fail("Stopped. " + noMark);
        if (!removedFile(sentinelFile()))
            return fail("The pictures were made but the step could not finish (the progress mark could not be removed): close the game and run the step again.");
        progress(1.0, "Done: " + std::to_string(written.size()) + " pictures" + (used != method ? " (plain: the AI upscaler was not available)" : ""));
        return 0;
    }

    void hdPicturesSetIso(const fs::path &iso) { g_iso = fs::absolute(iso); }

    void hdPicturesJobStart(const std::string &method)
    {
        if (g_running)
            return;
        g_jobTextures = method == "textures"; // before any failure below: its message belongs to that row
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
                setMessage("Could not start the HD pictures step.");
                return;
            }
            self.resize(self.size() * 2);
        }
        const std::wstring cmdMethod = method == "plain" ? L"plain" : L"ai";
        const bool textures = method == "textures";
        const std::wstring step = textures ? std::wstring(L"--build-hd-textures") : L"--build-hd-pictures --hd-pictures " + cmdMethod;
        const std::wstring cmd = L"\"" + self + L"\" " + step + L" --iso " + q(g_iso);
        SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
        HANDLE readRaw = nullptr, writeRaw = nullptr;
        const auto failed = [](const char *why)
        {
            g_failed = true;
            setMessage(why);
        };
        if (!CreatePipe(&readRaw, &writeRaw, &sa, 0))
            return failed("Could not start the HD pictures step.");
        Handle read(readRaw), write(writeRaw), job;
        SetHandleInformation(read, HANDLE_FLAG_INHERIT, 0);
        PROCESS_INFORMATION pi{};
        // Only the pipe's write end is inherited (and goes to the child's stdout/stderr); the child's own child gets even less.
        const std::string token = newToken(); // this launch's own; the child writes it into the sentinel
        _putenv_s("K1_HD_PICTURES_JOB_TOKEN", token.c_str());
        const bool spawned = spawnSuspended(cmd, exeDir(), CREATE_NO_WINDOW, nullptr, write, write, pi);
        _putenv_s("K1_HD_PICTURES_JOB_TOKEN", "");
        if (!spawned)
            return failed("Could not start the HD pictures step.");
        write.reset();
        Handle process(pi.hProcess), thread(pi.hThread);
        // In a job before it runs: whatever it starts is in the job from birth, so Stop cannot miss the upscaler.
        if (!jobOwn(job, process) || ResumeThread(thread) == DWORD(-1))
        {
            TerminateProcess(process, 1); // still suspended: it never ran
            return failed("Could not start the HD pictures step.");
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
        std::thread([hRead, hProc, hJob, token]
                    {
            readLines(hRead, hProc, hJob);
            bool dead = WaitForSingleObject(hProc, 10000) == WAIT_OBJECT_0;
            if (!dead) // the pipe closed but the step lingers
            {
                g_killed = true;
                TerminateJobObject(hJob, 1);
                dead = WaitForSingleObject(hProc, 5000) == WAIT_OBJECT_0;
            }
            DWORD code = 1;
            if (dead)
                GetExitCodeProcess(hProc, &code);
            bool markFailed = false;
            if (!dead) // never assume it is gone: no cleanup under a possibly running builder
            {
                markFailed = true;
                setMessage("The HD pictures step could not be stopped: close the program and run the step again.");
            }
            else if (g_killed && code != 0) // forced end: a mark this child published just before the kill is not a finished, checked pack
            {
                markFailed = !cleanupAfterKill(token);
                if (markFailed)
                    setMessage("The step was stopped but the done mark could not be checked or removed: the pack is not used until the step is run again.");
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

    void hdPicturesJobStop()
    {
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            if (g_childJob)
            {
                g_killed = true;
                TerminateJobObject(g_childJob, 1); // the step and the upscaler (the watcher then removes the done mark)
            }
        }
        for (int i = 0; i < 1000 && g_running; ++i) // the watcher sees the end within a poll; never wait forever
            Sleep(10);
    }

    bool hdPicturesJobRunning() { return g_running; }
    bool hdPicturesJobFailed() { return g_failed; }
    double hdPicturesJobProgress() { return g_progress; }
    std::string hdPicturesJobMessage()
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        return g_message;
    }
}
