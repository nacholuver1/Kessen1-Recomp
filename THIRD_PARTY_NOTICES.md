# Third-party notices

DRAFT: written 2026-12-21 from this project's `external/*/VENDORED.txt` and from the sibling Kessen II PC notices,
which carry the same components. Before a release, check each licence file in the actual build (see CLAUDE.md).

Checked 2026-12-21 against the tree: licence files are present for PS2Recomp, kzgs/kzvu/kzspu2 (GPL-3.0), PCSX2 (`COPYING.GPLv3`),
raylib, Dear ImGui and rlImGui (`external/_deps`). Added 2026-12-22: `licenses/xxHash-LICENSE.txt` (BSD-2-Clause, copied from the notice
in xxhash.h) and `licenses/FFmpeg-LGPL-2.1.txt` (the standard text from gnu.org, SHA-256 `20e50fe7...5d95`). The packager copies the
`licenses` folder into the zip. The raylib, Dear ImGui and rlImGui texts were copied from `external/_deps` into `licenses/` the same day.

## PS2Recomp
- Source: https://github.com/ran-j/PS2Recomp (fork: https://github.com/nacholuver1/PS2Recomp)
- License: GPL-3.0. Use: static recompiler and runtime. Our changes: `patches/ps2recomp-k1-on-a7e07ff.patch` and `b*.patch`
  (against commit a7e07ff1d93363810099256fd26ebcff0d7755a3). Upstream pull requests carried in the fork, with authors
  kept, are listed in the Kessen II PC `THIRD_PARTY_NOTICES.md` (same fork).

## PCSX2 and the KillzoneRecomp libraries
- **kzgs** (`external/kzgs`: PCSX2's GS), **kzvu** (`external/kzvu`: microVU), **kzspu2** (`external/kzspu2`: SPU2):
  by drakolordx7, https://github.com/drakolordx7/KillzoneRecomp, commit 23bcab5777f8192a96552f5013057a2730b80c27
  (2026-11-16). GPL-3.0+; copied with the changes listed in each `VENDORED.txt`.
- **PCSX2** (https://github.com/PCSX2/pcsx2, GPL-3.0+): the GS, VU and SPU2 sources they compile. Our PCSX2 changes:
  `patches/b11`, `b12`, `pcsx2-k1-vs-k2copy-gstexturecache.patch`. The executable contains PCSX2 code, which is one more
  reason this project is GPL-3.0.
- **SMAA** (inside kzgs), by Jorge Jimenez, Jose I. Echevarria, Belen Masia, Fernando Navarro and Diego Gutierrez: MIT.
- PCSX2's bundled third-party code and its Windows dependency bundle (fmt, fast_float, imgui, xbyak, zstd, libpng, zlib,
  libwebp, libjpeg-turbo, DXC, shaderc, ...): each under its own licence; a release must ship each licence text.

## Runtime libraries in the build
- **raylib** (zlib licence), **Dear ImGui** (MIT), **rlImGui** (zlib), **xxHash** (BSD-2-Clause).
- **FFmpeg**: LGPL shared build (System233/ffmpeg-msvc-prebuilt), LGPL-2.1-or-later, https://ffmpeg.org.

## Compiler shipped in the release (`compiler\` folder)
- **LLVM / Clang / LLD** 23.1.6 (`clang.exe`, `lld-link.exe`, clang's resource headers under `compiler\lib\clang\23\include`):
  official release from https://github.com/llvm/llvm-project/releases/tag/llvmorg-23.1.6, unmodified, pinned by SHA-256
  (`tools/fetch-llvm.py`). Apache License 2.0 with LLVM Exceptions; the licence text is `compiler\LLVM-LICENSE.txt`.
  On the first start the program uses it, with our recompiler (`compiler\ps2_recomp.exe`, `ps2_analyzer.exe`: PS2Recomp, GPL-3.0,
  see above; source at https://github.com/nacholuver1/PS2Recomp) and the function lists in `compiler\rows` (names and
  addresses, no game bytes), to build `game\code\k1_game.dll` from the player's own disc. The zip contains no game code.

## Optional steps (run on the player's PC, not shipped)
- **Real-ESRGAN ncnn Vulkan** (program MIT; ncnn and models BSD-3-Clause), https://github.com/xinntao/Real-ESRGAN,
  downloaded when the player asks, pinned by SHA-256.
- **FFmpeg** (program, LGPL shared build from System233/ffmpeg-msvc-prebuilt, LGPL-2.1-or-later), downloaded when the
  player asks for HD movies, pinned by SHA-256.

## Code and ideas from our other projects
- Launcher, settings, updater, card import, system-info log block: our own Kessen II PC (GPL-3.0) and Crimson Skies PC (MIT).
  The launcher's row layout follows darkuni's recomp menus (https://github.com/darkuni/outrun-arcade-recomp, MIT, Copyright (c) 2026 darkuni).

## Studied, not copied
- PCSX2 (reference for correct behaviour), Play! (https://github.com/jpd002/Play-), ps2sdk (https://github.com/ps2dev/ps2sdk).

## Corresponding source of a release (GPL-3.0)
A release zip is built from these exact sources:
- **This project:** https://github.com/nacholuver1/Kessen1-Recomp at the release's tag (`v<version>`); the tag's commit is named in
  the release notes. It holds `patches/` (our PS2Recomp and PCSX2 changes) and `external/kzgs`, `kzvu`, `kzspu2`, `pcsx2` as vendored.
- **Recompiler and analyzer** (`compiler\ps2_recomp.exe`, `ps2_analyzer.exe`): the same two binaries as in the Kessen II PC 1.0.3
  release (SHA-256 `0e4abe30...19d2` and `40b140bc...75d9`, compared byte for byte 2026-12-21), built from the PS2Recomp fork
  https://github.com/nacholuver1/PS2Recomp commit `a7e07ff1d93363810099256fd26ebcff0d7755a3` (public).
- **PCSX2 source used by kzgs, kzvu and kzspu2:** https://github.com/PCSX2/pcsx2 commit `646df006a4688063e56c0826e7ea4b8bb0c112c4`.
- **LLVM** (`compiler\clang.exe`, `lld-link.exe`): official release `llvmorg-23.1.6`
  (https://github.com/llvm/llvm-project/releases/tag/llvmorg-23.1.6), unmodified, fetched by `tools/fetch-llvm.py`.
- **FFmpeg** (the DLLs): LGPL source at https://ffmpeg.org (build: System233/ffmpeg-msvc-prebuilt).
  Licence text: `licenses/FFmpeg-LGPL-2.1.txt`. Source offer: the FFmpeg source for the shipped DLLs is available from https://ffmpeg.org and the
  build's own repository above (the DLLs are an unmodified LGPL shared build, used only through their public interface); on request we will
  also send the exact source archive the build used.
Before publishing: the repository must be public (it is private now) and carry the tag.
