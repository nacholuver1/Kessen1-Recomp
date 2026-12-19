# Kessen II port: reuse inventory for a possible Kessen I (PS2, Koei, 2001)

Surveyed 2026-12-15, read-only, from `D:\Kessen II` (K2). Paths below are relative to it unless marked `KB` =
`D:\Tools\ai-home\recomp-references\kb\`. Cites: `file:line` or `doc section`. **(guess)** = my inference, not read in a doc.
Nothing was launched or modified. Big docs (plan.md 304 KB, interpolation-progress.md 383 KB) were grepped by heading only.

## 1. Architecture on one page

**Toolkit.** PS2Recomp (ran-j, GPL-3.0), our fork `external/PS2Recomp` (branch `kessen2-next`, 249 commits; upstream main
ccc1655f + cherry-picked upstream PRs #412 #376 #312 #418 #306 #305 #303 #437 #297 + our fixes; `CLAUDE.md:47-57`,
`THIRD_PARTY_NOTICES.md:9-38`). GPL-3.0 carries to the project (`CLAUDE.md:34`). Fork pieces: `ps2xAnalyzer`, `ps2xRecomp`
(recompiler), `ps2xRuntime` (EE runtime, scheduler, memory, DMA, HLE of Sony libs), `ps2xIOP` (R3000 interpreter that runs
the game's real IRX modules inline on the EE thread, no BIOS; `KB consoles/ps2.md:11`).

**Per-chip handling** (each behind a switch, old path kept; `KB consoles/ps2.md` section 10 "House rules"):
| Chip | Handling | Where |
|---|---|---|
| EE (R5900) | Static recompile of the ELF; one host "GameThread" runs guest code with checkpoint-based cycle accounting and scheduler (`EeScheduler.cpp`). Unresolved `jr/jalr` go through a dispatch table. | `generated/`, fork `ps2xRuntime` |
| VU0 | Macro mode recompiled inline; micro mode (VCALLMS) via PCSX2 microVU0 (`kzvu0Call`); `PS2X_VU0_JIT=0` = toolkit interpreter; `PS2X_VU0_VERIFY=N` compares both (`docs/plan.md` "Profiler and three speed fixes"; `app/vu0_ps2.cpp`) |
| VU1 | PCSX2 microVU through `external/kzvu` (7.7x faster than toolkit; `KB ps2.md:73`). VIF1 chain sends are flattened into one self-contained byte block and handed to a **VU1 worker thread** (`PS2X_VU1_THREAD=1`, `app/vu1_microvu.cpp` `streamHook`; `docs/interpolation-feasibility.md` "Verified in code") |
| GS | PCSX2 hardware GS via `external/kzgs` (D3D11/12/Vulkan), `--gs pcsx2`, fed every GIF packet + VBlank + the HLE GS stubs' register writes as A+D packets (`app/gs_pcsx2.cpp`, fork `runtime/ps2_host_gs.h`; `KB ps2.md:74`). Frame is scaled on GPU to the window box before readback (default, `CLAUDE.md:83`) |
| IOP | Game's real modules (KOEISND.IRX, LIBSD, MODHSYN, MCMAN, PADMAN, SIO2MAN ...) on the fork's IOP interpreter, run inline; poll-loop fast-forward (`PS2X_IOP_POLL_SKIP`, b529546) is mandatory (`CLAUDE.md:68-70`) |
| SPU2 | Toolkit SPU2 by default; PCSX2's SPU2 via `external/kzspu2` (`--spu2 pcsx2`) has reverb, now the default option for "Sound engine" (`docs/plan.md` "Sound engine setting"; `app/spu2_pcsx2.cpp`) |
| Movies | libmpeg HLE in the fork (callbacks run in the demux call, 0 = offer again; end on sequence end code; `KB ps2.md:75,79`); host decodes MPEG2 with FFmpeg DLLs |
| Memory card | libmc HLE writing to `mc0/mc1` folders, saves written via temp + rename (fork 0dc870b); `app/card_import.cpp` imports PCSX2 cards/.psu |

**Overlays.** LINKDATA.BNS holds 114 `MWo3` overlays (Metrowerks). Each is recompiled as its own set with a symbol prefix
(`ovlNNN_`) and own table (fork keys `symbol_prefix`, `table_register_function`, `table_end_min` from Tzeentchnet's #438
prototype + `setOverlayResolver`, fork 0caa98f). `app/overlay_manager.cpp` reads the MWo3 header in guest memory at the slot
on every lookup, so no loader hook is needed (`overlay_manager.cpp:1-18`; `docs/research.md` "Overlay swapping").

**Hot-path design (the known limits).** Game thread ~14.5 ms per 30 fps frame typical, 22 ms slowest tenth; VU1 worker 23%
median (`docs/performance-architecture.md` section 2). Game is gated at 2 VBlanks/frame and builds into two 1.5 MB packet
buffers (`docs/interpolation-feasibility.md`).

**"Second engine" (not a second GS).** There is no dual-GS. What exists is a **second VU1 engine for in-between pictures**:
`k2_engine2.dll` = `app/fig_replay.cpp` + its own copy of kzvu, own thread, switch `K2_FIG_ENGINE2=1`; existing renderer is
the untouched fallback (`docs/second-engine-plan.md` "Shape", conditions 1-8). Reason: `external/kzvu/shim/KzvuShims.cpp`
keeps static globals so two in-process instances are impossible, hence a separate DLL (`docs/r3-architecture-note.md`
Fable answers item 6). Result: Smooth 60 (30 Hz sim, 60 pictures/s) became a default-on setting; 25,814 in-betweens shown
in a 20-min session, 0 fallbacks (`second-engine-plan.md` "U2"). Pipeline: capture VIF1 send N and N+1 -> `fig_interp.cpp`
finds figure-part matrices in the flattened send, pairs them, blends -> replay on engine 2 -> `fig_present.cpp` injects
the picture into the displayed GS buffer at the middle VBlank. Costs ~+1 frame latency (`r3-architecture-note.md`).

**Launcher + first-start build.** `app/launcher.cpp` (themed, settings rows, manifest `recomplauncher.json`), updater
`app/updater.cpp`. Public zip contains **no generated code**: first start (`app/first_start_build.cpp`, 2157 lines, one process,
no Python) extracts the boot ELF + overlays from the user's ISO (`app/boot_elf.cpp`, `disc_finder.cpp`), checks hashes against
committed `analysis/rows/manifest.json`, runs the shipped recompiler on committed function rows, compiles with shipped Clang -O2
into 3 DLLs (`kessen2_game.dll`, `kessen2_overlays.dll`, `kessen2_audit.dll`), loads them. 246-250 s on 16 threads; later
starts 251 ms (`docs/first-start-build.md` "Step 3 results", Bar 6). Needs the slim guest ABI header v2 (fork a7e07ff).
Optional extras: AI movies (Real-ESRGAN), HD textures, Japanese voice from a second ISO (`recomplauncher.json`, `app/jp_voice.cpp`).

## 2. Component table
Class: **G** general PS2; **K** Koei-engine-specific (likely reusable for Kessen I, to verify); **K2** Kessen-II-only hack.
| Component | Where | Class | Evidence |
|---|---|---|---|
| PS2Recomp fork (all of it: recompiler, runtime, IOP, HLE, ABI v2, scheduler fixes, VBlank backlog K=3, poll-skip, loop charge, VU0 Q-op fixes) | `external/PS2Recomp` | G | `CLAUDE.md:47`, `plan.md` "Battle stutter fixed", "slowdown: an IOP poll loop" |
| kzvu / kzgs / kzspu2 glue (PCSX2 libs, vendored from KillzoneRecomp) | `external/kz*`, `app/vu1_microvu.cpp`, `gs_pcsx2.cpp`, `spu2_pcsx2.cpp`, `vu0_ps2.cpp` | G (some K2 refs in comments/log: 63 mentions of "kessen/K2_" in vu1_microvu.cpp) | `CLAUDE.md:71-76`; `KB ps2.md:73-76` |
| PCSX2 patches (fine_depth, sharp HUD/maps/portraits, menu font, button icons) | `tools/patches/*.patch` | K2 for map/portrait/HUD; G for fine_depth | `CLAUDE.md:81`; `plan.md` "Fix built: finer depth" |
| ELF -> config scripts: iso_extract, make_combined_elf, make_recomp_config, fix_ghidra_csv, merge_resident_csv, row_flow | `tools/py/` | G scaffolding, K2 data (PATCHES, skip names) | `tools/run-pipeline.sh:34-100` |
| Overlay pipeline: bns_overlays (MWo3 parser), make_overlay_sets, overlay_manager, overlay_registry | `tools/py/bns_overlays.py`, `make_overlay_sets.py` (573 lines), `app/overlay_manager.*` | **K** (Metrowerks MWo3, 0x80-byte header); slot addresses K2 | `KB publishers/koei.md` section 1; `overlay_manager.cpp:36,45` |
| Overlay row rules (slot fixed-address repairs, cross-slot pointer tables, gap fill) | `make_overlay_sets.py` lines ~13-300 | K2 data, K method | `make_overlay_sets.py:13,40,60,75,194,270,297` |
| Ghidra export + DumpRefs/DumpFunctions/DumpIrx | `tools/ghidra/`, `tools/ghidra-headless.ps1` | G | `CLAUDE.md:94-97` |
| IRX decompile recipe (relocate + Ghidra) | `tools/irx-decompile.sh`, `tools/py/irx_relocate.py` | G | `KB ps2.md:77` |
| Game overrides (host replacements keyed by address) | `app/kessen2_overrides.cpp` (856 lines) | K2 (addresses) / G (mechanism `PS2_REGISTER_GAME_OVERRIDE`, `replaceFunction`) | `kessen2_overrides.cpp:798` |
| Boot ELF identity checks | `app/boot_elf.cpp:19` (SHA-256 8eb60179...), override macro name+entry 0x100008+CRC 0xBAFBDE3F | K2 | see section 4 |
| Frame pacing/idle-skip, 60/30 interval setter, anim-speed scaling for 60 fps | overrides lines 41-60, 215-460, 615-800 | K2 (the engine's global timing words; K layout may repeat) **(guess)** | `plan.md` "60 fps test" |
| Widescreen: projection override + 2D/HUD re-placement from GS draws | `app/wide2d.cpp` (650), override `kProjectionBuilder 0x156F10` | K2 (HUD rectangles from real battle logs `wide2d.cpp:12`) | `symptoms.md` Widescreen rows |
| Interpolation (Smooth 60): figure walker, pairing, blend, helper, present, engine2, replay | `app/fig_interp.cpp` (1263), `fig_helper.cpp`, `fig_present.cpp`, `fig_engine2.cpp`, `fig_replay.cpp`, `fig_frame_group.h`, `fig_worker*.h` | Machinery G (kick-hash identity, state restore, null-sink, watchdogs); the **VU1 data layout it parses (figure part, entry-0 program, row 21 world matrices, camera block) is K2/K** | `fig_interp.h:13,40,56`; `interpolation-progress.md` Stage 4/5 |
| Flip/frame stats, timeline log, perf split, ee_sampler | `app/frame_stats.cpp`, `timeline_log.cpp`, `perf_split.cpp`, `ee_sampler.cpp`, `flip_counter.cpp` | G | `CLAUDE.md:62-69`; `plan.md` "Profiler" |
| Input record/replay, input script, pad logging, mouse as pad | `app/input_record.cpp`, `input_script.cpp`, `mouse_pad.cpp` | G | `CLAUDE.md:59-63` |
| Probes (`--probe`), selftest, HLE audit | `app/probes.cpp`, `selftest.cpp`, `hle_audit.cpp`, `tools/py/make_audit_set.py` | G mechanism; audit set is built from game copies of bound functions | `SOP section 4`; `first-start-build.md` Bar 4 |
| AI movies / HD textures / jp_voice | `app/ai_movies*.cpp`, `hd_textures*.cpp`, `jp_voice.cpp` + `jp_voice_movies.inc` | G machinery; keyed by K2's movie LBNs, SLUS serial, texture names | `CLAUDE.md:77-82`; `jp_voice.cpp` |
| Far soldiers (3D distance patch) | `app/soldier_distance.h`, PATCHES words | K2 (battle LOD) | `soldier_distance.h:12-37`; `KB koei.md` section 3 |
| Launcher, settings, updater, sysinfo, portable_fetch, card_import, disc_finder, first_start_build | `app/launcher.cpp`, `settings.cpp`, `updater.cpp`, `sysinfo.cpp`, `portable_fetch.cpp`, `card_import.cpp`, `disc_finder.cpp`, `first_start_build.cpp`, `game_code.cpp` | G (names/serial/ISO file names hardcoded: 13 refs in disc_finder.cpp, 9 in boot_elf.cpp) | `first-start-build.md` "Design" |
| Hooks / SOP guard / content check | `tools/hooks/sop_guard.py`, `tools/content-check.sh` | G (project paths) | `SOP section 2` |
| Packaging | `tools/package-release.py`, `tools/build_game_clang.py`, `tools/fetch-llvm.py`, `stage_game_dlls.cmake` | G | `first-start-build.md` Item 4 |

## 3. Hard problems already solved (reusable lessons)
- **Boot/first blockers**: libcdvd `0x114C80` hand binding (CDVDFSV), officer-name data skipped as code, analyzer's 51 false NOP patches
  removed (`research.md` "Analysis pipeline" 6; symptoms rows "Black screen at boot", "unhandled instructions ... ASCII").
- **Overlays**: 114 sets, 0 errors after filtering to code part; slot repairs; cross-overlay pointer tables (efbase -> efevt01) that
  show only as late IndirectCall black screens (`research.md` "Overlay swapping"; `KB koei.md` section 1).
- **Sound-driver hang after loading a save (5-12% of runs)**: stale ACK in KOEISND's stream event flag because the fork ran RPC servers
  inline and the reader thread wasn't preempted at SetEventFlag; fixed in the fork's IOP wake-preempt (`plan.md` "The mechanism and a fix",
  "Team meeting 11-13"). Method: RAM diff of hung vs good runs, flag-op ring, then decompile driver (`SOP section 4`).
- **Slow motion + skipping sound from an IOP poll loop** (KOEISND's stream reader never blocks): IOP fast-forward, 38 -> 60 VBlank/s
  (`plan.md` "The slowdown: an IOP poll loop"; `CLAUDE.md:68-70`). Likely applies verbatim to Kessen I if it uses KOEISND **(guess)**.
- **Battle stutter**: VBlank backlog K=3 instead of re-anchor (`plan.md` "Battle stutter fixed"); loop charge 4 (`plan.md` "Loop charge 4 rerun 2").
- **VU1 speed**: toolkit interpreter 3.9 -> microVU 30-33 VBlank/s; DMA chain tag cap (4096) lifted first (`KB ps2.md:73`). VU1 worker thread with
  MTVU-style sync, chain-buffer pool (`plan.md` "MTVU-style sync", "Fix 3 built").
- **GS**: kzgs bring-up recipe (privileged regs, SMODE1/SYNCV, half-pixel 0, HLE stub writes forwarded, readback scaled) (`KB ps2.md:74`);
  title seams, banner dashes, depth fighting `fine_depth` (`symptoms.md`).
- **VU0 maths bugs** drive gameplay (vrsqrt/vdiv/vsqrt, MAC-flag timing, cape twitch): fork 0ef8617, COP2 MAC patch at 0x16EFB0 (`CLAUDE.md:138-140`).
- **Movies**: libmpeg callback contract, end detection, `mp->sys` words, black after movie; IOP heap `sceSifFreeSysMemory` override stops a 160 KB
  leak per movie that silenced battle music after movie 3 (`KB koei.md` section 2; `symptoms.md` "No battle music after a few story movies").
- **HLE audit**: host `sprintf`/`rand`/`pow`/`fabs` soft-float double bug (decimals printed 0.00), `sceVu0MulMatrix` PS2 floats (`symptoms.md`, `hle_audit.cpp`).
- **Game pad**: port 2 must be idle, not a copy of port 1 (map "Triangle" bug; fork 929c8d8).
- **Freezes at big effects (land mine)**: scratchpad slow path, DMAC drain mutex, event passes; 1306 -> ~630 ms (`docs/freeze-fix-plan.md`, fork d7a04c1, 7827dc9, 525207b).
- **Saves**: write temp + rename (fork 0dc870b); PCSX2 card import.
- **fps interpolation / Smooth 60**: see section 1; 692-frame offline VU1 replay byte-identical, kick hash 60/60 on both engines
  (`interpolation-progress.md` "T4"; `second-engine-plan.md` Stage 2). Dead ends worth not repeating: GS-vertex blending (method A, one-frame head snap, flicker),
  external frame generation as a requirement, native 60 Hz sim (parked) (`interpolation-feasibility.md`; `plan.md` "60 fps PARKED").
- **Performance rigor**: ABBA replays, on-course checks (`work/stage5/oncourse.py`), predeclared limits (`testing-notes.md`; `performance-architecture.md`).
- **First-start build**: Clang vs MSVC equivalence (guest RAM hashes bit-identical), `/fp:fast` runtime trap (Release build type, 14 words 1-3 ulp off),
  audit-set omission (`first-start-build.md` Step 3).
- **Steam Deck**: CPU imitation experiment (boost off = 1.5x frame cost); void-then-corrected batch (`testing-notes.md` 2026-12-12; `docs/steam-deck-plan.md`).

## 4. Hardcoded Kessen II assumptions (all that I found)
**Identity**
- Boot ELF SHA-256 `8eb60179b67e4abc74724db092959d345c7a0eed25126c19fac3236028d5b4d1` (`app/boot_elf.cpp:19`); ISO file `SLUS_202.75`
  (`boot_elf.cpp:163,196,228,735`, `recomplauncher.json` check `iso9660: SLUS_202.75`; JP `SLPM_650.15`).
- Override registration: name "Kessen II (SLUS-20275)", ELF "SLUS_202.75", entry `0x00100008`, CRC32 `0xBAFBDE3F` (`kessen2_overrides.cpp:798`).
- `analysis/rows/manifest.json`: hash of boot ELF + 114 overlay files + row files (`first-start-build.md` "Decision 2026-12-11").
- Build identity: PCSX2 CRC 53A803AF (`CLAUDE.md:132`); window title, exe name `kessen2.exe`, settings `kessen2.ini`, 189 "kessen/K2" strings in `main.cpp`.
**Overlays**
- Slots `0x7F1800..0x860000` and `0x860000..0x95D000` (`overlay_manager.cpp:45`); MWo3 magic/header 0x80 (`:36-37`); app.bin at `0x5A4800`
  (resident, 0xD10C0 image); `mwOverlayInit 0x100190`; loader `0x142AF0(a0=index)`; scene state machine `0x641DB0` (`research.md` 144-160, 420-470).
- Fixed slot call addresses (`0x868A70, 0x860660, 0x868940, 0x860080`, `0x8665E0`, `0x8601E0`, `0x860664`, `0x860530`, `0x82B4A4`) and the pointer-table
  rules in `tools/py/make_overlay_sets.py` lines 13/40/60/75/194/270/297; slot-pointer audit `tools/py/audit_slot_pointers.py`.
- Efx override: `kTimelineOverlay = 2` (evs.bin) fn `0x7F5260`, words `0x803094/0x803064/0x803060` (`kessen2_overrides.cpp:341-342`).
- `PS2X_FORCE30_OVERLAYS=<index>` uses K2 overlay numbers (`:456`).
**Hooks by address (`kessen2_overrides.cpp`)**
- `0x14D960` frame-busy getter + return `0x14D75C`, main loop `0x14D754`, gp offset -0x6B60 (`:41-43,536`); `0x14D8A0` frame-interval setter with the five
  gp-relative words gp-0x7FAC/-0x7FA4/-0x7FA0/-0x7F9C/-0x7F98 (`:82,615,792`); `0x13FDD0` object update (anim speed float at obj+0xF8), `0x127B58`
  vec-scale + 8 call sites `0x13FF08..0x140078`; `0x16CA40` cloth update (springs `0x166F10`, step `0x16A920`, caller `0x171600`); `0x156F10` projection
  builder (the 1.0 at `0x156F84`, PCSX2's 16:9 patch); `0x127928` sceVu0MulMatrix; `0x111618` sceSifFreeSysMemory (+`0x111690`).
- Hand-found functions seen in notes: `0x66F1E0 -> 0x63AC10 -> 0x63B940` effect chain, quadtree `0x66C380/0x66C300/0x66C040/0x66BDC0`, `0x5B8DF0`, `0x620280`, `0x13F0B0`
  allocator list walk (`plan.md` "freeze", "Meteor hitch", "B1 step 0").
**Patch table (`analysis/recomp_overrides.json`, 15 PATCHES, original words asserted)**: COP2 MAC-flag reorder `0x16EFB0..0x16EFBC`; soldier distance `0x1466A4/B0/B4`,
`0x1715A0/A4`; soldier cost 1.2/1.6/0.8 `0x14714C/50/5C/60/68/6C`; patched constants live in guest RAM at `0xF0000/0xF0004..` (`soldier_distance.h:12-13`).
Also 6 `unbind` names (sprintf, rand, _mbtowc_r, __ieee754_rem_pio2f, pow/fabs ...), 1 extra stub (`0x114C80`), 2 skips for officer-name table
(`caseD_3@0x241978`, `caseD_5@0x24B610`; `research.md` 190-193).
**Game-state words**
- Pad: both ports read in one word at `0x24C688`, port 2 bits 16-31 (`KB koei.md`); stall state words watched `0x24C764, 0x24B4A0..A8` (`work/hang-diag.sh:6`).
- Soldier record 0x1C0 bytes, 50 per unit, camera distance at +0x7C, 3D budget `0x6B25B0`, constants `0x1466A4..` (`KB koei.md` section 3).
- Camera block `0x29946C` in RAM (`interpolation-feasibility.md`; `interpolation-progress.md` "Option C").
**Interpolation (VU1 data format)**: figure-part layout and entry-0 programs, row-21 world matrices for non-figures (ships), camera blocks V-first (>= 12 qw) / VP-first
(8 qw, 20 qw), battle set-up "22 packets / 704 bytes", REF-source labels, thresholds kReach 300 / kTurn 0.2 / kRatio 2 (`fig_interp.h:13,40,56`, `fig_interp.cpp:861`,
`fig_present.cpp:20`). Camera cuts, "four-bone part" holds are K2 battle heuristics.
**GS/HUD**: 640x448 screen, HUD rectangles read from K2 battles (`wide2d.cpp:12`), "unit banner" lifetime 8 VBlanks; NTSC SMODE1/SYNCV (`gs_pcsx2.cpp:146-147`).
**Movies/audio**: 85 movies keyed by start LBN (`ai_movies*.cpp`, `jp_voice_movies.inc`), 640x352 movie texture, JP voice file layout `jp_voice.cpp`; KOEISND RPC ids KSND/KSNE/KSNF/KSNG;
IOP modules list `MODULES/` copied from disc (`KB koei.md` section 1).
**Pipeline**: Ghidra row exports per set (113 overlay CSVs + resident CSV committed under `analysis/rows/`), `tools/run-pipeline.sh` step names; `ISO="game/Kessen II (USA).iso"` (`run-pipeline.sh:15`).

## 5. Diagnostics and replay tools (how invoked)
Env switches are `PS2X_*` (fork/runtime) and `K2_*` (app); 87 distinct names across `app/*.cpp`. Replays are test runs: `main.cpp:624-625` ignores player settings (see the VOID note in `testing-notes.md` 2026-12-12).
| Tool | Invocation | Notes |
|---|---|---|
| Plain stall check | `kessen2.exe --seconds 30 --shots-dir work/shots/x` | read `[kessen2] stats`, `[kessen2] threads` (`CLAUDE.md:114-118`) |
| Function probe | `--probe 0xADDR,...` | args/returns/counts (`app/probes.cpp`) |
| Input script | `--input "t:button ..."` (game time; sticks `lup/ldown/...`, `/hold`, `*repeat`) | `app/input_script.cpp` |
| Input record/replay | `--record FILE`, `--replay FILE` (VBlank-stamped, hands controller back at the end) | `app/input_record.cpp`; keep with starting card state; `work/replay-run.sh`, `replay-save.sh`, `replay-menu.sh` |
| Hang classifier | `sh work/hang-diag.sh` (RUNS=n) | good/HANG/offcourse by screenshot md5 + card op count (`work/hang-diag.sh`) |
| On-course check | `python -I work/stage5/oncourse.py` | overlay-load sequence must equal recording (`SOP section 4`) |
| Run identity | `sh work/run-id.sh` | exe time, commits, cache log options, env, warns on unset `PS2X_LOOP_CYCLES` |
| Perf log | `PS2X_PERF_LOG=1` | `[perf]` VBlank/s, fps, audio underruns; `[perf:ee]` (`app/perf_split.cpp`), `[perf:iop]` (fork), `[perf:slow]`, `[perf:hitch]` |
| Sampler | `PS2X_EE_SAMPLE=<report> PS2X_EE_SAMPLE_FROM=<vsync> _SECONDS _US` (in-process, `app/ee_sampler.cpp`); `sh work/slow-sample.sh TAG` (lldb, `work/lldb_sample.py`); `sh work/event-sample.sh` | `lldb -p PID -b -o "thread backtrace all"` for a live freeze |
| IOP diagnostics | `PS2X_IOP_TRACE_IMPORTS=lo-hi`, `PS2X_IOP_TRACE_LIB`, `PS2X_IOP_CD_LOG=1`, `PS2X_IOP_DESCRIBE_EVERY=n`, `PS2X_SIF_ADPCM_CHECK`, `PS2X_SPU2_IRQ_LOG`, `PS2X_MPEG_AUDIO_LOG`, `PS2X_AUDIO_CAPTURE=<wav>`, `PS2X_WATCH=addr,...` | `CLAUDE.md:122-127`; `work/iop-describe.sh` |
| IRX decompile | `sh tools/irx-decompile.sh <module> <load base>` | output `work/irx/`, local only |
| Selftest + HLE audit | `kessen2.exe --selftest` | `app/selftest.cpp`, `app/hle_audit.cpp`, set built by `tools/py/make_audit_set.py` (45 fns, 502 cases) |
| Toolkit tests | `ps2x_tests.exe` run from `external/PS2Recomp` (566/566 at a7e07ff) ; IOP tests in `out/ioptests` | `CLAUDE.md:105-112` |
| GS trace tools | `K2_GS_*` , `kzgs_replay --scaled WxH`, `K2_READBACK_SIZE`, `K2_FRAME_TIMING=1`, `KZGS_FRAME_DELAY_MS/JITTER_MS` | `testing-notes.md` 2026-12-02 |
| Interp diagnostics | `K2_FIG_INTERP=scan|replay-shadow`, `K2_FIG_SENDDUMP=<file>`, `K2_FIG_ENGINE2=1`, `K2_FIG_PRESENT=1`, `K2_FIG_TAIL_OK=1`, `K2_FIG_HELPER=1`, `[figseq]/[figsafe]/[figtail]` lines | `second-engine-plan.md`; scripts `work/stage5/run_int.sh`, `visual.sh`, `e2cmp.py`, `e2win.py`, `seekev.py` |
| Handheld/weak PC | `work/handheld.sh`, `work/deck-sim.sh` + `work/deck-analyze.py` (1.5x frame cost, boost off) | `testing-notes.md` 2026-12-12 |
| A/B scripts | `work/ab-backlog.sh`, `ab-pollskip.sh`, `ab-slow.sh`, `present-ab.sh`, `gs-ab.sh`, `hd-ab.sh`, `overnight.sh` | ABBA order, summaries in `work/*.txt` |
| Content/SOP guard | `sh tools/content-check.sh [folder]`, `tools/hooks/sop_guard.py`, `sh tools/install-hooks.sh` | pre-commit |
| Build identity warnings | `PS2X_ENABLE_AGRESSIVE_LOGS` etc. in CMake cache | `KB ps2.md:97` |
Pad log `PS2X_PAD_LOG=1`; sprintf log `PS2X_SPRINTF_LOG=1`; `PS2X_FRAME_INTERVAL=N`, `PS2X_FRAME_INTERVAL_AT=<vsync>[:N]`, `PS2X_FPS60_LOCK30=1` (`CLAUDE.md:59-70`, `overrides:75-100`).
Replay caveat: until timing is deterministic, replays drift inside real-time scenes and alternate between two paths run to run (`second-engine-plan.md` T1-T3; `docs/performance-architecture.md` section 0).

## 6. How the recompile config is produced; rebuild time
`sh tools/run-pipeline.sh [--from STEP]` with steps `extract elf ghidra analyzer overlays config recomp build` (`run-pipeline.sh:3-40`):
1. **extract**: `iso_extract.py` (boot ELF, SYSTEM.CNF, `MODULES/` IRXs) + `bns_overlays.py` (114 MWo3 -> `game/overlays/NNN_name.bin`, `overlays.json`; 1.4 s).
2. **elf**: `make_combined_elf.py` puts app.bin (overlay 1) into a NOLOAD segment: the resident analysis ELF (boot + app.bin).
3. **ghidra**: Ghidra 12.2 headless (JDK 25), import with r5900 language (ghidra-emotionengine-reloaded), PS2Recomp's `ExportPS2Functions.java` -> CSV (resident ~5.4k then merged up to 34,221 rows; first run 5,426 functions + 24,626 labels, `research.md:162-175`). Several minutes.
4. **analyzer**: `ps2_analyzer.exe` names SDK functions (521 matched), emits `kessen2_analyzer.toml` (stubs, MMIO). 4 s. Cannot replace Ghidra (12.2% start recall, `first-start-build.md` "Analyzer instead of Ghidra: NO-GO").
5. **overlays**: `make_overlay_sets.py` per overlay: analysis ELF = boot+app.bin+overlay; Ghidra export (~1 min each, cached with manifest); keep rows in the **code part** only; row rules (slot fixed-address repairs, cross-slot tables, gap fill, `row_flow.check_exits`); recompile with prefix `ovlNNN_` into `generated/ovl/NNN` (`--jobs N`, `K2_OVERLAYS`, `K2_OVERLAYS_FORCE=1`). 113 sets, 32,827 functions.
6. **config**: `fix_ghidra_csv.py` -> `merge_resident_csv.py` (adds resident functions only overlays reach, gap-fills unreferenced code) -> `make_recomp_config.py` merges analyzer names + CSV + `analysis/recomp_overrides.json` (skip, extra_stubs, unbind, PATCHES with original words asserted, analyzer's NOP patches removed; script parses its TOML with tomllib and asserts end state). Jump tables: PS2Recomp analyzer/recompiler detects; unresolved JR/JALR (427 warnings first run) go through the dispatch table; jump tables the analysis misses surface as `missing-target` (symptoms rows).
7. **recomp**: `ps2_recomp.exe kessen2.toml` (resident: 34,224 files, ~29 s; overlay 003: 3 s). Asserts "Unhandled instructions: 0", "skipped: 0, decode failures: 0", no `// ERROR`; then `make_audit_set.py`.
8. **build**: CMake unity batches of 64, MSVC `/MP`; **full rebuild ~25-30 min** (CLAUDE.md says ~30 min at 4 jobs; step-3 clean MSVC rebuild 1,343 s = 22 min; first runs: configure ~7 min, build ~17 min on 16 threads, `research.md:194-200`). Any header change in `ps2xRuntime/include` (ABI) or regeneration forces it. Clang route on the player PC: 246-250 s on 16 threads (about 5.6-6.0 min at 8 jobs predicted, `first-start-build.md` Step 0a).
Regeneration without Ghidra is byte-equal when rows + ELF are the same (`first-start-build.md` Step 0b); the 115 configs = 1 resident + 114 overlays.

## 7. Reuse assessment for Kessen I (my read; guesses marked)
- **Reusable unchanged (G)**: entire fork, kz* glue, launcher/updater/first-start builder skeleton, input record/replay, perf/sampler tools, SOP guard, replay classifiers, HLE audit mechanism. The first-start builder needs the game-specific hash manifest and config swapped.
- **Likely reusable (K, verify)**: MWo3 overlay parsing/management (if Kessen I uses Metrowerks overlays at all **(guess: unknown)**), KOEISND-style IOP modules + the IOP poll-skip, libmpeg callbacks, pad word layout, VU0 MAC-flag patch (check PCSX2 GameIndex for Kessen I serial), 60/30 interval-word approach (find the equivalent setter).
- **Rewrite for Kessen I (K2)**: every address in section 4; overlay slot table; wide2d HUD rectangles; the interpolation figure layout (needs new VU1 programs mapped; whole Smooth-60 effort, ~6 days of work with 383 KB of notes, is the most expensive part and should be optional); AI movie/texture/jp_voice keying.
- **Recommended first moves (not in the docs, my suggestion)**: run the SOP section 1 survey; check whether Kessen I's ELF has NOLOAD segments and MWo3; get a Ghidra rows CSV; run the unchanged pipeline to a first boot before porting any override.
