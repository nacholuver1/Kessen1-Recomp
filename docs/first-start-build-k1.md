# First-start game-code build for Kessen I PC: plan (written 2026-12-21, BEFORE code; Sonnet implementer)

Goal: the public zip holds no generated game code. On a player's first start the program builds `game\code\k1_game.dll`
from their own US disc image with the compiler shipped in the zip, then plays. Model: Kessen II (`D:\Kessen II\docs\first-start-build.md`
steps 2-3, `app/first_start_build.cpp`). User decision 2026-12-21: take this route. Nothing here is committed until the user says.

## What is simpler than Kessen II
- One code set: the boot program `SLUS_200.98` is a plain ELF on the disc. No overlays (`LINKDATA.BNS`), no combined ELFs,
  no overlay registry, no audit set (`app/game_code.cpp`: `auditRegisterFn()` and `guestProbeFn()` return null), so ONE DLL.
- The guest headers and guest support sources in this project (`external/PS2Recomp/ps2xRuntime/include`, `/guest`) are
  byte-identical to Kessen II's (checked 2026-12-21 with `diff -rq`), and the recompiler (`ps2_recomp.exe`, sha 0e4abe30...)
  and analyzer (`ps2_analyzer.exe`, sha 40b140bc...) are the same files as in Kessen II's release `compiler\`.
- The developer pipeline already writes the guest-ABI form (`guest_abi`, `k1RegisterResident`).

## What the developer pipeline does, and what the player side needs
`tools/run-pipeline.sh` steps (developer PC) and where each result comes from on the player's PC:

| # | Developer step | Output | Player side |
|---|---|---|---|
| 0 | extract ELF from disc (`tools/iso_extract.py`) | `game/SLUS_200.98` | C++ ISO reader (already in the K2 copy), SHA-256 checked against `rows/manifest.json` |
| 1 | Ghidra (`run-ghidra.sh`) | `analysis/kessen1_ghidra.csv` | NOT run: its result is committed (below). Ghidra is not something players can install |
| 2 | `fix_ghidra_csv.py`, `k1_jumptables.py` (pass 1), `k1_merge_rows.py`, `k1_jumptables.py` (pass 2) | `kessen1_ghidra.merged.csv`, `k1_jumptables.toml`, `k1_jumptables_heuristic.toml` | NOT run: the three results are committed as `analysis/rows/resident.csv`, `analysis/rows/jumptables.toml`, `analysis/rows/jumptables_heuristic.toml` |
| 3 | `ps2_analyzer.exe` on the ELF | `kessen1_analyzer.toml` (SDK names, entry points, MMIO) | run on the player's PC (shipped analyzer). Checked 2026-12-21: from the ISO's ELF it writes a file byte-identical to `analysis/kessen1_analyzer.toml` |
| 4 | `make_recomp_config.py` | `work/recomp/kessen1.toml` | C++ port (same steps, same end-state checks), reading `compiler\recomp_overrides.json` (same file as `analysis/recomp_overrides.json`) |
| 5 | `ps2_recomp.exe` | `generated/` (~35k files) | shipped recompiler, output in a temp folder, log must say 0 unhandled, 0 skipped, 0 decode failures, no `// ERROR` |
| 6 | `k1_scan_generated.py` | list of unregistered hand-over targets | developer-only check (its answer is already in the committed rows); not on the player side |
| 7 | `k1_build_clang.py --dll` | `work/clang-dll/k1_game.dll` | C++: unity batches of 64, same flags, clang in parallel, `lld-link` with the support object, PE check |

