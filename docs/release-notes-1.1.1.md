**Kessen I PC 1.1.1.** Source and build instructions: https://github.com/nacholuver1/Kessen1-Recomp (the commit tagged `v1.1.1`, with the PS2Recomp fork commit a7e07ff plus `patches/`).

**You need your own US disc** as an `.iso`. This download contains no game data and no game code.

### Fixed: cutscenes being skipped
- After three movies in one session, later story scenes were silently skipped. On a new game that took the briefing and the scene before the Skirmish at Kuzegawa. The port never gave the movie player's sound memory back; it now does.
- **Thank you to [warrior133](https://github.com/warrior133)** for finding and reporting it.
- Your saves and settings are not affected.

### Known issues
- Short slowdowns can happen during story movies.
- The Koei logo at the start can switch briefly between the upscaled and the original picture (HD movies).
- A few brief audio hiccups were counted during the opening in test runs; the cause is not yet known.
- Not every one of the 124 movies has been played in the game.
- Lossless Scaling mode (off by default) can hitch at the start of special moves in battle.
- The title menu may twitch for one picture when it first appears.
- Flag banners and the intro stills are not in the HD texture set. The PCSX2 sound option is silent in this game (default sound is used).
- Steam Deck / Proton: untested.
- Windows Defender / Microsoft may flag the unsigned `kessen1.exe`; see "Downloads" for this build's scan.

### Downloads
- **Windows** (10/11, 64-bit, Direct3D 11): `Kessen1PC-1.1.1-Windows-x64.zip`

Tested on: AMD Ryzen 7 5700X, NVIDIA GeForce RTX 4070 SUPER, 32 GB RAM, Windows 11.

SHA256 of the zip: `6e1799d3760cd9ead83af382062488b4221fb332c25c38da7eb97786a849c4c5`
VirusTotal: `kessen1.exe` `007586f7df73426cff4965ed67e13290ad6e52125611a1aaab5a3a9fe17e860f`: 0 of 70 (2026-12-24).

Reviewed by Codex; written with the help of Claude (AI assistance).
