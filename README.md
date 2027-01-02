<p align="center">
  <img src="docs/banner.png" alt="Kessen Recompiled" width="520">
</p>

# Kessen PC

<a href="https://github.com/nacholuver1/Kessen1-Recomp/releases"><img alt="Downloads" src="https://img.shields.io/github/downloads/nacholuver1/Kessen1-Recomp/total?style=flat-square&label=downloads"></a> <a href="https://github.com/nacholuver1/Kessen1-Recomp/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/v/release/nacholuver1/Kessen1-Recomp?style=flat-square&label=release"></a> <img alt="Windows x64" src="https://img.shields.io/badge/Windows_x64-0078D6?style=flat-square"> <a href="LICENSE"><img alt="License: GPL-3.0" src="https://img.shields.io/badge/license-GPL--3.0-blue?style=flat-square"></a>

<a href="https://recomplauncher.com/game/kessen1-recomp"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a> <a href="https://buymeacoffee.com/nacholuver1"><img alt="Buy me a coffee" src="https://img.shields.io/badge/Buy_me_a_coffee-FFDD00?style=for-the-badge&logo=buymeacoffee&logoColor=black" height="48"></a> <a href="https://quiverlauncher.com/apps/kessen-kessen-pc"><img alt="Available on Quiver Launcher" src="https://quiverlauncher.com/badges/available-on-quiver.png" height="48"></a> <a href="https://recompendium.com/en/recomp/kessen/"><img alt="Recompendium status" src="https://recompendium.com/insignias/recomp/kessen.svg"></a> <a href="https://playported.com/ports/4501-kessen/"><img alt="Listed on PlayPorted" src="https://playported.com/badge.svg" height="24"></a>

A native Windows port of **Kessen** (Koei, PlayStation 2, 2001, US release SLUS-20098), made by statically
recompiling the game's executable with [PS2Recomp](https://github.com/ran-j/PS2Recomp) and a reimplemented runtime.

> **AI-assisted.** This project was written with Claude (Anthropic) as a coding assistant, with
> independent review by other AI tools and testing by a human. See "Credits".

**You need your own copy of the game.** This repository contains no game data: no disc image, no game
executable, no assets, no generated game code.

> **Status: released.** Download the Windows zip from the [Releases](https://github.com/nacholuver1/Kessen1-Recomp/releases) page.
> You need your own US disc image; the first start builds the game code on your PC (about 5 minutes). Known issues are in the release notes.

## Features
- Runs the recompiled game natively, with the PS2's graphics and vector units handled by code taken from PCSX2
  (GPL-3.0+) through the KillzoneRecomp-derived libraries in `external/`.
- Internal resolution 1x to 8x, anti-aliasing, anisotropic filtering, sharpening, finer depth (stops armour flicker).
- Widescreen (16:9, 16:10, 21:9, 32:9) with menus and the battle HUD kept in shape.
- Optional, made on your own PC from your own disc: sharper menu pictures and battle textures (ground, horses, armour,
  scenery, skies, menus, maps), off by default; AI-upscaled story movies, on by default once made (hours, about 11 GB).
- Xbox or PlayStation button pictures, a sharper battle HUD, keyboard and mouse as a controller, rumble.
- Launcher, memory-card backup, save import, update check, input record and replay for testing.
- Keys in game: F1 frame counter, F3/F4 resolution down/up, F8 key list, F12 screenshot, F9 screenshot plus bug
  capture, Alt+Enter window or fullscreen, hold Ctrl+Alt for 3 s twice to quit.

## Using it
1. Dump your own US Kessen disc (SLUS-20098) to an `.iso`.
2. Start `kessen1.exe` (or use [RecompLauncher](https://recomplauncher.com), which reads `recomplauncher.json`) and
   choose the `.iso`. Windows 10/11 64-bit, a CPU with AVX2 (any since about 2015).
3. Everything stays in the program's folder (portable). Settings and logs are written there; send the log file
   (`logs\kessen1.log`) when you report a problem. It starts with a block describing your PC, with no personal names.

## First start
The first time you start it, the program builds the game code from your own disc (a one-time step, with a progress
window; it uses the compiler in the `compiler` folder). On a desktop PC this took about 5 minutes (measured: 276 s
with half of an 8-core CPU). A handheld or a PC with few cores is much slower: the sister project Kessen II took about
17 minutes on a ROG Xbox Ally X. Nothing is sent anywhere; the built code stays in `game\code` in the program's folder.

## Steam Deck and Linux (Proton)
**Untested.** There is no native Linux build; the Windows zip is meant to run under Proton, like the sister projects.
Not yet checked for this game: the first-start build, the file picker and message boxes under gamescope, speed and sound.
On a Steam Deck (Steam sets `SteamDeck=1`) a lighter first-start picture preset is applied (2x internal resolution,
Smooth 60 and far soldiers off). Other handhelds get the desktop defaults, so lower the internal resolution in the
launcher first. If you try it, a report with `logs\kessen1.log` (it holds no user names) helps: device, Proton version,
minutes the first-start build took, battle frame rate, sound clean or not.

## Known issues
- Lossless Scaling mode (off by default) can hitch at the start of special moves in battle; the cause is not yet fixed.
- The title menu may twitch for one picture when it first appears.
- At 32:9, trees and houses can disappear near the screen edges.
- Flag banners and the intro stills are not in the HD texture set.
- A slow opening movie was seen once while the PC was busy with another heavy program.
- The PCSX2 sound chip option is silent in this game; the default sound is used.
- HD movies: the Koei logo at the start can switch briefly between the upscaled and the original picture. Brief audio
  hiccups were counted during the opening in test runs; the cause is not yet known.

## Building
Needs Visual Studio 2022, CMake and the PS2Recomp toolchain. Read `CLAUDE.md` first: it lists the hard rules (no game
data in commits, never edit generated code) and the build commands.

## License
GPL-3.0 (see `LICENSE`), because PS2Recomp and the PCSX2-derived code are GPL. Third-party components and credits:
`THIRD_PARTY_NOTICES.md`.

## Credits
- [warrior133](https://github.com/warrior133) found and reported the skipped cutscenes (fixed in 1.1.1). Thank you.
- [PS2Recomp](https://github.com/ran-j/PS2Recomp) by ran-j and its contributors.
- [PCSX2](https://pcsx2.net) (GS and microVU code), via KillzoneRecomp by drakolordx7.
- [Real-ESRGAN ncnn Vulkan](https://github.com/xinntao/Real-ESRGAN-ncnn-vulkan) and FFmpeg for the optional
  upscaling steps (downloaded or run on your PC, not part of this repository).
- The sibling project Kessen II PC (same author), whose launcher, settings and tools were reused.
- Written with Claude (Anthropic); code reviewed with Codex and challenged by another Claude model.

Kessen is a trademark of its owner. This project is not affiliated with Koei Tecmo.
