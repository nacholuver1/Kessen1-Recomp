**Kessen I PC 1.1.3.** Source and build instructions: https://github.com/nacholuver1/Kessen1-Recomp (the commit tagged `v1.1.3`, with the PS2Recomp fork commit a7e07ff plus `patches/`).

**You need your own US disc** as an `.iso`. This download contains no game data and no game code.

> **Antivirus note:** Microsoft's scanner on VirusTotal flags this build's `kessen1.exe` as `Trojan:Win32/Wacatac.B!ml` (1 of 69 scanners). `!ml` marks a machine-learning guess. We believe it is a false alarm and have reported it to Microsoft; their answer is still pending. A Defender scan on the build PC found no threats, but your PC may still block it. If it does, you can keep using 1.1.2 until Microsoft answers.

### Fixed
- **Crash after a long session** ("EE invocation stack space exhausted"). Every movie used up a little of a small reserved memory area that was never given back, and around the 12th movie since starting the game it ran out. Thank you to the player who sent the crash report. Tested by shrinking that area so the old version crashed on the 4th movie; the fixed version played on. A full session past 12 movies has not been played yet.

### Also
- Your saves and settings are not affected.

### Known issues
- At 32:9, trees and houses can disappear near the screen edges.
- Short slowdowns can happen during story movies.
- The Koei logo at the start can switch briefly between the upscaled and the original picture (HD movies).
- A few brief audio hiccups were counted during the opening in test runs; the cause is not yet known.
- Not every one of the 124 movies has been played in the game.
- Lossless Scaling mode (off by default) can hitch at the start of special moves in battle.
- The title menu may twitch for one picture when it first appears.
- Flag banners and the intro stills are not in the HD texture set. The PCSX2 sound option is silent in this game (default sound is used).
- Steam Deck / Proton: untested.
- Windows Defender / Microsoft may flag the unsigned `kessen1.exe`; see the antivirus note above.

### Downloads
- **Windows** (10/11, 64-bit, Direct3D 11): `Kessen1PC-1.1.3-Windows-x64.zip`

Tested on: AMD Ryzen 7 5700X, NVIDIA GeForce RTX 4070 SUPER, 32 GB RAM, Windows 11.

SHA256 of the zip: `9aa7acf1d0dc50085be1c6aae390704ec9b5c869336cf8512c62cfea659026df`
VirusTotal: `kessen1.exe` `5ec656ea6fe5e799306507ff7a48c895f76b96a6ad2846d1cbe1d8d6ed73b3de`: 1 of 69 (Microsoft only) on 2026-12-30

Reviewed by Codex; written with the help of Claude (AI assistance).
