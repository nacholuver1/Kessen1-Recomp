// HD Movies in game (see hd_movies.h): the movie's sharpened MP4 is decoded ahead on a thread, and each presented frame is checked against
// what the game shows before the sharpened one is drawn over it. After Kessen II's app/ai_movies_play.cpp (our own code), with the K1
// differences: the movies are 640x480 (not 640x352 in a 640x448 frame), a frame's number comes from its PTS (a few movies have gaps in
// their picture numbers: the runtime counts in 3000-tick steps from the first picture, so does this), and nothing here runs unless
// main activated it (hd_movies on and a complete pack held under the pack lock).
//   Which movie: the LBN of the game's last sceCdStStart (fork CD.cpp) names movies\hd\<lbn>.mp4 (the first sector of the PSS on the disc).
//   Which frame: the number of the last picture the MPEG HLE handed the game (fork MPEG.cpp, from its PTS), and the frames a few either
//   side of it, compared on a 48 x 27 grid of brightness inside the movie's area; the closest one under the threshold is drawn, else
//   nothing (the original stays). The game's sound and timing are untouched.
#include "hd_movies.h"
#include "settings.h"

#include "raylib.h"

extern "C"
{
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/imgutils.h>
#include <libavutil/mathematics.h>
#include <libswscale/swscale.h>
}

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <cmath>
#include <cstdio>
#include <string>
#include <cstdlib>
#include <deque>
#include <iostream>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

uint32_t ps2CdStreamStartLbn();  // fork, CD.cpp
uint64_t ps2MpegLastPicture();   // fork, MPEG.cpp: (stream generation << 32) | picture number
bool ps2PresentedFrame(const uint8_t **rgba, uint32_t *w, uint32_t *h, float *src4, float *dst4); // fork, ps2_runtime.cpp
uint32_t ps2MpegPictureHeight(); // fork, MPEG.cpp: height of the last picture handed to the game

namespace kessen2
{
    namespace
    {
        constexpr int kGridW = 48, kGridH = 27;
        constexpr int kBehind = 4, kAhead = 6;   // frames kept either side of the game's picture
        // Mean brightness difference (0-255) of the grid cells still taken as the same frame. Dark, noisy scenes sit near 10-16 (the
        // sharpener smooths MPEG noise a little); a different shot is far above.
        constexpr double kMatchLimit = 12.0; // the absolute floor, on the fade-invariant (gain+offset fitted) grid difference
        constexpr double kPick = 1.0;        // another candidate must beat the number's own by this much to be drawn instead
        // While a movie keeps matching, a looser limit, so the picture does not flip between sharpened and original on a hard frame (a
        // flash, heavy noise); a cut to a different shot still lands far above it.
        constexpr float kFrameW = 640.0f; // the game's display frame is 640 wide at 1x (its height is read from the presented frame)

        // The part of a movie picture a comparison covers, in 0..1 of the picture.
        struct Region
        {
            float x0 = 0.0f, y0 = 0.0f, w = 1.0f, h = 1.0f;
            bool whole() const { return x0 == 0.0f && y0 == 0.0f && w == 1.0f && h == 1.0f; }
        };

        struct Frame
        {
            uint32_t number = 0;
            int w = 0, h = 0;
            std::vector<uint8_t> rgba;
            std::vector<uint8_t> grid; // kGridW x kGridH brightness of the whole picture
        };

