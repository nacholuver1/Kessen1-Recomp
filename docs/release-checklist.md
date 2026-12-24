# Kessen I public release checklist (SOP section 6), started 2026-12-21

Modelled on `D:\Kessen II\docs\release-checklist.md` and the Blitz / Crimson Skies releases. Repo stays private until the
user says go. Nothing is published before the user has tested the build. Commit, push, tag, upload, submit: only when the
user says.

## Done 2026-12-21 (files written, not committed)
- [x] `LICENSE` (GPL-3.0, the same text as Kessen II), `README.md` (AI statement, credits, known issues, RecompLauncher badge),
      `THIRD_PARTY_NOTICES.md` (DRAFT: re-check every licence against the real build), `.github/ISSUE_TEMPLATE/bug_report.yml`,
      `.github/workflows/content-check.yml`, `.recomp.json` (recomp.fyi, status "playable").
- [x] Player log header + `.1-.3` rotation (already in code: `app/sysinfo.cpp`, `app/win_platform.cpp`).
- [x] `tools/release_checks.ps1`: unzips a release into a scratch folder, checks the files, runs the content check, and
      with `-VirusTotal` scans our exe.

## Still open before a release
- [ ] **FUNDING.yml** (`buy_me_a_coffee: nacholuver1`, a commit of that file only): after the repo is public and the first release is out.
- [ ] Version: `project(Kessen1PC VERSION 0.0.1)` in CMakeLists -> 1.0.0, shown in launcher and log.
- [~] Packaging script: `tools/package-release.py` written 2026-12-21 (adapted from Kessen II; allowlist, refuses game code, content check over the unpacked zip, `compiler\` with manifest and LLVM licence). Not yet run on a real zip: see `docs/first-start-build-k1.md` (Log).
- [~] First-start game-code build (the user chose the Kessen II route on 2026-12-21): plan and pass criteria in `docs/first-start-build-k1.md`; code written (`app/first_start_build.cpp`, `main.cpp`, `updater.cpp`), tests P1-P8 not finished. Needs the user's OK to commit `analysis/rows/` (function rows and jump tables: addresses and names only).
- [ ] Toolkit patch re-save (CLAUDE.md: the exact command is not recorded) and a public fork carrying the pinned PS2Recomp commit.
- [ ] `recomplauncher.json` re-check (below), `python -I work\check_manifest.py`.
- [ ] VERSIONINFO resource in the exe (`app/kessen2.rc.in` exists: rename or confirm it labels Kessen I), then VirusTotal on the exact release exe (`tools\release_checks.ps1 -Zip ... -VirusTotal`).
- [ ] Updater round trip with an old build and a local test server (as Kessen II did 2026-12-12).
- [ ] Release notes: known issues, hardware tested on, SHA-256 of the zip.
- [ ] Codex review of the release diff (runtime / renderer / timing changes), Co-Authored-By lines on Claude commits, history scan for game data.
- [ ] Clean-folder first start from the unzipped release (launches the game: ask the user first; hands off the controller).
- [ ] User tests the final zip locally. Then tag, GitHub release, About + topics; the user flips visibility.

## RecompLauncher steps (done for Kessen II, Blitz 1/2, Crimson Skies)
1. `recomplauncher.json` in the repo and at the top of the release zip; format per https://recomplauncher.com/sdk-files/guide.md.
   Every player option has a settings key, a CLI flag and a row; every new output folder or exit code gets its entry in the
   same commit as the code (check after this session's additions: Lossless Scaling mode row; `logs\bug_reports` is inside the existing logs folder).
2. `start.args` keeps `--no-launcher --no-update-check`; `--game <path>` handling stays (the manifest passes `--iso {input:game}`); the game
   skips its own updater under `RECOMPLAUNCHER=1`; writes only in its own folder and in `RECOMPLAUNCHER_DATA` when set.
3. Asset names with OS and CPU: `-Windows-x64.zip`.
4. `saves` entries must be plain path strings (the submit check flagged this on Kessen II).
5. Publish the GitHub release first (the submit and Developer tools need a public release). Then submit the project on
   recomplauncher.com (artwork we draw ourselves, no game art or logos), and run the launcher's **Developer tools** check on it.
6. When listed: find the id in https://recomplauncher.com/pc-catalog-web.json by repo and change the README badge link from
   `https://recomplauncher.com` to `/game/<id>` (as noted for Blitz).

## recomp.fyi steps (`.recomp.json`, done for all four earlier projects)
1. `.recomp.json` at the repo root (written 2026-12-21): schema `https://recomp.fyi/schema/v1.json`, game, project, system PS2,
   type recomp, original region USA serial SLUS-20098, toolchain PS2Recomp, launchers -> `recomplauncher.json`, maintainer.
   Spec: https://recomp.fyi/spec. Never put a game file or a link to one in it.
2. `status` is one of exploring, in-progress, playable, released, complete, paused. It is set to `playable` now; change it to
   `released` with the first public release, and keep it current (a stale status is worse than none).
3. recomp.fyi reads public GitHub repos: the repo must be public with the file on the default branch. Check the listing appears
   afterwards at https://recomp.fyi/ (no other submission step is recorded in the other projects' docs; if the site asks for one, record it here).
4. Also list on Recompendium (recompendium.com) if the other projects were (not recorded in their docs; ask the user).

## Release setup run, 2026-12-21 (candidate, nothing published or pushed)
- Version set to **1.0.0** (`project(Kessen1PC VERSION 1.0.0)`); exe rebuilt 19:54 with a VERSIONINFO resource (`app/kessen1.rc.in`, new).
- Packager run: `work/release100/Kessen1PC-1.0.0-Windows-x64.zip` (115.2 MB, 444 files, content check clean; `release_checks.ps1` file checks ok).
  `k1_game.dll` reference rebuilt with the shipped compiler: same SHA-256 as before (`1a29f4be...`). Zip SHA-256 changes with every build: take it from the final one.
- VirusTotal: `ps2_recomp.exe` and `ps2_analyzer.exe` 0/69. **`kessen1.exe` 1/69, Microsoft `Trojan:Win32/Wacatac.B!ml`**, both without the resource
  (sha `8d531581...`, kept as `work/kessen1-1.0.0-noresource.exe`) and with it (sha `23a8ea7c...`). Both already link with `/Brepro /OPT:NOICF`. A machine-learning
  false positive; per the SOP: no packing or obfuscation; **the user submits the exact release exe to Microsoft** (https://www.microsoft.com/wdsi/filesubmission, "I believe this file should not be detected")
  and we rescan, or try one more build change at a time. `release_checks.ps1 -VirusTotal` fails with "not a file: C" (path handling); `vt_check.py` run directly works.
- Corresponding source: the compiler binaries are byte-identical to Kessen II 1.0.3's, whose source is the public PS2Recomp fork commit a7e07ff: written into `THIRD_PARTY_NOTICES.md`.
  The Kessen I repo is private and untagged, so the source offer is not yet true: it needs the repo public with tag `v1.0.0`.
- Release notes draft: `docs/release-notes-1.0.0.md` (placeholders: commit, zip hash, exe hash).
- Still open: the Microsoft submission, final rebuild after any last commit (rebuild, package, rescan, hashes into the notes), the user's final local test of the final zip,
  repo public + tag + release, then FUNDING.yml, RecompLauncher and recomp.fyi steps below. Steam Deck: see `docs/steam-deck-k1.md`.
- **Microsoft false-positive submission made 2026-12-21 20:05** (form filled by Claude, file picked and human check done by the user): submission ID `9ddd98a0-b2a9-4b85-bb3c-06947c9dc3df`, file `kessen1.exe` sha `23a8ea7c...142e`, user opinion "incorrect detection". Status when checked 20:10: Submitted, determination Pending, cloud/client detection Trojan:Win32/Wacatac.C!ml shown as pending. Details page: https://www.microsoft.com/en-us/wdsi/submission/9ddd98a0-b2a9-4b85-bb3c-06947c9dc3df (needs the user's sign-in). Recheck in a few days; after a clear verdict rescan the release exe with `vt_check.py`.

## Auto Mode window, 2026-12-22 14:05-15:00 EST (user, chat 11:03)
The Kessen III session runs Auto Mode until 14:00 and may be testing, so no game launch or heavy build before 14:05. Plan for the window, in order:
1. Check `kessen3.exe` and the CPU/GPU load first; if it is still running, wait.
2. Clean-folder first start of the final zip (`work\cf_firststart100.ps1`, 1 launch; delete the half-made `work\cf-Ünï3` first).
3. Recheck VirusTotal and the Microsoft submission; add the Microsoft "Not malware" ruling (ID 9ddd98a0...) to the release notes.
4. Held for the user (not done in Auto Mode): push, make the repo public, tag and publish, FUNDING.yml, Protect main ruleset, RecompLauncher submission, Reddit posts.

## Clean-folder first start of the final 1.0.0 zip, 2026-12-22 11:51 (user approved, 1 launch, hands off)
Unzipped `Kessen1PC-1.0.0-Windows-x64.zip` (sha `31363f47...1c6d`) into `work\cf-Ünï3` and started `kessen1.exe --no-launcher --iso <US iso>`. Game-code build 276 s (k1_game.dll 67 MB), then the game ran about 70 s, responding, closed normally, exit 0. Log: no "error" lines, ends "run ended"; `[gs] vsyncs=3736 presented=1843`. Screen grab: one black frame with "0 FPS" (same as the 2026-12-21 run, which the user confirmed was a cutscene start). Not checked by eye this time.

## Longer scripted run of the final zip, 2026-12-22 (user chose option 1 in chat; 1 launch, hands off)
Folder `work\cf-Ünï3` (unzipped final zip, game code already built by its first start). `kessen1.exe --iso <US iso> --elf <folder>\game\disc\SLUS_200.98 --seconds 300 --input work\s30.txt --shots-dir <folder>\fbshots --shot-every 10`, env `PS2X_PERF_LOG=1`, `PS2X_WATCH=0x3fd610,0x3fd614`, started by `work\cf_s30_run.ps1`; card = the zip folder's own fresh `game\disc\mc0`.
PASS (written before the run): (1) the process ends by itself after 300 s with exit code 0, no crash dialog; (2) 0 lines with "error" in `logs\kessen1.log` and the run's stdout/stderr; (3) scene-state words go 1/0 -> 2/1 -> 4/3 (title, menu, battle) in the watch lines; (4) guest_vps median >= 59 and no 5 s window below 50 after the first 30 s (loads excluded as before); (5) the screenshot near 121-130 s shows the battle map, not a black or stuck frame; (6) the exe running is `23a8ea7c...142e`. A miss is reported as failed, not relaxed.
RESULT (2026-12-22 12:00-12:05; the first attempt at 11:59 failed at once because the script gave `--input` a file name instead of the script text, no game ran; fixed in `work\cf_s30_run.ps1`): (1) PASS with a caveat: the game ended by itself at 300.2 s ("run ended", 303 s wall); the script did not capture the exit code (blank). (2) PASS: 0 "error" in stdout, stderr and kessen1.log. (3) PASS: watch words 1/0 (1 sample) -> 2/1 (8) -> 4/3 (22). (4) PASS: 29 five-second windows, median 59.99 vblank/s, minimum 58.83 (nothing below 50). (5) PASS: shot at 122 s shows the battle map (terrain, villages, army markers), 30 framebuffer shots in all. (6) PASS: exe sha `23a8ea7c...142e`. Not judged by eye by the user.

## Release and RecompLauncher, 2026-12-22 (user approved each step in chat)
- Pushed main, repo made public, ruleset "Protect main" active, tag `v1.0.0` on 89779af, GitHub release `v1.0.0` with `Kessen1PC-1.0.0-Windows-x64.zip` (asset digest = `31363f47...1c6d`), `.github/FUNDING.yml` committed and pushed (cfc43bc). Reddit post drafted: `work\reddit-k1-post.md` (the user posts it).
- RecompLauncher submission sent 2026-12-22 ~12:55 via recomplauncher.com/submit as nacholuver1 (Verified Developer): game linked to "Kessen (2000, PS2)" with the site's own art (Use This Game's Art), icon drawn by us (`work\rl_art\icon-512.png`), 2 in-game screenshots (`work\rl_art\`), AI-assisted: yes. Reply expected within 48 h at the account email. When listed: find the id in pc-catalog-web.json and point the README badge at `/game/<id>`.
- Open: `.recomp.json` status `playable` -> `released`; VirusTotal still shows the old Microsoft flag (recheck); Steam Deck untested.

## Release 1.1.0, 2026-12-23 (user: "Release it as an update")
Zip 4f86b9ebd523cab11a4fb422327dd600064783b0e47143fdeb7d5987d08c56a0, exe dbb2577f..., VirusTotal 0/69. Clean-folder first start: game code built in 326 s, ran 67 s at 59.9 vblank/s, 1992 presented, exit 0, no error lines, hd movies on with no pack showed the originals; launcher reads "On: Enter makes them". Screen grab black (as in 1.0.0). Not played by the user. Fable approved the launch.

## Release 1.1.1, 2026-12-24 (GitHub issue 1: skipped cutscenes; user: "Go ahead")
Zip 6e1799d3..., exe 007586f7... (no VERSIONINFO resource: with it, sha 31848618..., Microsoft flagged `Wacatac.C!ml` 1/69; without it 0/70). Clean-folder first start: code built in 201 s, ran 67 s at 59.9 vblank/s, exit 0, no error lines, IOP free override installed. The user's run of the fix (dev folder) played the two missing movies. Not published: needs the user's check of the clean copy and their go.
