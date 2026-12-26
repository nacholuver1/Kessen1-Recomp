**Kessen I PC 1.1.2** (draft, not published). Source and build instructions: https://github.com/nacholuver1/Kessen1-Recomp (the commit tagged `v1.1.2`, with the PS2Recomp fork commit a7e07ff plus `patches/`).

**You need your own US disc** as an `.iso`. This download contains no game data and no game code.

### Fixed
- **Striped ground after an in-battle cutscene** ([issue 2](https://github.com/nacholuver1/Kessen1-Recomp/issues/2)). The game could draw one battle frame over the ground textures it had just reloaded. Tested with one scene (two commanders meeting in the Battle at Harima), skipped and played in full. Thank you to [warrior133](https://github.com/warrior133) for reporting it.
- Widescreen: armies near the screen edges now show their soldiers, not only their flag and dust.
- Widescreen: the story cutscene indoors before Harima is no longer stretched.
- Widescreen: fixes for an officer card jumping in the clash view, the officer information screen coming apart, and stray pieces beside the fortification map.

### Changed
- Widescreen (with "Widescreen menus" on): the battle HUD now sits at the edges of the screen.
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
- Windows Defender / Microsoft may flag the unsigned `kessen1.exe`; see "Downloads" for this build's scan.

### Downloads
- **Windows** (10/11, 64-bit, Direct3D 11): `Kessen1PC-1.1.2-Windows-x64.zip`

Tested on: AMD Ryzen 7 5700X, NVIDIA GeForce RTX 4070 SUPER, 32 GB RAM, Windows 11.

SHA256 of the zip: `a966e53248452de486e6ef1fd277813251246950fc83119d37fdf7371d4df5fe`
VirusTotal: `kessen1.exe` `6310128f61b957b8247e374a6b937d8b16df1e1efc679aa4d06d484bba80eed9`: 0 of 70 (2026-12-26)

Reviewed by Codex; written with the help of Claude (AI assistance).
