# Kessen I Stage B3, run 2 (second launch, UNMODIFIED code, drivers now on disk)
Date 2026-12-15. Approved: exactly one launch, at most 120 s, automated, hands off. No code/HLE change (no #39 fix). The launch counted; no setup error occurred.

## Setup
- Exe SHA-256 confirmed `8DCAFA3D...975C05` before start. Script `work\run2.ps1` (quoted paths; adds a "first change of picture" screenshot). Output `work\run2\` (stdout.log 113 lines, stderr.log 157 lines, times.txt, shots\). Fresh cwd `work\run2\cwd`. BelowNormal, window 656x487 (640x448 client).
- Memory cards: `game\mc0` and `game\mc1` exist but were EMPTY before and after (0 files); copies in `work\run2\mcbak`; nothing to put back.
- lldb not present; not needed (no freeze).

## Timeline
- Start 18:14:01.75 pid 19716. First change of picture at 9.3 s (`change.png`, black), t10/t60/t100 identical black, t30 differs slightly (file size only). The 118 s watchdog did not end the run by itself; my script closed the window at 120.0 s (normal close, no force), process gone at 120.4 s. No kessen1 process remains.
- Stats line: 117.868 s, vsync=7006 (59.44/s), ee_cycles 34.4e9.

## How far it got
Black screen from the first change onward (no magenta this time; no logo, title or picture). Game code ran at full speed with no crash. A movie stream was started (sceCdStStart lbn 0x9d268, 3 reads, mpeg2video "MVs not available" warnings x4, then nothing more), then the game sat idle: perf shows game_fps=0, vu1_programs=0, gs_packets/s=0, black_frames stuck at 299. Game thread 1 parked at pc=0x39a958 ra=0x374f30 (status=1) in almost every 10 s sample, briefly at pc=0x375818 (status 0) twice. A sceCdSearchFile for `\LINKDATA\ALLDATA.BIN;1` succeeded (lsn 0x167da2, size 0xab68000). GsSetCrt interlaced=1 videoMode=2 was called.

## IOP modules (stderr "[IOP] loaded IRX")
All 10 loaded OK as real IRX on the IOP interpreter: id1 SIO2MAN, 2 MCMAN, 3 MCSERV, 4 PADMAN, 5 LIBSD, 6 MODHSYN, 7 MODMIDI, 8 MODMSIN, 9 KOEIADS, 10 KESSOUND. No "failed to open", no FATAL line, 0 module failures. (stdout shows "load-emulated" for each; stderr shows them loaded as IRX.)

## Recorders (K1_B0_LOG=all)
- cdvdman#39: calls=0, ret0=0, retNonZero=0, bursts=0, timeouts_reached=0 (TIMEOUT-REACHED never printed). #39 was never called, so the 5 s wait was not observed. Baseline still not shown.
- cdvdman#51: calls=0.
- Missing imports: total=0, distinct=0. (perf:iop shows IOP calls/s ~63,000 and iop_busy 0%, i.e. real IRX imports were serviced.)
- Switch: dispatches=0, in_extent=0, out_of_extent=0 => ok.
- Jumps: call=110,840,057, indirect-call=6,927,446, indirect-jump=0, unknown_targets=0.
- vu1 programs=0, xgkicks=0.

## Speed line
guest_vps 47.9 in the first 5 s block (one reanchor, max_late 1011 ms, start-up), then 59.9-60.2 for the rest; host_fps ~59.7; audio_rate ~48000, underruns +0 throughout; black_frames=299 constant after ~25 s.

## First error / what led to it
No error line, no crash, no FATAL stop. The first oddity is the stall after the movie stream start: after 3 stream reads and 4 mpeg2 warnings nothing further is requested, no graphics packets are sent, and the game thread idles (ee 99% "rest"). Not investigated (no code touched). Candidates, as guesses: the movie/stream completion or a sound-driver (KOEIADS/KESSOUND) reply the game polls for; the EE idle loop at 0x374f30; the CPU GS backend not drawn to because no packets were sent.

## Compare with run 1
| | run 1 | run 2 |
|---|---|---|
| Screen | magenta | black |
| IOP modules | 5 stand-ins, MODHSYN failed 57,747x | all 10 real IRX loaded |
| guest speed | 2.9 vblank/s | ~60 |
| #39/#51 calls | 0/0 | 0/0 |
| unknown jumps / out-of-extent | 0/0 | 0/0 |
| crash/FATAL | none | none |
| movie stream | not reached | started, then stalled |

## Next (needs decisions)
Find why the game stops after the movie stream start (read the game's idle loop at 0x374f30 and movie code statically); #39 is still unobserved, so the fix stays unapplied. Any further launch needs approval.
