# Kessen I Stage B1, run 1 (first launch, UNMODIFIED baseline)
Date 2026-12-15. Approved: exactly one launch, at most 120 s, automated, user hands off. No code or HLE value was changed before the run.

## Setup
- Exe `E:\Kessen\k1proj\out\k1\Release\kessen1.exe`, SHA-256 confirmed `52c0f5fc...deea21` before start.
- Script `E:\Kessen\k1proj\work\run1.ps1`. Command line: `--iso "E:\Kessen\Kessen (USA).iso" --elf E:\Kessen\k1proj\game\SLUS_200.98 --seconds 118 --gs cpu --spu2 toolkit`. Env: `K1_B0_LOG=all`, `PS2X_MISSING_TARGET_DIALOG=0`, `PS2X_PERF_LOG=1`. Working directory (throwaway, so memory cards/settings land there): `work\run1\cwd`. Priority BelowNormal. Window 640x448 (656x487 with frame). lldb not available on PATH or under D:\Tools (not needed: no frozen window needing stacks, the game thread stayed alive and the run ended by itself).
- **Attempt 0 did not count**: it died after 1.5 s with "unknown argument (USA).iso" (my script did not quote the path with a space) before any game code ran (`times_failed_setup.txt`). Script fixed, then the one real launch below.

## Timeline (counted launch)
- Start 18:02:19.6 (pid 11328), screenshots at 10.1 s, 30.0 s, 60.1 s, 100.1 s (`work\run1\shots\t10.png ... t100.png`), the game stopped itself at its own `--seconds 118` limit ("--seconds 118 reached, stopping", "run ended"), process gone at 18:04:19.4 (119.8 s total). No forced stop needed. The `kessen1` process list afterwards is empty.
- Exit code: not captured (PowerShell reports empty for a redirected process); the log shows a normal end ("Game thread returned", "run ended"), no crash.
- Logs: `work\run1\stdout.log` (106 lines), `work\run1\stderr.log` (57,897 lines, 4.4 MB; 57,747 of them are the same MODHSYN line).

## How far it got
- Boot ELF loaded and recognised (SLUS_200.98, entry 0x200008, 425,176 code slots from the game DLL). Game code ran. Window opened (raylib/OpenGL, RTX 4070 SUPER).
- Screen: **solid magenta (flat colour, not a game picture) at all four screenshots** (t30/t60/t100 byte-identical; t10 differs slightly, first frames). No logo, no movie, no title.
- The game never got past loading its sound/IOP modules. Sequence from the log: `SifInitRpc` initialised, then module loads from `cdrom0:\MODULES\`: SIO2MAN, MCMAN, MCSERV, PADMAN, LIBSD each "failed to open IRX" (the emulator's file open did not find the file on the disc image) and were answered by the toolkit's built-in HLE stand-ins ("physical IRX unavailable; using registered HLE provider"). Then **MODHSYN.IRX** failed to open and **no HLE stand-in accepts it** ("IOP:load-failed ... no HLE provider accepted the module"). The game retried it **57,747 times** in the run (one line each) and never moved on. KOEIADS and KESSOUND were never loaded.
- EE side: one game thread (id 1) sat at pc=0x39ea50 (return address 0x20921c, entry 0x200008) for the whole run (every 5 s thread line identical). Game speed 2.9 guest VBlank/s (target 59.94): 342 VBlanks in 118.11 s, ee_cycles 1,681,034,442. That is the retry loop, not a freeze: the game kept running.
- The files are on the disc: the ISO directory contains MODHSYN.IRX;1, SIO2MAN.IRX;1, KOEIADS.IRX;1, IOPRP16.IMG;1 (checked by a text scan of the first 40 MB). So the cause is the runtime's file lookup for `cdrom0:\MODULES\...` (all five that were tried failed to open, not only MODHSYN), and MODHSYN is the first one with no stand-in, which turns the failure into an endless retry. Not yet investigated further (no code touched).

## The four recorders (K1_B0_LOG=all, limit 400/category)
| Recorder | Result |
|---|---|
| cdvdman#39 | **0 calls** (ret0=0, retNonZero=0, bursts=0, **TIMEOUT-REACHED never printed**). Never reached: KOEIADS/KESSOUND never loaded. Baseline for #39 is therefore still not shown. |
| cdvdman#51 | **0 calls** (MCMAN is an HLE stand-in here, not the disc's driver). |
| imports (unresolved) | total=0, distinct=0. Note: no real IRX module ran, so no import was ever resolved by the recorder. |
| switch (15 unbounded tables) | dispatches=0, in_extent=0, out_of_extent=0 => ok (none reached). |
| jumps | call=115,580, indirect-call=5, indirect-jump=0, return=0, **unknown_targets=0**. |
Other: vu1 programs=0, xgkicks=0 (no graphics work). Missing-function dialog never needed. The instrumentation itself ran (header `[k1:b0] instrumentation on ...` and all summaries printed), so the recorders are now exercised once.

## Speed line (PS2X_PERF_LOG)
`vsync=14 guest_vps=2.8 host_fps=60.2 black_frames=0 audio_rate=2149 audio_underruns=+4`; 23 such lines through the run, guest_vps about 2.9 throughout (22-23 perf blocks, all the same pattern). Host render loop itself ran at 60 fps (magenta clear colour).

## Result in one line
Baseline run: boots the game code, then stalls at the IOP module load step (MODHSYN.IRX cannot be opened and has no stand-in; 57,747 retries); magenta screen; 0 crashes, 0 unknown jump targets, 0 out-of-extent switches, 0 cdvdman#39/#51 calls.

## Next (needs the user's decision; nothing done)
1. Find out why the runtime cannot open `cdrom0:\MODULES\*.IRX;1` from the ISO (file lookup, sub-directory handling, or the IO root), by reading code, no launch.
2. MODHSYN/MODMIDI/MODMSIN need either working disc access or the physical IRX being loaded; then KOEIADS/KESSOUND load and #39/#51 can actually be observed (a second launch, needing approval).
