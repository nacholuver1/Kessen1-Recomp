# Kessen I compared with the other four recomp projects (2026-12-21, read-only survey)

Sources: Kessen I read in its own code (`app/`, `recomplauncher.json`, `docs/`); the four others read by three
subagents (Kessen II; Blitz 1 + 2; Crimson Skies), whose reports are summarised here. "code" = read in source,
"docs" = read in README/manifest/docs only, "grep" = header or search only. Nothing was run, built or changed.
Caveat: the other-project rows carry the subagents' own evidence labels; I did not re-open their files.

## Status after the user's go-ahead (2026-12-21: items 1-8 and 10; 9 cheats skipped)
Built (exe 17:38, builds clean; NOT launched, nothing committed): 1 paperwork (README, LICENSE, THIRD_PARTY_NOTICES draft, issue form,
CI content check, `.recomp.json`, `docs/release-checklist.md` with the RecompLauncher and recomp.fyi steps; FUNDING.yml waits for the public release);
2 "Make Bug Report" launcher row (`app/bug_report.*`); 3 "Lossless Scaling mode" launcher row + env wiring (runtime already had it; untested in game);
4 first-start resolution by graphics-card memory (`winGpuDedicatedMB`, only lowers the default); 5 F8 key list on screen (a key list, not a full options panel);
6 `tools/release_checks.ps1` (unzip, content check, optional VirusTotal; clean-folder start stays manual); 7 hold Ctrl+Alt 3 s twice to quit;
8 shader cache already exists (`cache\` beside the exe, kzgs) and is now a manifest folder row; 10 manifest rows (Lossless Scaling mode, shader cache).
Needs a play test: items 3, 4 (first start with no ini), 5, 7 and the bug-report row.

## 1. Feature table

Portability: G = generic (no game addresses), K = needs K1 addresses, R = needs research. Effort S/M/L.

| Feature | Who has it (evidence) | Kessen I today | Port | Effort | Risk | Player value |
|---|---|---|---|---|---|---|
| Internal resolution 1-8x, AA, aniso, sharpening, fine depth | K2 (code/docs) | **yes** (settings.h, manifest; F3/F4 live resolution, code) | - | - | - | - |
| Widescreen Hor+ and wide 2D | K2, CS, B1/B2 | **yes** (wide2d.cpp, default on) | - | - | - | - |
| Aspect list incl. 4:3, movies bars/zoom | K2 (code), CS `original_aspect` | **yes** (`aspect`, `movies`) | - | - | - | - |
| FPS counter key | K2 F1, CS F2, B F3 | **yes** F1 (player.cpp:482, code) | - | - | - | - |
| Screenshot key, no overlay | K2/CS/B F12 | **yes** F12 (player.cpp:504, code) | - | - | - | - |
| Alt+Enter window toggle | K2 | **yes** (player.cpp:480, code) | - | - | - | - |
| Keyboard+mouse as pad, rebind, rumble | K2 (code), CS | **yes** (mouse_pad.cpp, settings.h keys/pad) | - | - | - | - |
| Reset Settings row | K2, CS | **yes** (launcher.cpp kReset, code) | - | - | - | - |
| Player log header + 3-log rotation | K2, CS, B2 | **yes** (sysinfo.cpp, win_platform.cpp:161, code) | - | - | - | - |
| Steam Deck first-start preset | K2 | **yes** (settings.cpp:240, code) | - | - | - | - |
| Card backup, save import, disc finder | K2, B (save backups) | **yes** (settings, card_import.cpp, disc_finder.cpp) | - | - | - | - |
| Updater (SHA-256), manifest | K2, CS, B | **yes**, updater built; manifest present with `check_manifest.py` | - | - | - | - |
| CPU (AVX2) check at start | K2 cpu_check | **yes** (cpu_check.cpp) | - | - | - | - |
| AI/HD pictures, movies, battle textures, button icons, sharp HUD | K2, CS | **yes** (all, see plan B7) | - | - | - | - |
| Present-new-only (frame-generation tools, e.g. Lossless Scaling) | K2 (docs: `present_new_only` setting + manifest row) | **partly**: ini key read/written, labelled "not used in Kessen I"; no launcher row; gs_pcsx2.cpp:804 comment says K1 hook exists but unverified | G | S-M | low (off by default) | medium: smooth 60 on 30 fps battles for people who own the tool |
| In-game pause / quick option overlay | B1/B2 (F1 menu, code) | no | G | M | low | medium |
| In-game note + "Quit to desktop" box | CS quit_box (code) | no (notes exist: `note()` used for F3/F4) | G | S | low | low |
| Cheats (health, money, etc.) and hotkeys | CS cheats.cpp, F5-F10 (code); B2 "unlock all extras" (docs) | no (grep: none in app/) | K | M-L per cheat | medium (save corruption; SOP: answer on reads, never write) | medium-high: strategy game, players like unlock/gold |
| Key macros | CS maneuver.h | no | K | L | medium | low for K1 (no chained moves) |
| Language choice | CS (docs) | no (US disc only; undub survey exists) | R | L | high | low |
| Hardware check + "30 fps recommended" bars | B2 blitz_spec_check.cpp (code) | partly: AVX2 check only; Deck preset | G | M | low | low-medium: K1 has no 30 fps mode, so only a "lower resolution suggested" message makes sense |
| Auto-suggest internal resolution by GPU | (SOP hardware check idea) | no | G | S-M | low | medium for weak PCs |
| Bug-report bundle (logs + settings zipped, user name hidden) | B2 `--blitz.bug_report`, launcher row (code) | partly: F9 capture and logs exist; no one-click zip | G | S | low | medium (makes player reports easy) |
| Crash dump folder | B2 (docs) | no (freeze recorder exists) | G | M | low | low |
| FSR1 upscaling | CS (docs), B1/B2 present_effect | no, but PCSX2 4x-8x + sharpening already covers it | G | M | low | low |
| Persistent shader cache | B2 (cache\ folder), CS (memory only) | unknown (PCSX2 GS under D3D11/12/Vulkan; not checked) | R | S to check | low | low-medium (first-start stutter) |
| Quit hold shortcut (Ctrl+Alt / Back+Start) | CS (code) | no | G | S | low | low |
| Keyboard on any port / HOTAS | CS | no, N/A (K1 is 1-2 player) | - | - | - | none |
| Smooth 60 interpolation | K2 | dropped | - | - | - | - |
| Far soldiers | K2 (K2 addresses) | ini key, "not used in Kessen I" | R | L | medium | medium, needs research (deferred) |
| Japanese voices | K2 jp_voice.cpp | survey only (docs/undub-survey.md); settings key exists | R | L | high | medium |
| Stereo 3D / OpenXR | CS | no | R | L | high | niche |
| Release docs: LICENSE, THIRD_PARTY_NOTICES, README (AI statement), issue forms, FUNDING.yml, CI content check | K2/CS/B all (docs) | **none present** (see section 3) | G | S | low | needed to publish |

## 2. Top 10 easy wins, by value per effort

1. **Release paperwork** (README with the AI statement, GPL-3.0 LICENSE, THIRD_PARTY_NOTICES, bug-report form, FUNDING.yml). S, no code. Nothing can be published without it. Copy structure from Kessen II (same toolkit and licence).
2. **One-click bug-report bundle** (launcher row packs newest logs and settings, user name masked; from Blitz 2). S. Makes players' problem reports usable.
3. **Frame-generation mode ("present new pictures only")**. The setting already exists in the ini; needs a launcher row, a check that the hook is really wired in K1, and a log line counting new pictures per second. S-M. Lets Lossless Scaling owners get 60 fps visuals without touching game logic (the 60 fps unlock stays dropped).
4. **Recommended-resolution message at first start** (measure the graphics card, suggest 2x/4x). S-M. Helps weaker PCs; extends the existing Steam Deck preset.
5. **In-game options/help overlay** (F-key opens a small panel: resolution, sharpening, widescreen, counter, key list). M. Players need not go back to the launcher; the F3/F4 notes already exist.
6. **Clean-folder first-start test script + VirusTotal script run** (`vt_check.py` exists in D:\Tools\ai-home; Wacatac lesson: a VERSIONINFO resource, `kessen2.rc.in`, is already in app/). S. Required before release, avoids a flagged exe.
7. **Quit-to-desktop shortcut and on-screen notes** (from Crimson Skies). S. Convenience for controller players.
8. **Check whether PCSX2 keeps a shader/pipeline cache across runs**; if not, turn it on and add a manifest folder row. S to check. Cuts first-battle stutter.
9. **Gold/ally/unlock cheats with hotkeys** (Crimson Skies pattern: off by default, answer on reads, never write to the save). K needs addresses and trace runs, M per cheat; start with one (e.g. gold) only after the user asks.
10. **Manifest tidy**: add rows for present-new-only, F-key help text, a Screenshots/Logs folder (check_manifest.py already exists). S.

Not recommended (low value or already dropped): key macros, language choice, HOTAS, stereo 3D, FSR1 (PCSX2 upscaling covers it), smooth-60, 60 fps unlock.

## 3. Release readiness (global rules section 6)

| Item | Status in K1 (checked 2026-12-21) |
|---|---|
| Plain LICENSE | **missing** (release must be GPL-3.0: PS2Recomp and PCSX2-derived code are linked in; CLAUDE.md says so) |
| THIRD_PARTY_NOTICES | **missing** (SMAA, FFmpeg LGPL, raylib, ImGui, rlImGui, xxHash, Real-ESRGAN, VENDORED.txt credits) |
| README with AI statement, credits | **missing** (no README at all) |
| Bug-report issue form, `.github/` | **missing** (no .github folder) |
| FUNDING.yml | **missing**; add only after repo public and first release, per rules |
| Content-check hook | present (`tools/content_check.py`, `tools/hooks/sop_guard.py`); no CI workflow (K2 has `content-check.yml`) |
| recomplauncher.json | present, 25 settings, `check_manifest.py` passes (per plan B7hj); re-check the new Battle Textures group |
| Updater | built (`app/updater.cpp`); round trip against GitHub not tested per K2 plan |
| Player log header + rotation | present |
| VirusTotal scan of release exe | not done; script available |
| Clean-folder first start | not done for a release zip (earlier note: first start without `--iso` exits 21 "no disc image"; check the first-run flow) |
| Packaging script (zip with manifest at top) | not found in tools/ (unverified) |
| Toolkit patch re-save before release | CLAUDE.md: exact command not recorded; must be sorted before a source-matching GPL release |
| Release notes with known issues and hardware | none yet (known issues: title menu 1-frame twitch, banners/intro stills not HD, intermittent opening-movie stall under load, silent PCSX2 SPU2) |
| Codex review of runtime changes | done per plan; keep for any new code |

## 4. Notes on evidence quality
- Kessen II, Blitz and Crimson Skies rows come from subagent reads; "not found" means the grep found nothing, not proof of absence.
- Blitz log rotation unverified (probably SDK side). Crimson Skies `system_info.cpp` read for header only.
- Present-new-only in K1 is the only "partly" whose state I could not confirm in code: confirm before promising it.
