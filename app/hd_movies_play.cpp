// HD Movies in game (see hd_movies.h): the movie's MP4 is decoded ahead on a thread, and when the frame on screen is exactly a movie
// picture the MP4's picture of the same number is drawn over it. Which picture that is comes from the upload into the frame buffer
// (hd_tag.h), not from comparing pictures: no lead, no veto, no tint. Anything the game draws itself clears the tag, so its own
// screens and fades stay as they are.
//   Which movie: the LBN of the game's last sceCdStStart (fork CD.cpp) names movies\hd\<lbn>.mp4 (the first sector of the PSS on the disc).
//   The MP4 holds the whole 640x480 picture (2x); the game shows its middle 448 rows, so those are drawn.
//   Nothing here runs unless main activated it (hd_movies on and a complete pack held under the pack lock).
#include "hd_movies.h"
#include "gs_pcsx2.h"
#include "hd_tag.h"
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

namespace kessen2
{
    namespace
    {
        constexpr int kGridW = 48, kGridH = 27;  // test log only: how alike the frame on screen and a movie picture are
        constexpr int kBehind = 4, kAhead = 6;   // frames kept either side of the picture on screen
        constexpr float kPictureRows = 480.0f;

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
                        sws = sws_getCachedContext(sws, w, h, AVPixelFormat(frm->format), w, h, AV_PIX_FMT_RGBA,
                                                   SWS_BILINEAR | SWS_ACCURATE_RND | SWS_FULL_CHR_H_INT, // the fast paths darken by a level
                                                   nullptr, nullptr,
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
        uint64_t g_present = 0, g_drawn = 0, g_untagged = 0, g_noFrame = 0;

        // Test log: K1_HD_MOVIES_CSV=<file> (off otherwise). One row per present of a movie: the picture on screen (-1: not known),
        // whether the MP4's picture was drawn, and the mean brightness difference of the frame on screen to pictures N, N-1 and N+1.
        FILE *g_csv = nullptr;
        double gridDiff(const std::shared_ptr<Frame> &f, const uint8_t *grid)
        {
            if (!f)
                return -1.0;
            uint8_t own[kGridW * kGridH];
            const float top = (kPictureRows - hdtag::kShownRows) * 0.5f / kPictureRows * f->h;
            sampleGrid(f->rgba.data(), f->w, f->h, 0.0f, top, float(f->w), float(f->h) - 2.0f * top, own);
            int sum = 0;
            for (int i = 0; i < kGridW * kGridH; ++i)
                sum += std::abs(int(own[i]) - int(grid[i]));
            return double(sum) / (kGridW * kGridH);
        }
        void csvRow(long long number, bool drawn)
        {
            static const char *const path = std::getenv("K1_HD_MOVIES_CSV");
            if (!path)
                return;
            if (!g_csv)
            {
                g_csv = std::fopen(path, "a");
                if (!g_csv)
                    return;
                std::fprintf(g_csv, "lbn,present,picture,drawn,diff_N,diff_prev,diff_next\n");
            }
            double n = -1.0, prev = -1.0, next = -1.0;
            const uint8_t *rgba = nullptr;
            uint32_t fw = 0, fh = 0;
            float src[4], dst[4];
            if (number >= 0 && g_dec && ps2PresentedFrame(&rgba, &fw, &fh, src, dst) && rgba)
            {
                uint8_t grid[kGridW * kGridH];
                sampleGrid(rgba, int(fw), int(fh), 0.0f, 0.0f, float(fw), float(fh), grid);
                n = gridDiff(g_dec->get(uint32_t(number)), grid);
                prev = number ? gridDiff(g_dec->get(uint32_t(number - 1)), grid) : -1.0;
                next = gridDiff(g_dec->get(uint32_t(number + 1)), grid);
            }
            std::fprintf(g_csv, "%u,%llu,%lld,%d,%.2f,%.2f,%.2f\n", g_lbn, static_cast<unsigned long long>(g_present - 1), number, drawn ? 1 : 0, n, prev, next);
            std::fflush(g_csv);
        }

        void closeMovie()
        {
            if (!g_dec)
                return;
            std::cout << "[hd-movies] " << g_lbn << ".mp4 ended: " << g_drawn << " of " << g_present << " presented frames drawn from it ("
                      << g_untagged << " not a known movie picture, " << g_noFrame << " not decoded in time, " << g_dec->count()
                      << " decoded)" << std::endl;
            g_dec.reset();
            g_present = g_drawn = g_untagged = g_noFrame = 0;
            g_texNumber = UINT32_MAX;
        }
    }

