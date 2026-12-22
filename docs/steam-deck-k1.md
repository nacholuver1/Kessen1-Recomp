# Kessen I PC: Steam Deck / Proton readiness (2026-12-21; audit only, nothing launched under Proton)

Source: the Kessen II reports (GitHub issue 1 on Kessen2-Recomp, an ROG Xbox Ally X20 on SteamOS 3.9.8 / Proton 11) and
`D:\Kessen II\docs\issue1-plan.md`, `steam-deck-plan.md`. Route: the Windows zip under Proton; no native Linux build.

| Kessen II problem (issue 1, 1.0.1) | Kessen I today | Evidence |
|---|---|---|
| Plain start "flashed and closed": disc only looked for in the working folder, exit before any log | Disc discovery independent of the working folder (remembered path, exe folder, `game`, file picker), failures written to `logs\start-error.txt` and shown | `app/main.cpp` (findDisc/askForDisc, startFailed); a first start with no settings from a clean folder passed 2026-12-21 (Windows) |
| "Could not connect" / update "offline": the code ran `curl.exe`/`tar.exe`, which Proton lacks | Own WinHTTP client and zip reader (`portable_fetch`); no System32 tool left in `app/` | grep: no `curl.exe`/`tar.exe` call; real HTTPS download, pin and unzip tested on Windows 2026-12-21 |
| Settings were desktop defaults on an Ally (Steam sets `SteamDeck=1` only on a Deck) | Deck preset on `SteamDeck=1`, plus a lower first-start resolution when the graphics card reports under 3.5 GB of its own memory (an integrated GPU) | `app/settings.cpp:240-262`; whether an Ally X's integrated GPU reports under 3.5 GB under Proton is **not known** |
| Launcher text tiny at 1080p | `ui_scale` setting (100-200%) | `settings.cpp` (`ui_scale`) |
| Black screen under Proton from Wine's own shader compiler | Microsoft's `d3dcompiler_47.dll` is in the release zip | `work\fs1\release\unpacked-0.0.1\d3dcompiler_47.dll`, system block logs which one loaded |
| Log block: Wine, Deck tag, Linux paths unmasked | Wine version, Deck tag, Proton tool folder name; `/home/`, `/run/media/` masked | `app/sysinfo.cpp:76-82, 206-208` |
| First-start build slower than the README said (17 min vs "4-5 min") | README now says about 5 min desktop, much longer on handhelds (this file's commit) | measured 276 s here (half of 8 cores) |
| First-start build under Wine (job object, 68,000 small files) worked on Kessen II: 1062 s, DLLs byte-identical | Same design (job object from `PROC_THREAD_ATTRIBUTE_JOB_LIST`, no build without it, jobs = min(cores-1, free RAM/600 MB)) | `app/first_start_build.cpp:444-543, 1339`; **not run under Wine for Kessen I** |

**Gaps left (none fixable without a Deck):** the first-start build, file picker and message boxes under Proton/gamescope; HTTPS
trust store inside a prefix; speed and sound; whether a non-Deck handheld gets sensible defaults (the Ally gets desktop defaults
unless the GPU-memory rule fires). `recomplauncher.json` already has `internal_resolution` and `renderer` rows.
**Not done on purpose:** a speed estimate. Kessen I's measured baseline is the desktop only (59.3 VBlank/s, 66 s run, 2026-12-21);
no Deck-like CPU imitation has been run for this game (the Kessen II method is in its `docs/steam-deck-plan.md` 1b; it needs launches and the user's yes).

## Tester ask (the user posts it; draft)
> **Steam Deck / Proton test, Kessen I PC.** Any partial answer helps. 1. Device, SteamOS and Proton version. 2. Where the
> folder is and how you started it (Non-Steam game, Game or Desktop mode). 3. Did "Building the game code" finish; how many
> minutes (if not, `logs\build-game-code.log`). 4. Settings you changed. 5. Battle frame rate (F1) and whether sound was clean.
> 6. Attach `logs\kessen1.log`. If the screen stays black or it closes: say which, try `renderer = vulkan` in `kessen1.ini`.
