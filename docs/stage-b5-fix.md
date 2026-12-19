# Kessen I Stage B5: accept thread priority 0 (build only, NO launch)
Date 2026-12-15. Nothing was started. Follows `stage-b4-stall-analysis.md` (hypothesis 1, ~85%).

## Rule and evidence
- The game itself: it was built for a real console and passes initial priority 0 to its two CreateThread calls (0x3754f4, 0x375548) and uses `RotateThreadReadyQueue(0)` to yield to equal-priority threads; the main thread runs at priority 0 in our scheduler too (EeScheduler.cpp:305). A game that works on hardware would not depend on a call that always fails.
- PCSX2 (`external\pcsx2`) does not implement CreateThread/ChangeThreadPriority itself: it runs the real BIOS kernel, so its source has no priority check to cite. The rule used (reject only < 0 or > 127) is the one named in the task, matching ps2sdk's documented range 0..127 (0 = highest) from memory; NOT verified from a local source file. If the first run shows CreateThread still failing, re-check against a real kernel doc.
- Scheduler audit (no change needed): queues are `std::array<deque,128>` indexed directly by priority (ee_scheduler.h:265/414), so index 0 is valid; no `prio-1` arithmetic exists (grep); `selectReady` scans from queue 0; `hasReadyAtOrAbovePriority` clamps to 0..127 and loops p=0..last; preemption uses `readyThread.currentPriority >= running->currentPriority` (line 1967), so an equal-priority new thread does NOT preempt main and runs when main yields (`rotateReadyQueue`, which already accepts 0 and means "own priority"); internal dispatcher threads already use priority 0 (line 1836), so queue 0 with several threads is already exercised (K2). K2 behaviour changes only for a game that passes 0, which K2 never did.

## Diff
`patches\b5-priority0.patch` (two lines: `priority < 1` -> `priority < 0` in createThread ~666 and changePriority ~944). Earlier logging changes (Thread.cpp, MPEG.cpp, env-gated) stay as in `patches\b0-fork-changes.patch` / b4 notes; the fork copy has no usable git repo, so the patch was written by hand.

## Build
`work\b0\run_low.bat work\b0\build_exe.bat work\b0\build_b5.log` (low priority, half cores): 1 file recompiled, linked, 0 errors. `kessen1.exe` 6,872,576 bytes, 2026-12-15 18:36:33, **SHA-256 `ed20b3dca2ec70393afc8a027e0033bb6f9b5668d50c3984fe3b0ca4308265d8`** (previous `AFAD30A6...0E6F`). Never started.

## Test run (needs the user's approval; not run)
One run, ~40 s, hands off the controller (automated). From `E:\Kessen\k1proj`, same options as B0 section 5:
`set K1_THREAD_LOG=1 & set K1_MPEG_LOG=1 & set K1_B0_LOG=all & set PS2X_MISSING_TARGET_DIALOG=0 & set PS2X_PERF_LOG=1 & out\k1\Release\kessen1.exe --iso <K1 disc image> --elf game\SLUS_200.98 --seconds 40 --gs cpu --spu2 toolkit`
Expected lines before the run:
- `[k1:thread] CreateThread entry=0x3756f0 ... prio=0 -> 2` and `entry=0x376248 ... prio=0 -> 3` (positive ids, no -403), then `StartThread` with those ids.
- `[k1:mpeg] sceMpegGetPicture call #1, #2, ...` (previously none); DemuxPssRing continues beyond 3 CdStRead reads; fewer/no repeated audio refusals.
- `gs_packets/s > 0` and `vu1 programs` nonzero in the perf line; thread dump lists ids 1, 2, 3.
## If the first picture shows nothing: ranked next suspects (from b4)
1. Audio start (0x375d40 -> 0x374948/0x374998, RPC to KOEIADS/KESSOUND on the IOP): audio never starts, ring keeps refusing, loader stalls again (~8%).
2. sceMpegGetPicture details: a2=0x4B0 (640x480 macroblocks), 1.2 MB destination buffers, picture format/size in the HLE written for K2's 640x352 (~5%).
3. Vblank parity wait 0x377700(1) vs our sceGsSyncV return (~2%); also decoder-thread handshake flags at -0x54DC/-0x54EC with vblank handler 0x377660.
