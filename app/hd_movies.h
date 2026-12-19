// HD Movies (opt-in, item 7): the player's own PC makes sharpened 2x copies of the game's 124 pre-rendered movies from their disc, and
// the game draws them over the originals. Nothing made is shipped or committed (derived game data). Rule (user): no drastic
// changes, it must still look like a PS2 game; the original is always selectable (setting off). Filters only, no AI model.
//
//   hd_movies = off | on   (setting; --hd-movies on|off for one run)
//   Making them: `kessen1 --build-hd-movies [--iso <disc>]`, or the launcher's HD Movies row (runs that as a child process).
//     Each movie goes through FFmpeg (see kFilter in hd_movies.cpp: deblock, lanczos x2, contrast-adaptive sharpening; a
//     deinterlace only for a movie FFmpeg's idet filter flags as interlaced) into <exe dir>\movies\hd\<first disc sector>.mp4 (H.264,
//     Windows' own encoder). movies\hd\done.txt marks a complete pack. FFmpeg (LGPL build n7.1-241205, SHA-256 pinned, the only
//     download) is unpacked into <exe dir>\tools\ffmpeg; for tests K1_FFMPEG_DIR names an existing copy (no download).
//   Playing them (hd_movies_play.cpp): see hdMoviesDraw.
#pragma once

#include <filesystem>
#include <string>

namespace kessen2
{
    std::filesystem::path hdMoviesDir(); // exeDir()/movies/hd: <first sector of the movie>.mp4 per movie, done.txt
    // The step: "progress <0-1> <text>" lines on stdout. 0 = done (pack complete), 1 = failed, 2 = no disc.
    int hdMoviesBuild(const std::filesystem::path &iso);
    // True when the pack is complete: done.txt with this recipe and one existing file of the recorded size per movie.
    bool hdMoviesBuilt();
    // The same, remembered for two seconds: for the launcher, which asks on every drawn frame (the full check opens 124 files).
    bool hdMoviesBuiltCached();
    // The game takes a shared lock on movies\.hd_movies.lock BEFORE it checks the pack and keeps it to exit (the builder takes it
    // exclusively and refuses to touch anything while a game holds it). False: the builder has it (why says so).
    bool hdMoviesHoldForPlay(std::string &why);
    void hdMoviesReleasePlay();
    // Called once by main after a successful hold and a passed check: the movie hook is live. Never called when hd_movies is off, so
    // then hdMoviesDraw returns at its first line and nothing is opened, decoded or started.
    void hdMoviesActivate();
    bool hdMoviesActive();

    // The launcher runs the step as a child process of this exe.
    void hdMoviesSetIso(const std::filesystem::path &iso);
    void hdMoviesJobStart();
    void hdMoviesJobStop();
    bool hdMoviesJobRunning();
    bool hdMoviesJobFailed();
    double hdMoviesJobProgress();
    std::string hdMoviesJobMessage();

    // In game, from the present callback (between BeginDrawing and EndDrawing, after the frame is drawn): while a movie plays whose
    // sharpened copy exists, draws the copy's frame over the movie when it matches what the game shows. The game keeps the timing and
    // the sound; any mismatch leaves the original on screen.
    void hdMoviesDraw(bool movieOn);
    void hdMoviesShutdown();
}
