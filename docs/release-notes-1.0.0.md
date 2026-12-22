**Kessen I PC 1.0.0** (draft 2026-12-21; the user publishes). Native Windows port of Kessen (PS2, Koei, US SLUS-20098) by static
recompilation. Source and build instructions: https://github.com/nacholuver1/Kessen1-Recomp (tag `v1.0.0`; built from commit <FILL IN
at tagging> and the PS2Recomp fork commit a7e07ff).

**You need your own US disc** as an `.iso`. This download contains no game data and no game code: on the first start the program builds
the game code from your disc (about 5 minutes on a desktop; much longer on a handheld).

### What you get
- The game running natively with the PS2's graphics, vector units and sound handled by PCSX2-derived code; 1x to 8x internal resolution,
  anti-aliasing, anisotropic filtering, widescreen (16:9, 16:10, 21:9, 32:9) with menus and the battle HUD kept in shape.
- Optional extras made on your own PC from your own disc, off by default: sharper menu pictures, movies and battle textures.
- Launcher, memory-card backup, save import, keyboard and mouse as a controller, rumble, update check (off by default).

### Known issues
- Lossless Scaling mode (off by default) can hitch at the start of special moves in battle.
- The title menu may twitch for one picture when it first appears.
- Flag banners and the intro stills are not in the HD texture set. The PCSX2 sound option is silent in this game (default sound is used).
- **Steam Deck / Proton: untested.** Updates from inside the program have been tested locally and for the HTTPS download, not yet from a published release.
- Windows Defender / Microsoft may flag `kessen1.exe` as `Trojan:Win32/Wacatac.B!ml` (a machine-learning false positive on an unsigned
  program; 1 of 69 engines on VirusTotal). See "Downloads".

### Downloads
- **Windows** (10/11, 64-bit, Direct3D 11): `Kessen1PC-1.0.0-Windows-x64.zip`

Tested on: **AMD Ryzen 7 5700X (8 cores, 16 threads), NVIDIA GeForce RTX 4070 SUPER, 32 GB RAM, Windows 11**.

SHA256 of the zip: `31363f47b567b95a389a62152523cd6afccde64ff20e6a5a6307e1c404e31c6d` (packaged 2026-12-22; recheck if the zip is rebuilt)
VirusTotal (2026-12-21): `kessen1.exe` `23a8ea7c5d7d5ab7bea372d3e2b910fa4c631297ecf3b59164013c100c3f142e`: 1 of 69 (Microsoft `Wacatac.B!ml`, machine-learning verdict, a false positive: the
program is built from the public source above). `ps2_recomp.exe` and `ps2_analyzer.exe`: 0 of 69.
We submitted `kessen1.exe` to Microsoft on 2026-12-21 (submission `9ddd98a0-b2a9-4b85-bb3c-06947c9dc3df`); Microsoft's analysts ruled it
**"Not malware"** on 2026-12-22. VirusTotal may keep showing the old Microsoft flag until Microsoft's detection rules refresh; Windows Defender
rules from 2026-12-22 (version 1.467.121.0) scanned the file with no detection.

Reviewed by Codex; written with the help of Claude (AI assistance).