        // Mean brightness of each grid cell (6 x 6 samples spread over the cell), so noise, sharpening and scaling matter little.
        void sampleGrid(const uint8_t *rgba, int w, int h, float x0, float y0, float rw, float rh, uint8_t *out)
        {
            const float cw = rw / kGridW, ch = rh / kGridH;
            for (int gy = 0; gy < kGridH; ++gy)
                for (int gx = 0; gx < kGridW; ++gx)
                {
                    int sum = 0;
                    for (int sy = 0; sy < 6; ++sy)
                        for (int sx = 0; sx < 6; ++sx)
                        {
                            const int x = std::clamp(int(x0 + (gx + (sx + 0.5f) / 6.0f) * cw), 0, w - 1);
                            const int y = std::clamp(int(y0 + (gy + (sy + 0.5f) / 6.0f) * ch), 0, h - 1);
                            const uint8_t *p = rgba + (size_t(y) * w + x) * 4;
                            sum += (p[0] * 77 + p[1] * 150 + p[2] * 29) >> 8;
                        }
                    out[gy * kGridW + gx] = uint8_t(sum / 36);
                }
        }

        // Fade-invariant comparison: the game's own fades change brightness, so the presented grid b is fitted against the candidate's grid a
        // by gain and offset (least squares, gain kept in 0.1..2) and the mean absolute residual is the diff. Raw = plain mean difference.
        struct Fit
        {
            double raw = 0.0, norm = 0.0, gain = 1.0, ma = 0.0, mb = 0.0; // ma, mb: mean brightness of the sharp grid and of the game's grid
        };
        Fit fitGrids(const uint8_t *a, const uint8_t *b)
        {
            constexpr int n = kGridW * kGridH;
            double sa = 0, sb = 0, saa = 0, sab = 0, raw = 0;
            for (int i = 0; i < n; ++i)
            {
                sa += a[i], sb += b[i], saa += double(a[i]) * a[i], sab += double(a[i]) * b[i];
                raw += std::abs(int(a[i]) - int(b[i]));
            }
            const double ma = sa / n, mb = sb / n, va = saa / n - ma * ma, cov = sab / n - ma * mb;
            Fit f;
            f.raw = raw / n;
            f.ma = ma, f.mb = mb;
            f.gain = va > 1e-6 ? std::clamp(cov / va, 0.1, 2.0) : 1.0;
            const double off = mb - f.gain * ma;
            double r = 0;
            for (int i = 0; i < n; ++i)
                r += std::abs(f.gain * a[i] + off - b[i]);
            f.norm = r / n;
            return f;
        }

        class Decoder
        {
        public:
            explicit Decoder(const std::string &path) : m_path(path) { m_thread = std::thread([this] { run(); }); }
            ~Decoder()
            {
                {
                    std::lock_guard<std::mutex> lock(m_mu);
                    m_quit = true;
                }
                m_cv.notify_all();
                m_thread.join();
            }
            int width() const { return m_w.load(); }
            int height() const { return m_h.load(); }
            bool failed() const { return m_failed.load(); }
            uint32_t count() const { return m_decoded.load(); }
            // Diagnostics: the numbers of the kept frames.
            void range(uint32_t &lo, uint32_t &hi, size_t &n)
            {
                std::lock_guard<std::mutex> lock(m_mu);
                n = m_frames.size();
                lo = n ? m_frames.front()->number : 0;
                hi = n ? m_frames.back()->number : 0;
            }

            // The game is at picture `wanted`: frames before wanted - kBehind go, decoding runs to wanted + kAhead.
            void want(uint32_t wanted)
            {
                {
                    std::lock_guard<std::mutex> lock(m_mu);
                    m_wanted = wanted;
                    while (!m_frames.empty() && m_frames.front()->number + kBehind < wanted)
                        m_frames.pop_front();
                }
                m_cv.notify_all();
            }

            // The kept frame with exactly this picture number, or null (not decoded yet, or already dropped).
            std::shared_ptr<Frame> get(uint32_t number)
            {
                std::lock_guard<std::mutex> lock(m_mu);
                for (const auto &f : m_frames)
                    if (f->number == number)
                        return f;
                return nullptr;
            }

            // The frame's grid over `region` of the movie picture against the game's grid.
            static Fit gridFit(const Frame &f, const Region &region, const uint8_t *grid)
            {
                uint8_t own[kGridW * kGridH];
                const uint8_t *g = f.grid.data();
                if (!region.whole())
                {
                    sampleGrid(f.rgba.data(), f.w, f.h, region.x0 * f.w, region.y0 * f.h, region.w * f.w, region.h * f.h, own);
                    g = own;
                }
                return fitGrids(g, grid);
            }

