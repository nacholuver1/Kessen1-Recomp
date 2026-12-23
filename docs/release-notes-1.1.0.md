**Kessen I PC 1.1.0.** Source and build instructions: https://github.com/nacholuver1/Kessen1-Recomp (the commit tagged `v1.1.0`, with the PS2Recomp fork commit a7e07ff plus `patches/`).

**You need your own US disc** as an `.iso`. This download contains no game data and no game code.

### New: HD story movies
- All 124 story movies can be upscaled 2x by AI (Real-ESRGAN) **on your own PC, from your own disc**, with every frame held to the original. Sound and timing stay the game's own.
- To make them: choose **HD Movies** in the launcher and press Enter (or run `kessen1.exe --build-hd-movies`). On an RTX 4070 SUPER it took about 3.5 hours and 11 GB; 17 GB must be free while working. You can stop and carry on later. Needs a Vulkan graphics card.
- The setting is on by default for new installs. **Updating from 1.0.0:** your settings file says Off, so turn HD Movies on in the launcher. Movies made with 1.0.0 are made again.
- Long descriptions in the launcher now wrap onto two lines.

### Known issues
- The Koei logo at the start can switch briefly between the upscaled and the original picture (about a fifth of its frames matched no upscaled picture in our test).
- A few brief audio hiccups were counted during the opening in test runs; the cause is not yet known.
- All 124 movies passed a file check against the disc; only the opening and the logo were played in the game.
- Lossless Scaling mode (off by default) can hitch at the start of special moves in battle.
- The title menu may twitch for one picture when it first appears.
- Flag banners and the intro stills are not in the HD texture set. The PCSX2 sound option is silent in this game (default sound is used).
- Steam Deck / Proton: untested.
- Windows Defender / Microsoft may flag the unsigned `kessen1.exe`; see "Downloads" for this build's scan.

### Downloads
- **Windows** (10/11, 64-bit, Direct3D 11): `Kessen1PC-1.1.0-Windows-x64.zip`

Tested on: AMD Ryzen 7 5700X, NVIDIA GeForce RTX 4070 SUPER, 32 GB RAM, Windows 11.

SHA256 of the zip: `4f86b9ebd523cab11a4fb422327dd600064783b0e47143fdeb7d5987d08c56a0`
VirusTotal: `kessen1.exe` `dbb2577fbdbf360fc131e937d1d6db95f24856c408ae8e62f210ef80d230e905`: 0 of 69 (2026-12-23).

Reviewed by Codex; written with the help of Claude (AI assistance).
