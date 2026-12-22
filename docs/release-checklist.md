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