        private:
            void run()
            {
                AVFormatContext *fmt = nullptr;
                AVCodecContext *ctx = nullptr;
                SwsContext *sws = nullptr;
                AVPacket *pkt = av_packet_alloc();
                AVFrame *frm = av_frame_alloc();
                int stream = -1;
                bool ok = avformat_open_input(&fmt, m_path.c_str(), nullptr, nullptr) == 0 &&
                          avformat_find_stream_info(fmt, nullptr) >= 0 &&
                          (stream = av_find_best_stream(fmt, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0)) >= 0;
                AVRational tb{1, 90000};
                if (ok)
                {
                    tb = fmt->streams[stream]->time_base;
                    const AVCodecParameters *par = fmt->streams[stream]->codecpar;
                    const AVCodec *codec = avcodec_find_decoder(par->codec_id);
                    ctx = codec ? avcodec_alloc_context3(codec) : nullptr;
                    ok = ctx && avcodec_parameters_to_context(ctx, par) >= 0;
                    if (ok)
                    {
                        ctx->thread_count = 2;
                        ok = avcodec_open2(ctx, codec, nullptr) == 0;
                    }
                }
                uint32_t decoded = 0;
                int64_t firstPts = -1;
                uint32_t lastNumber = 0;
                auto take = [&]() -> bool
                {
                    while (avcodec_receive_frame(ctx, frm) == 0)
                    {
                        const int w = frm->width, h = frm->height;
                        sws = sws_getCachedContext(sws, w, h, AVPixelFormat(frm->format), w, h, AV_PIX_FMT_RGBA, SWS_POINT, nullptr, nullptr,
                                                   nullptr);
                        auto f = std::make_shared<Frame>();
                        // The picture number the runtime uses: 3000 ticks of the 90 kHz clock per picture, from the first picture. A gap
                        // in the movie's own timestamps (two ticks long) is a missing number here too.
                        int64_t ts = frm->best_effort_timestamp;
                        if (ts == AV_NOPTS_VALUE)
                            ts = frm->pts;
                        const int64_t p90 = ts == AV_NOPTS_VALUE ? -1 : av_rescale_q(ts, tb, AVRational{1, 90000});
                        if (p90 >= 0 && firstPts < 0)
                            firstPts = p90;
                        f->number = p90 >= 0 && firstPts >= 0 && p90 >= firstPts ? uint32_t((p90 - firstPts + 1500) / 3000)
                                                                                   : (decoded ? lastNumber + 1 : 0);
                        lastNumber = f->number;
                        ++decoded;
                        f->w = w;
                        f->h = h;
                        f->rgba.resize(size_t(w) * h * 4);
                        uint8_t *dst[1] = {f->rgba.data()};
                        const int stride[1] = {w * 4};
                        if (!sws || sws_scale(sws, frm->data, frm->linesize, 0, h, dst, stride) != h)
                            return false;
                        f->grid.resize(kGridW * kGridH);
                        sampleGrid(f->rgba.data(), w, h, 0.0f, 0.0f, float(w), float(h), f->grid.data());
                        m_w = w;
                        m_h = h;
                        m_decoded = decoded;
                        std::unique_lock<std::mutex> lock(m_mu);
                        m_cv.wait(lock, [&] { return m_quit || f->number <= m_wanted + kAhead; });
                        if (m_quit)
                            return false;
                        if (f->number + kBehind >= m_wanted)
                            m_frames.push_back(std::move(f));
                    }
                    return true;
                };
                while (ok)
                {
                    const int r = av_read_frame(fmt, pkt);
                    if (r < 0)
                    {
                        avcodec_send_packet(ctx, nullptr);
                        take();
                        break;
                    }
                    if (pkt->stream_index == stream && avcodec_send_packet(ctx, pkt) >= 0 && !take())
                        ok = false;
                    av_packet_unref(pkt);
                }
                if (decoded == 0)
                    m_failed = true;
                sws_freeContext(sws);
                av_frame_free(&frm);
                av_packet_free(&pkt);
                avcodec_free_context(&ctx);
                avformat_close_input(&fmt);
            }