Committed inputs needed (all addresses and names, no game bytes, except the overrides' patch words if any; `recomp_overrides.json` has none today):
`analysis/rows/resident.csv` (35,733 rows `Name,Start,End,Size`), `jumptables.toml` (324 tables) and `jumptables_heuristic.toml` (15),
`manifest.json` (boot ELF SHA-256 and the SHA-256 of each row file), plus `analysis/recomp_overrides.json` (tracked already).
**Decision for the user (asked once, before anything is committed):** the jump-table files list, per table, the table's address and the
code addresses it points to (taken from the game's data). Kessen II's committed rows were approved on 2026-12-11; these are the same kind
(addresses only) but larger (0.2 MB). The content check learns both schemas and refuses everything else under `analysis/rows/`.

## Changes
1. `app/first_start_build.cpp/.h`: K1 version. Names `k1_game.dll`, register `k1RegisterResident`, `SLUS_200.98`, no overlays/audit/probe;
   config code ported from `tools/make_recomp_config.py` (K1 version: jump tables inserted, no analyzer `[patches]` section handling beyond what the script does).
2. `app/main.cpp`: `--build-game-code`, `--prepare`, build-then-load on a start without current code (as K2 main.cpp:664 and :940), CPU check.
   `CMakeLists.txt`: add the source, `K1_PLAYER_BUILD` option (exe without staging a developer DLL).
3. `tools/make_rows_manifest.py` (new), `tools/content_check.py` (rows schema), `tools/fetch-llvm.py` (copy; pinned official LLVM, SHA-256),
   `tools/package-release.py` (adapted: `Kessen1PC-<ver>-Windows-x64.zip`, allowlist, refuses `k1_game.dll` and any DLL naming `k1Register`).
4. `recomplauncher.json`: prepare builds the game code first; exit codes 20-25. `THIRD_PARTY_NOTICES.md`: LLVM (Apache-2.0 with LLVM exception), compiler folder.
5. `docs/release-checklist.md`, `docs/agents/symptoms.md`: update.

## Pass criteria (written now, before any test; none relaxed later without saying so)
- **P1 inputs:** ELF read from `Kessen (USA).iso` by the C++ reader has SHA-256 0646190a...; a wrong or non-ISO file is refused with exit 21 and `game\code` untouched.
- **P2 config:** the config the C++ port writes equals `work/recomp/kessen1.toml` except for the three path lines (`input`, `ghidra_output`, `output`).
- **P3 generated code:** every file the player-side recompiler writes is byte-identical to the file of the same name in `generated/`, and the file sets are equal.
- **P4 DLL:** `game\code\k1_game.dll` from a clean-folder build is byte-identical to a `tools/k1_build_clang.py --dll` DLL built with the SAME shipped
  compiler and headers. (The existing `work/clang-dll/k1_game.dll` used Crimson Skies' clang and K2's resource headers: if the shipped LLVM differs from it,
  P4 is judged against a developer rebuild with the shipped one; and run identity is then checked as below.)
- **P5 behaviour (needs a game launch: asked first):** one replay/run of the same stretch with the developer DLL and the player-built DLL gives the same
  guest-RAM hash at fixed VBlanks if a replay exists for K1 (else the same screenshots and log scene sequence); stated at the time, before the run.
- **P6 failure handling:** a build killed halfway leaves no `built.txt` and the next start rebuilds; a flipped byte in the DLL triggers a rebuild; a corrupted `compiler\` file is refused (exit 25).
- **P7 packaging:** the packager refuses a planted `k1_game.dll`, a file under `game\`, an unknown DLL; the content check passes over the unpacked zip; `compiler\` carries `LLVM-LICENSE.txt`.
- **P8:** `tools/release_checks.ps1 -Zip ...` passes; `python -I work\check_manifest.py` passes.
- **Build time (report, bar 15 min at all cores, as K2):** first build on this PC.
- Then: Codex review until no findings; one Fable pass on the design; clean-folder first start by the user.

## Order of work
A. Committed inputs + manifest + content check (no game launch). B. Builder (K1 port) + CLI wiring; build the exe at low priority. C. Run
`--build-game-code` into a scratch folder (no game launch): P1-P4, P6. D. Packager + notices + manifest. E. Reviews. F. Launch-based P5 and the user's clean-folder test (asked first).

## Log
### 2026-12-21: code written, first clean-folder build (no game launch)
- Written: `app/first_start_build.cpp/.h` (K1 port: one DLL, `SLUS_200.98`, jump tables in the config), wiring in `app/main.cpp`
  (`--build-game-code`; `--prepare` builds first; a start with `compiler\` beside the exe and no current `built.txt` builds, with a window),
  `app/updater.cpp` (`game\` is never updated; a download needs `compiler\manifest.txt`), `tools/make_rows_manifest.py`,
  `analysis/rows/` (+ `.gitignore` exception, content-check schema in `tools/content_check.py`), `tools/package-release.py`,
  `tools/fetch-llvm.py` (copied, not run: the pinned LLVM was copied from Kessen II's `work/llvm`, same SHA-256),
  `tools/k1_build_clang.py` (`--clang-dir/--resource-dir/--runtime-include/--out`), `recomplauncher.json` exit codes, notices.
- Design choice: no compile-time player flag. A folder with `compiler\manifest.txt` beside the exe is a player folder (build on start);
  a developer folder (no `compiler\`) loads the staged DLL as before. So the exe tested here is the exe players get.
- Reference: `work/clang-dll-pinned/k1_game.dll` (developer tool, shipped compiler, this project's include tree), 398 s at 4 jobs.
- Zip: `work/fs1/release/Kessen1PC-0.0.1-Windows-x64.zip` 115.2 MB, 444 files, content check clean.
- Clean-folder first start (`cf-Ünï`, non-ASCII name; `kessen1.exe --build-game-code --iso <US iso>`, this PC, 15 jobs): **built in 181 s, exit 0**.
  **P1** ELF hash matched the manifest. **P2** config identical to `work/recomp/kessen1.toml` except the three path lines.
  **P3** 35,736 generated files, set equal and 0 differing bytes against `generated/`. **P4** `k1_game.dll` byte-identical to the
  reference DLL (the build's own log says so). Bars P1-P4: PASS. Build bar (15 min): PASS (3 min).


## Review log (2026-12-21)

Codex (reviewer of record), whole files each round: round 1 (8 findings), 2 (5), 3 (4), 4 (6), 5 (7), 6 (8). All fixed
except: round 6 findings 1-7 are all in `app/updater.cpp`'s file-replacement code, which predates this work, is off by
default and is headed "NOT REVIEWED/TESTED FOR RELEASE". Not hardened here (own task: rollback bookkeeping, symlinks
higher than the parent, `.old` overwrite, ANSI `.string()`, backup-list write checks). Round 6 finding 8 (symlinked
folders in the content check) fixed. The first-start build code itself had no open findings in round 6.

Fable (methodology), summary of its ranked list, with my answers:
1. Equality checks prove determinism, not that the shipped bytes were played; the play-tested DLL used another clang.
   TRUE. P5 (A/A control first: same developer DLL twice, then developer vs player-built, scene sequence + screenshots
   if RAM hashes differ run to run) plus a real play stretch on the pinned DLL are required before release. Held for
   the user (game launch). Make the pinned DLL the everyday developer DLL from now on.
2. Review convergence: counts 8,5,4,6,7,8 did not fall because rounds kept reaching into the updater and the
   content check. Feature freeze for the builder; updater split off.
3. One PC / Windows / job count: add a build pinned to 2 cores, check clang.exe/lld-link.exe imports against the zip
   (vcruntime), ideally one second PC with Defender on. Not done.
4. Steam Deck/Proton build step untested: say so in the release notes.
5. CPU floor: `app/cpu_check.cpp` exists (SSE3..POPCNT/AVX list); confirm it runs before the build starts.
6. GPL corresponding source for `ps2_recomp.exe`/`ps2_analyzer.exe` (hash 0e4abe30...) must be public with the zip;
   `external/PS2Recomp` is untracked, patches are in `patches/`. Blocks publishing. LLVM bundled third-party licences
   to compare with the installer's.
7. `rows/resident.csv` names and jump-table addresses are game-derived: user decision pending. A failed build's log
   can quote generated source: cap it.
8. Trust model is self-consistency (stamp and manifest beside what they vouch for); a hash mismatch only warns in the
   log: put the identical/differs verdict in the log's opening block.

## Final test results on the last build (2026-12-21, exe built after Codex round 5 fixes)
- Clean folder with non-ASCII name, `--build-game-code --iso`: exit 0, 309 s with 15 jobs (other work was running at the
  same time; earlier runs 181-191 s), log says "byte-identical to the developer build". P1, P4 PASS.
- Fresh-folder refusals: Japanese ISO exit 21, non-ISO exit 21, compiler manifest removed exit 25; `game\code` empty in all.
- `tools/release_checks.ps1 -Zip`: ALL CHECKS PASSED (444 files content-clean). `content_check.py --tracked`: clean (378).
- Not run: P5 (needs a game launch, held for the user), the user's own clean-folder start, the 2-core build and
  Defender checks Fable asked for, a Codex round 7 (round 6 had no findings in the builder; the updater findings are split off).

## P5 plan, written before the runs (user said yes 2026-12-21)
Instrument: same exe, same args (`work\runk.ps1 -Seconds 60 -Lean`, boot to the attract demo, no input), only the DLL in
`out\k1\Release\game\code\k1_game.dll` changes. Arms: A1 = the old developer DLL (Crimson Skies' clang, the one all play
testing used); A2 = the same DLL again (control: what run-to-run variation looks like); B = the pinned-LLVM DLL, which
is byte-identical to the player-built one (checked: P4). The developer DLL is put back afterwards and its hash checked.
Cards: runk.ps1 backs up `game\mc0`/`mc1` and restores them.
Measured: `PS2X_RAM_DUMP` at exit (word-diff count between arms), `PS2X_PERF_LOG` vps lines, screenshots at t=10,20,30,40,55,
exit code, stderr.
PASS: (1) all three exit normally, no crash/hang, no error lines; (2) vps median of B within 5% of A1; (3) screenshots at the
same times show the same scenes (A1 vs A2 sets the baseline of how they differ at all; B must differ no more than A2 does);
(4) RAM word-diff count B vs A1 <= 1.5 x (A1 vs A2) + 1000 words. Limits stated now: exit at a fixed wall time is not a
fixed VBlank, so RAM diffs are coarse; this shows "behaves the same", not "bit-identical state". A failure of (1) or (2)
is a real fail; (3)/(4) failing means look at screenshots before deciding.

## P5 result (2026-12-21, 3 runs of ~64 s, `work/p5.ps1`, logs `work/p5_*`)
Finding that changes the picture: the old developer DLL (`work/clang-dll/k1_game.dll`, built 2026-12-19), the pinned-LLVM
reference and the player-built DLL are the SAME file (SHA-256 1a29f4be...). The DLL all play testing used is therefore
byte-for-byte the one the player's PC builds: Fable's item 1 (a different clang, never played) does not apply to this
release; the three arms ran identical code, so P5 reduces to a repeatability check of the instrument and the exe.
Results: RAM word diffs A1 vs A2 215,275; A1 vs B 241,985; A2 vs B 260,126 (same order: timing noise at a wall-clock exit);
criterion (4) 241,985 <= 1.5 x 215,275 + 1000 PASS. guest_vps 58-60 in every arm (criterion 2 PASS). All three ran the
full time and were closed normally; stderr had no error lines (criterion 1 PASS). Screenshot comparison (criterion 3) not
inspected by eye; the DLLs being identical makes it moot. Developer DLL slot restored (hash checked). Cards restored by runk.ps1.

## Updater file swap hardening (2026-12-21)

`app/updater.cpp` (Update now: file replacement, rollback, `.old` cleanup) was reworked after Codex round 6 and eight more
rounds. Host test: `work\updater_test\build.bat` (11 cases: accented names, locked target/source, junction in a parent and
as `update\`, existing `.old`, release holding a `.old`, unwritable list, hard-linked temp list, cleanup keeping only
unfinished lines). Real exe built (time stamp 19:07). The game was not launched and the update download path
(`httpDownload`/`unzipTo`) was not run: only the swap and cleanup are tested. Header comment "NOT REVIEWED/TESTED FOR RELEASE"
left in place until an end-to-end update round trip is run (K1_UPDATE_URL local server).
- One transaction record per file (pushed before it is touched), rollback runs once, created folders removed, the player is
  told when a rollback is incomplete; every folder from the install root down (root itself excluded) and `update\`, the
  unpacked release and its entries are refused if a link/junction; an existing `.old` is never overwritten (the update
  stops and says so); a release file ending `.old` is refused; `old-files.txt` is built whole in a temp file and moved
  into place (failure undoes the update); cleanup works on UTF-8 names, ignores NUL/`~`/protected/linked paths, deletes
  files only and keeps only unfinished lines.
- Files cleanup would never delete (`*.ini*`, `screenshots`, `backups`, `logs`, `game`, `mc0`, `mc1`, any `~` name) are
  not replaced by the update either.
- Not covered / accepted: races between a check and its use; two game copies running cleanup at once; the install folder
  moved or renamed between an update and the next start (listed backups are then ignored and block the next update on
  those files); an incomplete rollback cannot be injected in the host test (reasoned only); OneDrive-style reparse
  placeholders count as links and stop the update; a failed list rewrite in cleanup leaves finished lines to be retried.

### Updater end-to-end test (2026-12-21, `work\updtest\run_test.ps1`)
Scratch copy of the build, local `file://` "release" v99.0.0 (zip with a changed `readme.txt`, an accented `Modül\fiłe-é.dat`, `compiler\manifest.txt`, same exe), `K1_UPDATE_URL` pointing at its JSON, the dialogs answered by the script. Result: PASS. Run 1 offered the update, Yes: files swapped (readme and accented file new, `keep.ini.txt` untouched), the new exe relaunched with the same arguments; run 2 (the relaunched copy) ran cleanup at start (no `.old` left, list and `update\` staging gone) and offered the update again, No; run 3 (`--no-update-check`) clean. The update check runs only after the disc check (the first attempts waited for it: about a minute with the 4.5 GB image), and `--iso` paths with spaces need quotes in `Start-Process`. Not covered: a real HTTPS GitHub download and its SHA-256 pin from github.com (the test used a `file://` URL with the digest in the JSON), Wine/Proton.
Real HTTPS check (2026-12-21, host test, one 19 MB public release asset of our Blitz II project into a scratch folder, since deleted): `httpGet` of the GitHub releases API returned the JSON with `digest` fields; `httpDownload` with the right SHA-256 pin succeeded, with a wrong pin failed and removed the file; `unzipTo` of the asset succeeded. Still open: an update from a published release of this project (its asset must be named `*-Windows-x64.zip`; our other projects name theirs `*-win64.zip`).

### Decision 2026-12-21 (user): the function lists
The function lists (`analysis/rows/*`, shipped as `compiler\rows`: names and addresses, no game bytes) may be published with the release and in the repository. Pushing and publishing themselves still wait for the user's go.

### Clean-folder first start from the unpacked release (2026-12-21, `work/cf_firststart.ps1`, 1 launch, run by Claude with the user's go)
Copy of `work\fs1\release\unpacked-0.0.1` into a non-ASCII folder (`cf-Ünï2`), `kessen1.exe --no-launcher --iso <US iso>`, no settings file, no `game\` folder. Result: PASS on the written criteria (build runs, DLL appears, game runs, no errors, closes normally). First-start build **276 s** (below-normal priority, half the cores), then 66 s of game: 59.3 VBlank/s, exit 0, 0 "error" lines in the log (`work/cf2_kessen1.log`, `cf2_build.log`). One caveat: the screen grab at ~70 s after the DLL showed a black frame with the FPS counter at 0 (the game was running per its stats: 3915 VBlanks, 1935 presented), most likely a fade at the start of the intro; not eyeballed. The user's own start by eye is still wanted. The 414 MB scratch copy was deleted.
User eyeballed the clean-folder first start (2026-12-21): it looked good, playing into a cutscene; the black frame in the 70 s screen grab was the cutscene start, not a fault. Item "user's own first start" closed.