    void hdMoviesDraw(bool movieOn)
    {
        if (!hdMoviesActive()) // hd_movies off (or no complete pack): nothing here runs
            return;
        if (!movieOn)
        {
            if (g_dec && ++g_idle > 30)
            {
                closeMovie();
                g_generation = ~0ull; // open it again if the same stream goes on
            }
            return;
        }
        g_idle = 0;
        const uint64_t generation = ps2MpegLastPicture() >> 32;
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
                std::cout << "[hd-movies] no copy for the movie at sector " << g_lbn << ": the original is shown" << std::endl;
        }
        if (!g_dec || g_dec->failed())
            return;
        ++g_present;
        const uint64_t tag = gsShownMovieTag();
        if (!(tag & hdtag::kValid) || ((tag & ~hdtag::kValid) >> 32) != generation)
        {
            ++g_untagged;
            csvRow(-1, false);
            return;
        }
        const uint32_t number = uint32_t(tag);
        g_dec->want(number);
        const std::shared_ptr<Frame> f = g_dec->get(number);
        const uint8_t *rgba = nullptr;
        uint32_t fw = 0, fh = 0;
        float src[4], dst[4];
        if ((!f && g_texNumber != number) || !ps2PresentedFrame(&rgba, &fw, &fh, src, dst) || !fh || src[3] <= 0.0f)
        {
            ++g_noFrame;
            csvRow(number, false);
            return;
        }
        if (f && g_texNumber != number)
        {
            if (g_tex.id != 0 && (g_tex.width != f->w || g_tex.height != f->h))
            {
                UnloadTexture(g_tex);
                g_tex = Texture2D{};
            }
            if (g_tex.id == 0)
            {
                Image blank = GenImageColor(f->w, f->h, BLACK);
                g_tex = LoadTextureFromImage(blank);
                UnloadImage(blank);
                SetTextureFilter(g_tex, TEXTURE_FILTER_BILINEAR);
            }
            UpdateTexture(g_tex, f->rgba.data());
            g_texNumber = number;
        }
        // The frame on screen is the middle 448 rows of the 480-row picture; src is the part of the frame the window shows.
        const float k = g_tex.height / kPictureRows;
        const float top = (kPictureRows - hdtag::kShownRows) * 0.5f;
        const Rectangle from{0.0f, (top + src[1] / float(fh) * hdtag::kShownRows) * k, float(g_tex.width), src[3] / float(fh) * hdtag::kShownRows * k};
        DrawTexturePro(g_tex, from, Rectangle{dst[0], dst[1], dst[2], dst[3]}, Vector2{0.0f, 0.0f}, 0.0f, WHITE);
        ++g_drawn;
        csvRow(number, true);
        if (const char *dir = std::getenv("K1_HD_MOVIES_DUMP_DIR"); dir && *dir && f && (g_present - 1) % 60 == 0)
        {
            Image game{const_cast<uint8_t *>(rgba), int(fw), int(fh), 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
            Image a = ImageCopy(game);
            Image mine{const_cast<uint8_t *>(f->rgba.data()), f->w, f->h, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
            Image b = ImageFromImage(mine, Rectangle{0.0f, top * k, float(f->w), hdtag::kShownRows * k});
            ImageResize(&a, 1280, 896);
            ImageResize(&b, 1280, 896);
            const std::string base = std::string(dir) + "/" + std::to_string(g_lbn) + "_" + std::to_string(g_present - 1);
            ExportImage(a, (base + "_game.png").c_str());
            ExportImage(b, (base + "_hd.png").c_str());
            UnloadImage(a);
            UnloadImage(b);
        }
    }

    void hdMoviesShutdown()
    {
        closeMovie(); // the texture goes with the window's GL context
    }
}