            std::string m_path;
            std::thread m_thread;
            std::mutex m_mu;
            std::condition_variable m_cv;
            std::deque<std::shared_ptr<Frame>> m_frames;
            uint32_t m_wanted = 0;
            bool m_quit = false;
            std::atomic<int> m_w{0}, m_h{0};
            std::atomic<bool> m_failed{false};
            std::atomic<uint32_t> m_decoded{0};
        };

        std::unique_ptr<Decoder> g_dec;
        uint32_t g_lbn = 0;
        uint64_t g_generation = ~0ull;
        int g_idle = 0;
        Texture2D g_tex{};
        uint32_t g_texNumber = UINT32_MAX;
        uint64_t g_drawn = 0, g_missed = 0, g_missNoFrame = 0, g_missNoDecoded = 0, g_missOver = 0, g_drawnFill = 0;
        int g_hyp = -1; // the geometry reading chosen for this movie (-1: not yet)
        uint64_t g_present = 0, g_drawnOffset = 0;
        double g_worst = 0.0, g_overSum = 0.0;
        int g_sinceDrawn = 1000; // presents since the last sharpened frame
        double g_dimGain = 1.0;  // brightness of the sharp frame while a game fade is on (1 = as decoded)
        bool g_geometryLogged = false;
        double g_csvMa = -1.0, g_csvMb = -1.0; // test log: mean brightness of the sharp grid / the game's grid of the present being logged

        // Per-present log for the sync test: K1_HD_MOVIES_CSV=<file> (off otherwise). Columns: present index in the movie, the game's picture
        // number, the sharpened frame drawn (-1: original shown), grid diff to that frame, to N-1, to N+1 (-1: n/a).
        FILE *g_csv = nullptr;
        bool csvOn()
        {
            static const bool on = std::getenv("K1_HD_MOVIES_CSV") != nullptr;
            return on;
        }
        void csvRow(uint32_t number, int drawn, double dN, double dPrev, double dNext, double rawN = -1.0, int offset = 0)
        {
            if (!csvOn())
                return;
            if (!g_csv)
            {
                g_csv = std::fopen(std::getenv("K1_HD_MOVIES_CSV"), "a");
                if (!g_csv)
                    return;
                std::fprintf(g_csv, "lbn,present,picture,drawn_index,diff_N,diff_prev,diff_next,raw_diff_N,chosen_offset,tint,sharp_mean,game_mean\n");
            }
            std::fprintf(g_csv, "%u,%llu,%u,%d,%.2f,%.2f,%.2f,%.2f,%d,%.3f,%.2f,%.2f\n", g_lbn, static_cast<unsigned long long>(g_present - 1), number, drawn, dN, dPrev, dNext, rawN, offset, g_dimGain, g_csvMa, g_csvMb);
            std::fflush(g_csv);
        }

        void closeMovie()
        {
            if (!g_dec)
                return;
            std::cout << "[hd-movies] " << g_lbn << ".mp4 ended: " << g_drawn << " of " << (g_drawn + g_missed)
                      << " presented frames drawn sharpened (" << g_dec->count() << " decoded, " << g_drawnOffset << " drawn from the neighbouring picture, " << g_drawnFill << " as fill-the-frame, worst match taken "
                      << g_worst << "; missed: " << g_missNoFrame << " with no presented frame from the runtime, " << g_missNoDecoded << " with no decoded frame of that number, " << g_missOver << " vetoed by the grid, mean "
                      << (g_missOver ? g_overSum / g_missOver : 0.0) << ")" << std::endl;
            g_dec.reset();
            g_drawn = g_missed = g_missNoFrame = g_missNoDecoded = g_missOver = g_drawnFill = 0;
            g_hyp = -1;
            g_present = 0;
            g_drawnOffset = 0;
            g_worst = g_overSum = 0.0;
            g_sinceDrawn = 1000;
            g_texNumber = UINT32_MAX;
            g_geometryLogged = false;
        }

