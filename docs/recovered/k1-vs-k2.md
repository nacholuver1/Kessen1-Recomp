# Kessen I (SLUS_200.98) vs Kessen II (SLUS_202.75): technical comparison
Read-only, local only (game data, never upload). Scripts: `E:\Kessen\work\tools\k1k2_*.py` (run with `python -I`); raw outputs: `E:\Kessen\work\cmp\`
(irx1.txt, irxsim.txt, irx_sha256.txt, ee_sim.txt, ee_sim2.txt, ee_sim3.txt, vu.txt, time1.txt, time2.txt). Nothing in D:\Kessen II was modified; no game or emulator launched.
K2 code pool used: boot ELF `game\disc\SLUS_202.75` (text 0x100000.., 206k words), `001_app.bin` (MWo3, 209k words, file offset = va-0x5A4800, text size = header +0x0C), 113 overlays (472k words, text part only).
Labels: **CONFIRMED** = measured by script; **GUESS** = inference.

## 0. Verdict in five lines
1. Same company, same engine *lineage* (Koei "Legion" model format, SCEI sound banks, gp-relative globals), but **not the same code base binary**: the game code is a different build (gcc vs Metrowerks) and ~0 % of the engine functions match; only Sony SDK code matches.
2. SDK versions differ: K1 = 1.6.2/1.6.3 (IOPRP16), K2 = 2.3.0/2.3.2 (IOPRP23). Sony IRXs are the same modules at older versions (45-79 % code overlap). Koei sound IRXs are NOT the same driver.
3. One real shared artefact in VU1: K1 program (209 instr) ~ K2 program (211 instr): 98.6 % of upper (FMAC) words equal. Everything else in VU1 differs.
4. Containers differ completely (ALLDATA.BIN text/sound pack + *.SDF vs LINKDATA.ANS/BNS/CNS with MWo3 overlays); K2's extractors cannot parse K1 (verified by running the K2 overlay extractor on the K1 ISO: "LINKDATA.BNS not found").
5. Timing: both use standard libgraph + gp globals; K1 has its own tiny INTC VBlank handler plus INTC cause 5 handler; K2 has no Koei VBlank handler (only libgraph's) and a cause-10 (timer) handler. K2's frame-gate hooks (0x14D960 etc.) have no K1 counterpart by code similarity.

## 1. IRX modules  (`k1k2_irx.py`, `k1k2_irx2.py`, `k1k2_irxsim.py`)
.iopmod name/version (parsed from the `.iopmod` section; module names from export tables or the string table):
| module | K1 size / ver | K2 size / ver | notes |
|---|---|---|---|
| Koei driver A | KOEIADS.IRX 25,653 B, v1.08, name `koeiads_driver` | -- | imports libsd, cdvdman, sysclib, thevent, thsemap (no modhsyn) |
| Koei driver B | KESSOUND.IRX 12,877 B, v1.07, `kessen_sound_driver` | -- | imports libsd, cdvdman, modhsyn, modmidi, modmsin, timrman, thsemap |
| Koei driver K2 | -- | MODULES/KOEISND.IRX 41,013 B, v1.02, `KOEI_Sound_Driver` | imports cdvdman, libsd, modhsyn, modmsin, ioman, timrman, thevent, thsemap, sysclib (no modmidi) |
| LIBSD | 24,909 / 1.04 | 26,301 / 1.04 | text 6-gram overlap 0.48 / 0.45 |
| MCMAN | 79,805 / 2.09 | 90,533 / 2.26 | 0.69 / 0.62 |
| MCSERV | 5,865 / 2.07 | 7,353 / 2.14 | 0.79 / 0.63 |
| MODHSYN | 36,949 / 1.04 | 58,597 / 1.05 | 0.68 / 0.44 |
| MODMSIN | 2,929 / 1.01 | 1,929 / 1.01 | tiny, rewritten (0.01) |
| PADMAN | 42,613 / 2.06 | 43,861 / 4.02 | 0.78 / 0.75; K2 padman also imports sysclib |
| SIO2MAN | 8,317 / 2.01 | 6,161 / 2.04 | 0.67 / 0.65 |
| only K1 | MODMIDI 19,557, MODDELAY, MODMONO, MODSSYN, MTAPMAN, SDRDRV | -- | not in K2 |
| IOP image | IOPRP16.IMG 91,909 | IOPRP23.IMG 230,329 | SDK 1.6 vs 2.3 |
All 25 SHA-256 in `cmp\irx_sha256.txt`: **CONFIRMED** no K1 module is byte-identical to any K2 module (same-name pairs all differ).
Method: instruction streams normalised (opcode+rs/rt kept, immediates/targets dropped), 6-word shingles, containment of A in B. Unrelated-module control (KOEIADS vs PADMAN, KOEISND vs PADMAN, KESSOUND vs MCMAN): 0.03-0.07.
Koei drivers (A in B): KESSOUND->KOEISND 0.255 (op-only 8-gram 0.33), KOEIADS->KOEISND 0.111 (0.16), KESSOUND->KOEIADS 0.185; reverse directions 0.05-0.09; K1 union -> K2 0.128.
- **CONFIRMED** names differ (koeiads_driver / kessen_sound_driver / KOEI_Sound_Driver), module sizes differ, code overlap is 2-5x the unrelated baseline but far below the same-SDK-module pairs (0.45-0.79): shared authors' idioms and small helpers (SPU2 constants 0x24924925, 0x92492493, 0x20040, 0x1fffff, 0x57607ff, 0x57619f1 appear in KOEIADS and KOEISND), not the same source/binary.
- KOEISND's import set = union of KOEIADS (streaming/cdvd) and KESSOUND (modhsyn/modmsin): **GUESS** K2 driver is a rewrite that merged the ADS-streaming and MIDI/HD-bank drivers (drops modmidi, adds ioman).
- **RPC ids differ. CONFIRMED**: K2 binds five ids 0x4B534E44..48 ("KSND".."KSNH", EE sites 0x1B8060/0x1B8110/0x1B80B0/0x1B9E60/0x1B9EB8) and the IRX constants 0x4b530001/2; K1's EE binds exactly two ids, 0x40000099 (site 0x3743E4, a0 = client struct, then sceSifBindRpc) and 0x4000009A (site 0x3731B4); the same constants 0x40000099/0x4000009a occur as immediates in KOEIADS / KESSOUND IRX. Mapping 0x...99 = KOEIADS, 0x...9A = KESSOUND is **GUESS** (order of constants only).
- Consequence **(GUESS)**: K2's IOP HLE/poll-skip fixes for KOEISND do not transfer verbatim; K1 needs its own driver analysis (two small drivers, 25 KB + 13 KB, cdvd streaming in KOEIADS).

## 2. SDK libraries  (`k1k2_sdk.py`)
Version strings (`PsIIlib*`, EE side, CONFIRMED):
| lib | K1 | K2 |
|---|---|---|
| libgraph / libdma / libkernl | 1620 | 2300 |
| libcdvd | 1620 | 2300 |
| libipu | 1620 | 2300 |
| libmpeg | 1620 | no string found (boot, app, 113 overlays) |
| libpad | 1630 | 2300 |
| libmc | 1630 | 2320 |
IRX side: PADMAN 2.06 vs 4.02 (largest jump, libpad is a different protocol era), MCMAN 2.09 vs 2.26, MCSERV 2.07 vs 2.14, SIO2MAN 2.01 vs 2.04, LIBSD 1.04 = 1.04 (binary differs), MODHSYN 1.04 vs 1.05.
Differ most: libpad/PADMAN, libmc/MCMAN (K2 MCMAN 90.5 KB vs 79.8 KB), libcdvd (K2 HLE bind at 0x114C80 vs K1 0x37D070: normalized Jaccard 0.35, i.e. the same function reworked). libvu0 `sceVu0MulMatrix` K1 0x37A920 vs K2 0x127928: Jaccard 0.93 (near-identical), `sceSifFreeSysMemory` K1 0x39E65C vs K2 0x111618: 0.93. libgraph/libdma/libipu: 1620 vs 2300 present, code partly identical (see 3). Both have the `libpad: sceSifSetDma faild` string.
Both link "Legion" engine strings: K1 `Legion .leg File Ver.3.3`, `Legion .brt File Ver.3.4`; K2 `Legion .leg File Ver.4.4` (in 001_app.bin only). **CONFIRMED** same Koei model-file family, a newer revision in K2 (.brt string absent in K2).
Memory card: K1 `icon.sys`, `kessen.ico`, `%skessen.ksn`; K2 also `icon.sys` (1 hit). K1 has the source-file string `fkxl.cpp` (K2 has none).

## 3. EE code similarity  (`k1k2_ee.py`, `k1k2_ee2.py`, `k1k2_ee3.py`)
Function boundaries (both sides, same method): start = every `addiu/daddiu sp,sp,-N` prologue or `jal` target, end = next start. K1: 5,374 functions (4,039 >= 16 instr, 1,833 >= 64, 283 >= 256); K2 boot 2,447, app 2,033, overlays 4,839 (Ghidra rows `analysis\rows\resident.csv` used only for the hooked K2 addresses). Normalisation "reg": opcode+rs+rt kept for I-type, immediates/branch offsets/jal targets dropped, R-type kept whole; "op": opcode only.
**Compiler caveat stated up front**: K1 = gcc-style (gcc_except_table, C++ RTTI strings), K2 = Metrowerks. The engine code therefore cannot be expected to match instruction-for-instruction; the near-zero engine result below is partly this, so section 3b gives the string/name fallback. Sony SDK objects are prebuilt, so they match regardless of compiler.
Exact whole-function matches K1 -> K2 (boot+app; overlays add 0-2):
| K1 size bucket | K1 funcs | exact "reg" | exact "op" |
|---|---|---|---|
| 8-15 instr | 679 | 124 | 143 |
| 16-63 | 2,206 | 136 | 139 |
| >= 64 | 1,833 | **35** (1.9 %) | 35 |
The 35 matches >= 64 instr (3,704 instr = **0.87 %** of K1 text) are all SDK/lib: K1 0x375708-0x399F28 (SDK tail of .text) <-> K2 0x100838-0x127508 (+ 0x1B3FB0, 0x1B4E20, 0x11C468..). Full list `cmp\ee_sim2.txt`. Small-function matches are mostly trivial leaf code.
5-gram coverage (share of a K1 function's normalised 5-grams found anywhere in K2 code), functions >= 16 instr, split at K1 0x375000 (my boundary guess for "SDK tail"; GS CSR function 0x378698 lies in it):
| region | funcs | coverage >= 0.9 | >= 0.5 | instr-weighted mean |
|---|---|---|---|---|
| K1 game/engine code < 0x375000 | 3,511 (374,746 instr) | 4 (0.1 %) | 23 (0.7 %) | 0.056 |
| K1 SDK tail >= 0x375000 | 528 (41,067 instr) | 203 (38 %) | 297 (56 %) | 0.534 |
**CONFIRMED**: engine-code match rate ~0 (0.1 % near-exact). Only about half of the K1 SDK tail has a K2 counterpart (different SDK versions 1.6 vs 2.3 changed the rest).
K2 hooked functions -> best K1 candidate (4-gram Jaccard, "reg"/"op"):
| K2 address (role) | K1 counterpart | verdict |
|---|---|---|
| 0x127928 sceVu0MulMatrix | 0x37A920 | 0.93 / 0.93 CONFIRMED (SDK) |
| 0x111618 sceSifFreeSysMemory | 0x39E65C | 0.93 / 0.93 CONFIRMED (SDK) |
| 0x114C80 cdvd bind | 0x37D070 | 0.16 / 0.35 same role, reworked (SDK version diff) |
| 0x127B58 vec-scale (6 instr) | 0x37AAA0 | 0.22, too small, GUESS |
| 0x14D754 main loop, 0x14D8A0 interval setter, 0x14D960 frame-busy getter | none (best 0.07 / 0.05 / too small) | no counterpart found |
| 0x13FDD0 object update | none (0.00-0.02) | none |
| 0x16CA40 cloth update, 0x166F10 springs, 0x16A920 step | none (0.00-0.07) | none |
| 0x156F10 projection builder | none (0.01-0.02) | none |
| 0x1466A4 soldier distance, 0x16EFB0 COP2 MAC | none (0.01-0.02) | none |
Pad word 0x24C688 is data; K1 pad stack is libpad 1630 (no K2-style two-port word identified, not searched).
### 3b. Name/RTTI fallback  (`k1k2_names.py`)
K1 has 60 gcc-mangled RTTI names (58 distinct identifiers >= 6 chars: CBattleEventScene00..23, CBattleEventPerformance, CObjectLegionSoldier/Horse, CClothObj, CGrassObj, CHonjinObj, CPoliStgScene, CSceneManager, CPlaneWave, CDecayWave, CWeaponObj, CFlagObj ...). **CONFIRMED** 0 of them occur in K2 (boot+app+114 overlays): Metrowerks emitted no RTTI names. Word-level hits (case-insens.): honjin/cloth/grass/curtain/wave/kachidoki/soldier/scene/event = 0 in K2. So class-level correspondence cannot be shown from names; the only shared engine-ish tokens are "Legion .leg" (3.3 vs 4.4), "weapon"/"flag"/"poli"/"horse"/"battle" fragments (K2 overlay names `politact`, `warconf`, `efhail`... vs K1 `CPoliStgScene`: shared vocabulary, **GUESS** same design heritage, not proof).
Structural lead (**GUESS**): K1 `CObjectLegionSoldier` / `CClothObj` / `CBattleEventScene` virtual-class design may map to K2's 0x1C0-byte soldier records and 0x16CA40 cloth, but this needs decompiled field-level comparison, not a hash.

## 4. VU1 microcode  (`k1k2_vu.py`)
Detection: VIF `MPG` (0x4A) with NUM*8 data bytes whose 64-bit words show VU nop density (lower 0x8000033C, upper 0x000002FF). Validated on K1 (finds the known 190-qword upload).
- K1 ELF: **6 programs found** (CONFIRMED): 256 instr @ELF off 0x1A038C (imm 0x200), 123 @0x1A0B94 (imm 0x300) (these two = the 190-qword .vutext upload, 0x39F390/0x39FB98), 209 @0x255444 (imm 0), 256 @0x255AE4 (imm 0x200), 73 @0x2562EC (imm 0x300), 215 @0x256554 (imm 0x600). Matches the five `.DVP.ovlytab` entries (srcs 0x454AE8/0x4552F0/0x455458/0x39F390/0x39FB98) plus the 209-instr one. SN-Systems DVP metadata confirms these were assembled with DVP (`.DVP.overlay` x6). More programs may be built or loaded from ALLDATA/SDF at run time (not checked).
- K2: **31 distinct MPG-upload programs in the boot ELF + overlay 031_efikki** (30 in boot data 0x100000-0x24C580 at imm 0..0x700, 1 in overlay efikki). Heuristic count (programs with too few nops or uploaded from LINKDATA/runtime data are missed): lower bound, GUESS for the true total.
- Instruction-level similarity of each K1 program with the best K2 program (SequenceMatcher on the upper words / on full 64-bit words):
| K1 program | best K2 program | upper-word ratio | full ratio |
|---|---|---|---|
| 209 instr @0x255444 | 211 instr (K2 va 0x243238, hash 17d4339da890) | **0.986** | **0.876** |
| 256 @0x1A038C | efikki 88-instr prog | 0.314 | 0.105 |
| 123 @0x1A0B94 | 132-instr prog | 0.322 | 0.275 |
| 256 @0x255AE4 | 256-instr prog | 0.566 | 0.152 |
| 73 @0x2562EC | efikki prog | 0.609 | 0.186 |
| 215 @0x256554 | efikki prog | 0.337 | 0.079 |
Exact 4-instruction n-gram containment: 0.60 for the 209-instr program, <= 0.014 for the other five.
**CONFIRMED**: one VU1 program is the same code with edits (identical FMAC stream, ~12 % of lower-pipe words differ: loads/branches/addresses). It is not an unmodified copy. The other 5 K1 programs have no K2 counterpart. **GUESS**: the shared one is a basic transform/clip or lighting kernel in Koei's Legion rendering lib; its K2 data layout (K2 interpolation parses figure-part VU1 data) would be the first thing to compare for K1.

## 5. Asset containers  (`k1k2_cont.py`, direct ISO reads)
| | K1 | K2 |
|---|---|---|
| Main data | LINKDATA/ALLDATA.BIN 179,732,480 B, LBA 1,473,954 (subdirectory) | root LINKDATA.ANS 1.25 GB (LSN 30923), .BNS 538 MB (643314), .CNS 2.52 GB (905850) |
| Header | ALLDATA: words 0x25,1,0xA9,0x170 then ASCII dialogue: it is a stream of text records (id/len/..) not a TOC at offset 0 | ANS starts with SCEI chunk `SCEIVers` (version 0x01010000) + `SCEIHead`; BNS: u32 count 0x42 (66) then 66 monotonic byte offsets (0x110, 0x85A0, 0x10A30, stride 0x8490); CNS: zeros then bytes (compressed/other, unparsed) |
| Sound banks | ALLDATA contains Sony SCEI HD chunks: 774 `Vers`, 762 each of `Head/Vagi/Smpl/Sset/Prog`, plus 12 `Sequ`+`Midi` (first at +0xAAF5800, version word 0x00010000) | ANS: same chunk set Vers/Head/Vagi/Smpl/Sset/Prog (28 in first 300 MB; version word 0x01010000); no Sequ/Midi seen |
| Scene packs | POL/EP0-7, WP0-7.SDF, STG/ES0-7, WS0-7.SDF (16+16, 7-15 MB): header = group counts (EP0: 7,7,0x36,7,6,8,10..) then u32 offset table (0x8063, 0x10143, 0x109AB ...; byte offsets, not sector aligned, zero = empty slot) | BNS overlay table of byte offsets (count first); overlays at sector boundaries with `MWo3` header |
| Movies | 123 MOVIE/*.PSS separate files (MPEG-2 640x480, SShd audio) | 85 MPEG-2 PS inside ANS/CNS (no PSS files), found by 000001BA scan |
| Code overlays | none | 114 MWo3 |
**CONFIRMED**: both use little-endian u32 count/offset tables with byte offsets, and both pack Sony SCEI HD/BD sound banks (K1 has HD banks inline in ALLDATA, K2 as the whole ANS file). Layouts are otherwise different (K1 SDF: multi-group header; K2 BNS: flat count+offsets).
**CONFIRMED** K2 tools cannot parse K1: `tools\py\bns_overlays.py` run on the K1 ISO -> `LINKDATA.BNS not found in the root directory` (also: it handles only root-dir files, K1 data is in /LINKDATA/ and /POL, /STG subdirectories); K2 `first_start_build`/`boot_elf.cpp`/`disc_finder.cpp` hardcode SLUS_202.75, its SHA-256 and the overlay manifest. Reusable ideas only: ISO9660 reader, PSS/MPEG scan (K2 movie scan works on K1's PSS as separate files), SCEI chunk scan.
Not yet done: K1 SDF sub-blob decoding (what each offset points at), which ELF table gives ALLDATA offsets.

## 6. Main loop / VBlank timing  (`k1k2_time.py`, `k1k2_time2.py`; rough)
Method: identify EE syscall stubs (`addiu v1,zero,-N; syscall`), count call sites, find AddIntcHandler (cause in a0), GS CSR (0x12001000) readers.
| | K1 | K2 (boot) |
|---|---|---|
| libgraph CSR readers (sceGsSyncV / SyncPath-like) | 0x378698 (callers 0x208F70, 0x376A8C), 0x378938 (7 callers) | 0x100238 (caller 0x14D1B0), 0x100C10 (5 callers, 0x14CCB0..) |
| SetVSyncFlag stub / call site | stub 0x39AE10, caller fn 0x39AF48 | stub 0x10AA90, caller fn 0x10ABE0 |
| AddIntcHandler sites (cause) | 0x208E90 (cause 2 = **Koei's own VBlank-start handler**, registers `0x218E30`, which sets two gp flag words), 0x2AF450 (cause 5), 0x3750F0 (cause 2 = libgraph sceGsResetGraph) | 0x101020 (cause 2, libgraph), 0x151F70 (cause 10 = timer1) |
| App/overlay AddIntcHandler | n/a | none in app.bin or the 113 overlays |
| iSignalSema call sites | 3 | 8 |
| WaitSema / SignalSema / PollSema call sites | 14 / 54 / 4 | 76 / 172 / 22 |
| SetAlarm | 1 | 0 |
Counts: syscall stubs K1 143 vs K2 146 (Sony stub block in both); K2 has 3x more semaphore sites (more threaded design; its overlays add more).
**CONFIRMED** differences: (a) K1 registers a Koei VBlank handler on INTC 2 and a handler on INTC 5 (VIF1) and uses SetAlarm once; K2 has only libgraph's VBlank handler plus a timer-interrupt (INTC 10) handler; (b) K2's frame gate is a gp-global word pair (getter 0x14D960 / interval setter 0x14D8A0) with 2 VBlanks/frame; K1's analogous place is **not identified** (K1 function 0x208F70, 112 instr, calls sceGsSyncV, FlushCache and sets a display via sceGs setup at 0x20A8C0/0x3791C0/0x3789D0, likely the per-frame/display flip; GUESS). K1 recompile risk: if K1's game thread polls a gp flag set by its own vblank handler (0x218E30) a poll-skip/VBlank-backlog fix like K2's applies; **GUESS**, untested.
String evidence: K1 has `sceGs*`/libdma ("libdma: sync timeout") debug text; "sceGsSyncV" itself is not a string (stripped), no `\SOUND\KESSEN.*` files on disc (dead strings).

## 7. What this means for a Kessen I recomp (technical, short)
- Reusable from K2: PS2Recomp fork, kzvu/kzgs/kzspu2, IOP interpreter, libgraph/libvu0 HLE patterns, Sony IRX handling, launcher/updater machinery. Needs K1-specific: boot ELF hash/name, no overlay system (single static image, easier), a K1 sound-driver study (two Koei IRXs, RPC ids 0x40000099/9A), libpad 1630 / libmc 1630 / libcdvd 1620 HLE variants (K2's HLE was written to 2300-era code).
- Not reusable: K2 hook addresses (0x14D960, 0x13FDD0, 0x16CA40, 0x156F10, 0x24C688), interpolation figure-part parser (VU1 data layout differs: 5 of 6 VU1 programs have no K2 counterpart), first-start extractor (container layout), RTTI-less K2 vs RTTI-rich K1 (K1 is actually easier to name-map: 60 class names).
- Cheap follow-ups (not done): Ghidra headless on K1 (K2 `tools\ghidra`), name K1 functions through the 60 RTTI vtables, diff the shared 209/211-instr VU1 program, decode SDF tables.

