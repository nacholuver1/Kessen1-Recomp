# Kessen I symptoms

Source: `docs/stage-a-plan.md` (entry codes in the status column) and `patches/`. Toolkit paths are under
`external/PS2Recomp/`. "User-confirmed" means the user saw or heard it; "run" means a logged test run.

| Symptom in player words | Usual cause, file, function | First cheap check | Status |
|---|---|---|---|
| First start says the game code is missing / "compiler changed" / exit 20-25 | `app/first_start_build.cpp` (build identity vs `game\code\built.txt`, `compiler\manifest.txt`); exit codes in `recomplauncher.json` | Delete `game\code` and start again; read `logs\build-game-code.log` (it says "byte-identical to the developer build" when right); `docs/first-start-build-k1.md` | New 2026-12-21 |
| Stuck or black on the memory-card check after the logo | Card poll returned "busy" forever; `ps2xRuntime/src/lib/Kernel/Stubs/MemoryCard.cpp` (Sync mode 1 now reports running once) | `K1_MC_RUNNING_POLLS=0` restores the old behaviour | Fixed, run 9 (B7g, B7h) |
| Black screen a few seconds after the Koei logo | Game uses thread priority 0, scheduler refused it; `ps2xRuntime/src/lib/Kernel/EeScheduler.cpp` `createThread`, `changePriority` | `patches/b5-priority0.patch` applied? | Fixed for that stage (run 3); watch starvation |
| Menus and title text invisible, music plays | Depth test off (ZTE=0, ZTST=0) treated as "never"; `ps2xRuntime/src/lib/gs/gs_cpu_backend.cpp` | `patches/b8-gs-zte.patch` applied? | Fixed, run 22 (B7w); CPU renderer |
| Freezes on New Game | `sceCdBreak` (cdvdman#39) answered 0, sound driver polls up to 5 s each; `ps2xIOP/src/emulator/imports/iop_cdvd.cpp` | Log shows repeated cdvdman#39; `patches/b9-cdvd-break.patch` | Fixed, run 25 (B7y) |
| Crash about 5 minutes into the first battle | A safe-point yield looked like a function return; `ps2xRuntime/src/lib/ps2_runtime.cpp` `dispatchGuestBranch`, `eeCheckpointDue` | `patches/b10-yield-unwind.patch` applied? | Fixed, run 34 (B7ac) |
| No battle sounds, no voices in scenes; music is fine | IOP timer interrupt never raised, so KESSOUND's queued commands never played; `ps2xIOP/src/emulator/imports/` (`iop_timer_counter.h`, `iop_intrman.cpp`, timer import) | Log shows `[iop:timerirq] delivered`; `PS2X_IOP_TIMER_IRQ=0` turns the fix off; `PS2X_SPU2_LOG` counts key-ons | Fixed, user-confirmed (B7dq-B7dw, B7eh, B7en) |
| Heavy effect scenes crawl and sound breaks up | Software renderer on the game's thread | Log: renderer is `pcsx2`, not `cpu` | Fixed: PCSX2 renderer is default (B7ae, B7ah) |
| Screen-door mesh in fog | The PS2's 4x4 dither, faithful to the console; PCSX2 `Dithering` | Setting `dithering = off` | Option added, default original (B7du, B7ec) |
| Fine vertical streaks in mist, widescreen, high internal resolution | Downscaling the dithered picture 2:1 or more in one step; `external/kzgs/src/kzgs.cpp` `PreHalve` | Lower internal resolution; `KZGS_NO_PREHALVE=1` = old behaviour | Fixed in A/B runs (B7fe-B7fg); user eye test pending; one window ratio only |
| Flat dark-blue band at the right edge in a Raid close-up (16:9) | Background-tile narrowing caught battle rectangles; `app/wide2d.cpp` `pillarboxTiles` | `K1_W2D_OFF=1` | **Implemented, not validated** (B7fa): close-up not reached by any script |
| Grey wedges at the sides of the battle map (widescreen) | Terrain culled against a separate 4:3 matrix; `app/k1_overrides.cpp` (hook on 0x288A00) | Log: "terrain cull matrix ... scaled" | Fixed, run 85 (B7as, B7av) |
| Menus and HUD stretched in widescreen | 2D drawn for 4:3; `app/wide2d.cpp` | Setting `wide_2d` | On by default since 2026-12-20 (user's play: save, memory card and battle screens looked right, B7hh-B7hj); existing ini files keep their value |
| One processor core pegged in menus and play | Main loop spins waiting for VBlank; `app/k1_overrides.cpp` (hook on 0x208098) | `--no-idle-skip` | Fixed, runs 76-79 (B7ao) |
| Sound silent with the PCSX2 sound engine | PCSX2 SPU2 shows no voices on in K1 | `--spu2 toolkit` | Open; toolkit engine stays default (B7al) |
| HD Movies twitch or flicker light/dark; faint grid on faces | `app/hd_movies_play.cpp`; cause not settled | Setting `hd_movies = off` | Unresolved; dropped, launcher row hidden (B7ek-B7eu, B7fj) |
| Red triangle above an officer's eyebrow (war council) | Unknown | Record `K2_GS_TRACE` at once if seen | Not reproduced, parked (B7ev) |
| Very dark screen during a special move | Unknown, may be the game's own effect | Compare with PCSX2 | Unverified (B7dl, B7fg) |
| Short sound gap about 15 s into the opening in test runs | The scripted Start press cuts the movie | Run without the press | Explained (B7al) |
| Intro video jumps wider than 4:3 and back | `app/player.cpp` movie hold (stall or gap between clips) | `[kessen1] picture box` lines in the log; `K1_TEST_STALL=600:800` | Fixed 2026-12-19: hold 90 guest VBlanks (B7ft-B7fv); user eye test pending |
| Sound hiccup as the intro starts | host ring `ps2_audio_stream.cpp` (40 ms start reserve, brief guest stall) | `K1_AUDIO_LOG=1`: `[audio] dry` times | Fixed 2026-12-19: start reserve 100 ms (B7fw-B7fz); user ear test pending |
| Officer missing head, arms, legs, horse (hollow armour) | Resident compressed model damaged by an unknown stray write (`0x010F0F0F`, model #52); decompressor stops early | `python -I work\collapse\compcheck.py <iso> <capture>.ram` on an F9 capture | Open: writer unknown (B7gj); CAUSE FOUND (B7gq): runtime's RPC server descriptor at 0x01F10000 is inside game data; SifCallRpc copies sound commands to a garbage server->buf |
| Cavalry lances stretch into long dark bands (Yi's troops) | runtime `sceMpegCreate` wrote into model 119's compressed copy (MPEG.cpp fixed addresses); VIF stream breaks | `work/lance/scan119.py` on an F9 RAM capture | Fixed (B7gv, b14): play test 2026-12-19, Yi's charge drawn normally, model = disc (B7gz) |
