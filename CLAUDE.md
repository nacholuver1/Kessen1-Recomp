# Kessen I PC (PS2 static recompilation, SLUS-20098)

Plan and history: `docs/stage-a-plan.md`. Problems and fixes: `docs/agents/symptoms.md`. Research: `docs/research.md`.
The global "Recomp SOP" applies.

## Hard rules
- **Content:** never commit or publish game data or generated code: `game/`, `generated/`, `out/`, game DLLs, discs,
  modules, saves, memory cards, textures, movies, screenshots, traces. `tools/content_check.py` runs as the
  pre-commit hook; never use `--no-verify`. Game data stays local.
- **Never hand-edit generated code** (`generated/`). Fix the recompiler config, the runtime or `app/k1_overrides.cpp`.
- **Never touch E:** (failing drive). `F:\Backup of E 2026-12-19` is a read-only backup: copy from it, never into it.
- `D:\Kessen II` is read-only: copy from it or run its built tools with output only inside this project.
- **Licences:** PS2Recomp is GPL-3.0; `external/kzgs`, `kzvu`, `kzspu2` and PCSX2 are GPL-3.0-or-later. All are linked
  into `kessen1.exe`, so a release is GPL-3.0 with matching source. Also in the build: SMAA (MIT), FFmpeg (the pinned
  LGPL shared build), raylib, ImGui, rlImGui, xxHash (check each licence file before a release). Keep `VENDORED.txt`
  and authors' credits. There is no project LICENSE file or third-party notice yet.
- **Ask before every game launch** (say how many runs, how long, hands off or not), unless Auto Mode is running.
- Commit, push, publish, download, install, shipped-default changes: only when the user says.
- Don't change `external/PS2Recomp/ps2xRuntime/include/` (compiled into all game code).

## Memory card
- The player's card: `out\k1\Release\game\disc\mc0` (the game uses `mc0` beside the boot ELF).
- **Back it up (mc0 and mc1) before any run** and restore it afterwards.
- A run with `--elf <proj>\game\SLUS_200.98` uses `game\mc0`; `work\runk.ps1` backs that folder up and restores it (fixed 2026-12-19).
- `work\mc0_midbattle_save\` holds a mid-battle save (2026-12-17). `out\k1\Release` was not copied to F.

## Build (working home F:\Kessen since 2026-12-19, private GitHub nacholuver1/Kessen1-Recomp; D:\Kessen is a
second-drive copy, not for new work; safety copy of irreplaceables in D:\Kessen-safety)
- The live scripts (`work\b0\*.bat`, `work\runk.ps1`, `tools\build_test_*.bat`, `tools\k1lib.py`) find the project by their own
  location. Older run scripts and some `tools\*.py` still hardcode `E:\Kessen`: change before using one.
- `work\b0\rebuild_all.bat` = configure + libraries + exe.
- Configure: the command in `work\b0\configure.bat` (local raylib/imgui/FFmpeg copies, no downloads).
- Build: `tools\vsenv.bat cmake --build out\k1 --config Release --target kessen1 -- -j 8`, at low priority on half the
  cores while the user is at the PC (`work\b0\run_low.bat <script> <log>`). Leave `CMAKE_BUILD_TYPE` empty.
- Game code: `python -I tools\k1_build_clang.py --dll` -> `work\clang-dll\k1_game.dll`. It uses clang from the Crimson
  Skies release folder and clang headers **and the runtime headers from `D:\Kessen II`**, not this project's copy.
- After every build check the exe's time stamp.

## Test
- `python -I work\check_manifest.py` (launcher manifest), `python -I tools\content_check.py --tracked`.
- Host unit tests: `tools\build_test_hd_disc.bat`, `tools\build_test_timer_counter.bat`.
- Game runs: PASS criteria are written in the plan before the run and not relaxed afterwards. Prove the run stayed on
  course before reading its logs. Test runs use a throwaway ini (`K1_INI=<file>`), never the player's `kessen1.ini`.
- Codex review for runtime, renderer, timing or recompiler changes.

## Toolkit changes
- `external/PS2Recomp` is not tracked and its git link is broken (history was in Kessen II's repo).
- Our changes live in `patches/`: `ps2recomp-k1-on-a7e07ff.patch` is the whole set against commit `a7e07ff`;
  `b*.patch` are single fixes. PCSX2 changes: `b11`, `b12`, `pcsx2-k1-vs-k2copy-gstexturecache.patch`.
- **Re-save the patch before every commit that touches the toolkit or PCSX2.** The exact command is not recorded;
  never write into `D:\Kessen II` to make it.
