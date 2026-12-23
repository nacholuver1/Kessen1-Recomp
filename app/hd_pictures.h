// HD Pictures (opt-in, item 8a): the player's own PC makes 2x copies of the game's menu pictures (officer-name lists, side-select
// plates, title strip, parchment pages) from their disc, and the renderer draws them in place of the
// originals (PCSX2's texture replacement, K2_GS_HD_TEXTURES=1). Nothing made is shipped or committed (derived game data).
// Rule (user): no drastic art changes, it must still look like a PS2 game; the original is always selectable (setting off).
//
//   hd_pictures = off | plain | ai   (setting; --hd-pictures for one run)
//     plain: bicubic 2x, then back-projection (no download, no GPU).
//     ai:    Real-ESRGAN x4 (realesrgan-x4plus), then back-projection, halved to 2x.
//   Back-projection pulls the picture back onto the original (its shrunk-back copy equals the original), so nothing is
//   redrawn: only the edges get crisper. Which sheets: hd_pictures_list.h (hash numbers only).
//   Making them: `kessen1 --build-hd-pictures [--hd-pictures plain|ai] [--iso <disc>]`, or the launcher's HD Pictures row
//   (runs that as a child process). Files go to <exe dir>\textures\SLUS-20098\replacements, named as PCSX2 names them;
//   textures\SLUS-20098\hd_pictures_done.txt marks a complete pack and says which method made it.
//   The AI tool is Real-ESRGAN ncnn Vulkan v0.2.5.0 (45 MB, SHA-256 pinned) in <exe dir>\tools\realesrgan; for tests the
//   environment variable K1_REALESRGAN_DIR names an existing unpacked copy instead (no download).
#pragma once

#include <atomic>
#include <filesystem>
#include <string>

namespace kessen2
{
    std::filesystem::path hdPicturesDir(); // exeDir()/textures/SLUS-20098
    bool hdPicturesModeValid(const std::string &mode); // "off", "plain" or "ai"
    // The step: "progress <0-1> <text>" lines on stdout. 0 = done (pack complete), 1 = failed, 2 = no disc.
    int hdPicturesBuild(const std::filesystem::path &iso, const std::string &method);
    // True when a completed pack made by this method is present (every file the marker lists exists).
    bool hdPicturesBuilt(const std::string &method);
    std::string hdPicturesBuiltMethod(); // "plain", "ai" or "" (no complete pack: marker, exact allow-listed names with their TEX0 bits, every PNG whole and 2x the sheet)
    // The game takes a shared lock on textures\SLUS-20098\.hd_pictures.lock BEFORE it checks the pack and keeps it to exit (the
    // builder takes it exclusively and refuses to touch anything while a game holds it). False: the builder has it (why says so).
    // Release it when no pack is used.
    bool hdPicturesHoldForPlay(std::string &why);
    void hdPicturesReleasePlay();

    // Battle textures (setting hd_textures, hd_battle.inl): 2x ground, horse and armour pictures in replacements\battle.
    // Same progress lines, lock and launcher job (job method "textures"). 0 = done, 1 = failed.
    int hdBattleBuild(const std::filesystem::path &iso);
    bool hdBattleBuilt();
    bool hdPicturesJobIsTextures(); // the running or last job is the battle textures one

    // The pinned Real-ESRGAN, downloaded into <exe dir>\tools\realesrgan when missing (HD Movies uses it too). `dir` is its folder.
    bool hdUpscalerGet(std::atomic<bool> &stop, void (*tell)(const std::string &), std::string &why, std::filesystem::path &dir);

    // The launcher runs the step as a child process of this exe.
    void hdPicturesSetIso(const std::filesystem::path &iso);
    void hdPicturesJobStart(const std::string &method);
    void hdPicturesJobStop();
    bool hdPicturesJobRunning();
    bool hdPicturesJobFailed();
    double hdPicturesJobProgress();
    std::string hdPicturesJobMessage();
}
