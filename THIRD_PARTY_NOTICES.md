# Third-party notices

DRAFT: written 2026-12-21 from this project's `external/*/VENDORED.txt` and from the sibling Kessen II PC notices,
which carry the same components. Before a release, check each licence file in the actual build (see CLAUDE.md).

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

## Optional steps (run on the player's PC, not shipped)
- **Real-ESRGAN ncnn Vulkan** (program MIT; ncnn and models BSD-3-Clause), https://github.com/xinntao/Real-ESRGAN,
  downloaded when the player asks, pinned by SHA-256.

## Code and ideas from our other projects
- Launcher, settings, updater, card import, system-info log block: our own Kessen II PC (GPL-3.0) and Crimson Skies PC (MIT).
  The launcher's row layout follows darkuni's recomp menus (https://github.com/darkuni/outrun-arcade-recomp, MIT, Copyright (c) 2026 darkuni).

## Studied, not copied
- PCSX2 (reference for correct behaviour), Play! (https://github.com/jpd002/Play-), ps2sdk (https://github.com/ps2dev/ps2sdk).
