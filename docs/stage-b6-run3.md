# Kessen I Stage B6, run 3 (priority-0 fix build, one launch)
Date 2026-12-15. Approved: exactly one launch, ~40 s, automated, hands off. No setup error; the launch counted. Exe SHA-256 confirmed `ed20b3dc...8265d8` before start. Script `work\run3.ps1`, output `work\run3\` (stdout.log, stderr.log, times.txt, shots\, cwd, mcbak). Env: K1_THREAD_LOG=1 K1_MPEG_LOG=1 K1_B0_LOG=all PS2X_MISSING_TARGET_DIALOG=0 PS2X_PERF_LOG=1. BelowNormal, window 656x487. Memory cards: game\mc0 and mc1 empty before and after (backup in work\run3\mcbak, nothing to restore). lldb not needed (no freeze). The game stopped itself at --seconds 38 (exit clean); no kessen1 process remains.

## Timeline (wall clock from start 18:38:18.8)
- 0-3.8 s black. 3.86 s first change: bright flare on grey (change.png). 5.1 s: "KOEI PRESENTS" logo (t5.png). From <=10 s: all-black picture, byte-identical at 10, 15, 20, 25, 30, 35 s.
- Run stats: 38.09 s, vsync=2216 (58.18/s; 48 vps in the first 5 s with 2 reanchors, max_late 935 ms, then 59.2-60.1), ee_cycles 10.89e9. Clean exit, no crash.

## On screen (screenshots)
- change.png: flat grey picture with a bright white-red star-shaped lens flare in the middle (the game's own movie/intro).
- t5.png: light grey background, black "Koei" ellipse logo with a red dot and the words KOEI PRESENTS. A few stray white speckles near the logo edge (decode noise). This is the first real picture ever shown by the port.
- t10..t35: pure black, all identical.

## Threads
- CreateThread entry=0x3756f0 stack=0xdd0d80 size=0x800 prio=0 -> 2; StartThread id=2 arg=0 known=1.
- CreateThread entry=0x376248 stack=0xdd1580 size=0x5000 prio=0 -> 3; StartThread id=3 arg=0xdd98d8 known=1 (the mpeg object).
- Fix confirmed: both calls succeed with positive ids (run 2 had -403).
- Thread dump (K1_THREAD_LOG, 3 samples, ~10 s apart, only id=1 listed): id=1 status=0 prio=0 pc=0x208098 then 0x208238 twice (ra=0x208270, entry 0x200008). Ids 2 and 3 are not listed in these dumps (not explained; may have ended or the dump only lists some). Main thread is advancing/polling, in a different place than run 2 (0x39a958/0x374f30).

## sceMpegGetPicture / stream
- Calls logged: #0..#7 and #100 (log prints the first 8 then every 100). Last logged #100, no #200, so the total is between 101 and 199. All use mpeg=0xdd98d8 dest=0x20a952c0. #0 came right after the first stream read; #100 before ~4 s.
- sceCdStStart lbn=0x9d268; 32+ sceCdStRead of 16 sectors up to lbn 0x9d458 (run 2: 3 reads). Stream buffer full (buffered=64) from about the 5th read on.
- Stream callback refused packets #0-#7 (type=3, len=4077; the log cap is 8). DemuxPssRing: from call #500 to the last (#26500) backpressured=1 offered=0, i.e. the stream sits full, nothing consumed. "MVs not available" decoder warnings throughout (also in run 2, harmless on first frames).
- Reads stop at lbn 0x9d458 around 4-5 s; the picture is then gone by 10 s.

## Perf (steady state after ~10 s)
- game_fps=0, gs_packets/s=0 in every block. vu1_programs/s 0 (first 4 s), 4517 (~9 s), then ~6700/s (total vu1 programs=209,620, xgkicks equal, budget_stops 0). So VU1 runs and kicks, but nothing reaches the GS packet counter and no frame is drawn by the game's renderer; the logo/flare came from another path (movie output).
- ee: rest 95-98%, idle 28-42% (the EE thread is mostly waiting), iop busy 0-1%, audio_rate ~48000, underruns +2 in the first block, then 0. black_frames: 23 (4 s), 228, 282, 300, 298, 295, 298 per window; dispfbp changed 0x0 -> 0x8c after ~25 s (display buffer set, still black).
- IOP: all 10 IRX loaded, perf:iop calls/s 68k-134k (real IRX services alive, thevent imports seen); sound/IO threads respond (iop_busy ~0 because they are waiting, not stuck on errors).
- Memory card: stdout shows 944 repeated "[MC] GetInfo port=0 type=2 free=8192 format=1 / Sync cmd=1 result=0" pairs (new vs run 2): the game is polling the card in a loop, no files created.

## Recorders
- cdvdman#39: calls=0, ret0=0, retNonZero=0, timeouts_reached=0 (no TIMEOUT-REACHED). #51: calls=0.
- Missing imports total=0. Switch: dispatches=0, out_of_extent=0 => ok. Jumps: call=420,727,109, indirect-call=26,864, unknown_targets=0. No FATAL/error line. IOP load results: ids 1-10 all loaded OK (SIO2MAN, MCMAN, MCSERV, PADMAN, LIBSD, MODHSYN, MODMIDI, MODMSIN, KOEIADS, KESSOUND).

## First stall and what led to it
No error. Sequence: threads 2/3 start -> stream start -> movie decodes ~100+ pictures (flare, Koei logo) -> picture ends/black by 10 s, stream ring stays full and un-drained, no more GetPicture after <200, game thread polls the memory card ~944 times and idles; no gs_packets, no title screen within 38 s. Unknown (not read in code): whether the black after the logo is a legitimate fade-out/pause before the next scene or a stall; the card polling loop (GetInfo type=2 format=1 result=0 repeatedly) and the full audio-type stream ring are the visible leads.

## Compare with run 2
| | run 2 | run 3 |
|---|---|---|
| CreateThread | failed -403 | ids 2, 3 |
| GetPicture | none | ~100-199 |
| Stream reads | 3 | 32+ |
| Screen | black only | flare + Koei logo, then black |
| gs_packets/s | 0 | 0 |
| vu1 programs | 0 | 209,620 |
| Main thread idle pc | 0x39a958 | 0x208238 |
| #39/#51, missing imports, unknown jumps | 0 | 0 |

## Next suspects (ranked, guesses)
1. Why the stream callback keeps refusing audio packets (type 3): audio start via KOEIADS/KESSOUND RPC (b5 suspect 1) - ring stays full, loader likely waits for the movie to finish.
2. Memory-card polling loop (GetInfo/Sync repeated): the game may be waiting for a card state/result it never gets (e.g. format/type values, async completion).
3. Movie end handling (picture count ~100+, end-of-stream mark) - check what the game expects after the last picture.