        // Where the movie sits in the presented frame (frame pixels): rows my0 .. my0 + movieH (they may reach past the frame, then the
        // frame shows the middle of the movie), and the part of it inside the frame, as a region of the movie picture.
        struct Placement
        {
            float my0 = 0.0f, movieH = 0.0f, vy0 = 0.0f, vy1 = 0.0f;
            Region region;
        };
        Placement place(float my0, float movieH, float fh)
        {
            Placement p;
            p.my0 = my0;
            p.movieH = movieH;
            p.vy0 = std::max(my0, 0.0f);
            p.vy1 = std::min(my0 + movieH, fh);
            p.region.y0 = (p.vy0 - my0) / movieH;
            p.region.h = (p.vy1 - p.vy0) / movieH;
            if (p.region.y0 < 0.0005f && p.region.h > 0.9995f)
                p.region = Region{};
            return p;
        }

        // K1_HD_MOVIES_DUMP_DIR: every 60th present, the movie area of the presented frame and the sharpened frame drawn over it, both
        // scaled to 640 wide, as PNG (for looking at sync and sharpness when window screenshots come out black).
        void dumpPair(const char *dir, const uint8_t *rgba, int fw, int fh, const Placement &pl, const Frame &f)
        {
            const int h0 = std::clamp(int(pl.vy0), 0, fh - 1), h1 = std::clamp(int(pl.vy1), h0 + 1, fh);
            Image game{const_cast<uint8_t *>(rgba), fw, fh, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
            Image a = ImageFromImage(game, Rectangle{0.0f, float(h0), float(fw), float(h1 - h0)});
            Image sharp{const_cast<uint8_t *>(f.rgba.data()), f.w, f.h, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
            Image b = ImageFromImage(sharp, Rectangle{float(pl.region.x0 * f.w), float(pl.region.y0 * f.h), float(pl.region.w * f.w), float(pl.region.h * f.h)});
            const int ow = 640, oh = std::max(1, (h1 - h0) * 640 / fw);
            ImageResize(&a, ow, oh);
            ImageResize(&b, ow, oh);
            const std::string base = std::string(dir) + "/" + std::to_string(g_lbn) + "_" + std::to_string(g_present - 1);
            ExportImage(a, (base + "_game.png").c_str());
            ExportImage(b, (base + "_sharp.png").c_str());
            UnloadImage(a);
            UnloadImage(b);
        }
    }

    void hdMoviesDraw(bool movieOn)
    {
        if (!hdMoviesActive()) // hd_movies off (or no complete pack): nothing here runs
            return;
        const uint64_t pic = ps2MpegLastPicture();
        const uint64_t generation = pic >> 32;
        const uint32_t number = uint32_t(pic);
        if (!movieOn)
        {
            if (g_dec && ++g_idle > 30)
                closeMovie();
            return;
        }
        g_idle = 0;
        if (generation != g_generation)
        {
            closeMovie();
            g_generation = generation;
            g_lbn = ps2CdStreamStartLbn();
            const std::filesystem::path p = hdMoviesDir() / (std::to_string(g_lbn) + ".mp4");
            std::error_code ec;
            if (std::filesystem::is_regular_file(p, ec)) // the pack was checked whole at start and is locked against changes
            {
                const auto u8 = p.u8string();
                g_dec = std::make_unique<Decoder>(std::string(reinterpret_cast<const char *>(u8.c_str())));
                std::cout << "[hd-movies] " << g_lbn << ".mp4 opened" << std::endl;
            }
            else
                std::cout << "[hd-movies] no sharpened copy for the movie at sector " << g_lbn << ": the original is shown" << std::endl;
        }
        if (!g_dec || g_dec->failed())
            return;
        g_dec->want(number);
        ++g_present; // presents of this movie so far (the CSV and the dumps count from 0)
        if (g_sinceDrawn < 1000)
            ++g_sinceDrawn;

        const uint8_t *rgba = nullptr;
        uint32_t fw = 0, fh = 0;
        float src[4], dst[4];
        const int mw = g_dec->width(), mh = g_dec->height();
        if (!ps2PresentedFrame(&rgba, &fw, &fh, src, dst) || !rgba || mw <= 0 || mh <= 0)
        {
            if (g_missNoFrame < 3 || g_missNoFrame % 120 == 0)
                std::cout << "[hd-movies] diag: runtime gave no presented frame (rgba " << (rgba ? "set" : "null") << ", " << fw << "x" << fh << ", movie " << mw << "x" << mh << ")" << std::endl;
            csvRow(number, -1, -1, -1, -1);
            ++g_missed, ++g_missNoFrame;
            return;
        }
        // The movie's area in the presented frame: the full width; the height is the picture's own (480 logical rows) in a frame whose
        // logical height (fh scaled to 640 wide) may be 448 or 480. Two readings are tried and the better match wins: A) rows 1:1, the
        // movie centred (a taller movie loses its top and bottom rows), B) the movie scaled to fill the frame. When the heights agree
        // both are the same.
        const float s = float(fw) / kFrameW;
        const uint32_t phReported = ps2MpegPictureHeight();
        const float ph = float(phReported ? phReported : uint32_t(mh / 2));
        Placement hyp[2];
        int hypCount = 1;
        hyp[0] = place((float(fh) - ph * s) * 0.5f, ph * s, float(fh));
        if (std::abs(float(fh) - ph * s) > 0.75f * s)
            hyp[hypCount++] = place(0.0f, float(fh), float(fh));
        if (!g_geometryLogged)
        {
            g_geometryLogged = true;
            std::cout << "[hd-movies] geometry: frame " << fw << "x" << fh << ", picture height " << phReported << ", sharpened " << mw << "x"
                      << mh << ", shown rows " << src[1] << "+" << src[3] << ", readings tried " << hypCount << std::endl;
        }
        // The swap follows the picture number, but the runtime's number can lead the picture on screen by one on some presents (60 Hz
        // presents of 30 fps pictures): candidates are N-1, N and N+1, the one that best matches the presented frame wins, N unless
        // another is better by more than kPick (hysteresis). The grid is a veto only, compared fade-invariantly (gain+offset fit) with an
        // absolute floor; a (near) black or flat presented frame draws nothing. The geometry reading is decided once per movie.
        std::shared_ptr<Frame> cands[3] = {g_dec->get(number ? number - 1 : 0), g_dec->get(number), g_dec->get(number + 1)};
        if (number == 0)
            cands[0] = nullptr;
        if (!cands[1])
        {
            ++g_missed, ++g_missNoDecoded;
            if (g_missNoDecoded <= 3 || g_missNoDecoded % 120 == 0)
            {
                uint32_t lo, hi;
                size_t n;
                g_dec->range(lo, hi, n);
                std::cout << "[hd-movies] diag: no decoded frame " << number << " (kept " << n << ": " << lo << ".." << hi << ", decoded " << g_dec->count() << ")" << std::endl;
            }
            csvRow(number, -1, -1, -1, -1);
            return;
        }
        uint8_t grid[kGridW * kGridH];
        Fit fits[2][3];
        int pick[2] = {-1, -1};
        bool flat = false;
        for (int i = 0; i < hypCount; ++i)
        {
            if (g_hyp >= 0 && i != g_hyp)
                continue;
            const Placement &pl = hyp[i];
            if (pl.vy1 <= pl.vy0)
                continue;
            sampleGrid(rgba, int(fw), int(fh), 0.0f, pl.vy0, float(fw), pl.vy1 - pl.vy0, grid);
            double mean = 0, var = 0;
            for (uint8_t v : grid)
                mean += v;
            mean /= kGridW * kGridH;
            for (uint8_t v : grid)
                var += (v - mean) * (v - mean);
            if (mean < 4.0 || std::sqrt(var / (kGridW * kGridH)) < 1.0) // (near) black or flat: nothing to match against
                flat = true;
            for (int k = 0; k < 3; ++k)
                if (cands[k])
                    fits[i][k] = Decoder::gridFit(*cands[k], pl.region, grid);
                else
                    fits[i][k].norm = 1e9;
            // Always the numbered frame (user 2026-12-17: choosing N-1/N/N+1 by best match made moving pictures hop back and forth; the
            // runtime's number is at most one 30 fps picture ahead of the screen, far less visible than a hop).
            pick[i] = 1;
        }
        int winner = -1;
        double best = 1e9;
        for (int i = 0; i < 2; ++i)
            if (pick[i] >= 0 && fits[i][pick[i]].norm < best)
                best = fits[i][pick[i]].norm, winner = i;
        const int w = winner >= 0 ? winner : 0;
        const double dPrev = cands[0] ? fits[w][0].norm : -1.0, dNext = cands[2] ? fits[w][2].norm : -1.0;
        // Once this movie is in step (geometry chosen, sharpened frames drawn lately) trust the picture number: a game fade or a dark
        // scene only dims the presented frame, so draw the numbered sharp frame dimmed by the fitted gain instead of dropping back to the
        // soft original for a few presents (that flicker looked 'twitchy'). Black or flat presents still draw nothing.
        const bool trusted = !flat && g_hyp >= 0 && g_drawn > 0 && g_sinceDrawn <= 45 && !(winner < 0);
        if (trusted && best > kMatchLimit)
        {
            winner = g_hyp;
            pick[winner] = 1;
            best = fits[winner][1].norm;
        }
        // Tint only for a REAL fade: a good fit (residual under the floor) with a clearly lower gain. A poor fit (motion, a cut one picture
        // early) makes the fitted slope fall below 1 without any fade, and switching between that slope and 1.0 flickered light/dark
        // (user 2026-12-17; Fable and Codex agreed independently). So a poor fit always draws at full brightness.
        g_dimGain = 1.0;
        static const bool oldTint = std::getenv("K1_HD_TINT_OLD") != nullptr; // test switch: the earlier rule (fitted gain when the fit is poor)
        if (oldTint && trusted && winner >= 0 && fits[winner][1].norm > kMatchLimit)
            g_dimGain = std::clamp(fits[winner][1].gain, 0.0, 1.0);
        else if (winner >= 0 && fits[winner][1].norm <= kMatchLimit && fits[winner][1].gain < 0.9)
            g_dimGain = std::clamp(fits[winner][1].gain, 0.0, 1.0);
        if (flat || winner < 0 || (best > kMatchLimit && !trusted))
        {
            ++g_missed, ++g_missOver, g_overSum += best > 1e8 ? 0.0 : best;
            if (g_missOver <= 3 || g_missOver % 120 == 0)
                std::cout << "[hd-movies] diag: picture " << number << " vetoed: " << (flat ? "presented frame black or flat" : "normalised grid diff over the floor") << " (normalised " << best << ", floor " << kMatchLimit << ")" << std::endl;
            g_csvMa = fits[w][1].ma, g_csvMb = fits[w][1].mb;
            csvRow(number, -1, winner >= 0 ? fits[w][1].norm : -1.0, dPrev, dNext, winner >= 0 ? fits[w][1].raw : -1.0, 0);
            return;
        }
        if (g_hyp < 0)
        {
            g_hyp = winner;
            std::cout << "[hd-movies] geometry reading for this movie: " << (winner == 0 ? "A (rows 1:1, centred)" : "B (scaled to fill the frame)") << ", first match at picture " << number << " (normalised grid diff " << best << ")" << std::endl;
        }
        const int offset = pick[winner] - 1;
        const std::shared_ptr<Frame> f = cands[pick[winner]];
        g_csvMa = fits[winner][1].ma, g_csvMb = fits[winner][1].mb;
        csvRow(number, int(f->number), fits[winner][1].norm, dPrev, dNext, fits[winner][1].raw, offset);
        if (offset != 0)
            ++g_drawnOffset;
        if (const char *dir = std::getenv("K1_HD_MOVIES_DUMP_DIR"); dir && *dir && (g_present - 1) % 60 == 0)
            dumpPair(dir, rgba, int(fw), int(fh), hyp[winner], *f);
        ++g_drawn;
        if (winner == 1)
            ++g_drawnFill;
        g_sinceDrawn = 0;
        g_worst = std::max(g_worst, best);
        if (g_tex.id == 0 || g_tex.width != mw || g_tex.height != mh)
        {
            if (g_tex.id != 0)
                UnloadTexture(g_tex);
            Image blank = GenImageColor(mw, mh, BLACK);
            g_tex = LoadTextureFromImage(blank);
            UnloadImage(blank);
            SetTextureFilter(g_tex, TEXTURE_FILTER_BILINEAR);
            g_texNumber = UINT32_MAX;
        }
        // Never step backwards inside a movie: a late, lower number (restart, jitter) keeps the frame on the texture.
        if (g_texNumber == UINT32_MAX || f->number > g_texNumber)
        {
            // Test (user 2026-12-17: the flicker is mostly in fog; the sharpened frames lost the original's fine grain that hides 8-bit steps):
            // K1_HD_GRAIN=<amplitude in levels> adds a little fresh random grain to each new picture. Off unless set.
            static const int grain = std::getenv("K1_HD_GRAIN") ? std::atoi(std::getenv("K1_HD_GRAIN")) : 0;
            if (grain > 0)
            {
                static std::vector<unsigned char> buf;
                static uint32_t rng = 2463534242u;
                buf = f->rgba;
                const int span = grain * 2 + 1;
                for (size_t i = 0; i + 3 < buf.size(); i += 4)
                {
                    rng ^= rng << 13, rng ^= rng >> 17, rng ^= rng << 5;
                    const int n = int(rng % uint32_t(span)) - grain; // the same grain on r, g and b: no colour speckle
                    for (int c = 0; c < 3; ++c)
                        buf[i + c] = static_cast<unsigned char>(std::clamp(int(buf[i + c]) + n, 0, 255));
                }
                UpdateTexture(g_tex, buf.data());
            }
            else
                UpdateTexture(g_tex, f->rgba.data());
            g_texNumber = f->number;
        }
        // Only the part of the movie inside the shown source rows (a zoomed movie loses its top and bottom).
        const Placement &pl = hyp[winner];
        const float top = std::max(pl.vy0, src[1]), bottom = std::min(pl.vy1, src[1] + src[3]);
        if (bottom <= top || src[2] <= 0.0f || src[3] <= 0.0f)
            return;
        const float kx = dst[2] / src[2], ky = dst[3] / src[3];
        const Rectangle texRect{0.0f, (top - pl.my0) / pl.movieH * mh, float(mw), (bottom - top) / pl.movieH * mh};
        const Rectangle screen{dst[0] - src[0] * kx, dst[1] + (top - src[1]) * ky, float(fw) * kx, (bottom - top) * ky};
        const unsigned char tv = static_cast<unsigned char>(std::clamp(g_dimGain, 0.0, 1.0) * 255.0 + 0.5);
        DrawTexturePro(g_tex, texRect, screen, Vector2{0.0f, 0.0f}, 0.0f, Color{tv, tv, tv, 255});
    }

    void hdMoviesShutdown()
    {
        closeMovie(); // the texture goes with the window's GL context
    }
}
