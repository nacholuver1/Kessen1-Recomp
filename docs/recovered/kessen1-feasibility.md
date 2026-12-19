# Kessen I (PS2, SLUS-20098) — Native PC Recompilation Feasibility Report (rev 2)

Date: 2026-12-15. Read-only assessment: Kessen II was not modified; no game or emulator was launched.
Evidence (local, game-derived): `work/k1-analysis.md` (disc/ELF), `work/k2-inventory.md` (K2 reuse), `work/k1-vs-k2.md` (comparison), `work/k1-research.md` (public sources), `work/k1-static-checks.md` (static checks after review), raw outputs `work/cmp/`. "CONFIRMED" = measured statically; "GUESS" = not measured. **Nothing has been executed**, so no claim about runtime behaviour is confirmed.
Rev 2 changes after Codex + Fable review: reuse percentages and numeric effort multipliers withdrawn (no defensible denominator); the 0.87% figure corrected; "no overlays" re-tested with a validated detector; M0 rewritten with pass/fail limits fixed in advance.

## 1. Executive summary
- Kessen I is **not a re-skin of Kessen II**: older SDK (1.6.x vs 2.3.x), different Koei sound drivers, different asset containers, 1 of 6 VU1 programs shared. Direct code match is tiny, but the test cannot see through a compiler change (probable gcc vs Metrowerks, GUESS), so "engines unrelated" is **not** proven. Positive lineage hints exist (shared "Legion .leg" model format v3.3→v4.4, one shared VU1 kernel, K2's sound driver imports ≈ both K1 drivers' imports).
- Structurally **simpler to recompile**: one static ELF, **no code outside it** (CONFIRMED statically, with a detector validated on K2; see §8), no VIF1-interrupt chaining, vblank handler is trivial, 91% of K2's bound SDK function names exist in K1 and are found by K2's analyzer.
- The **PC platform layer** (PS2Recomp fork, PCSX2-derived VU/GS/SPU2 libs, IOP interpreter, launcher/updater, record/replay, diagnostics) is reusable in kind; how much integration work each needs on K1 is unmeasured.
- The K1-specific layer is new work: Ghidra rows (the stock analyzer finds 0 jump tables, so the 339 `jr a0` switches need their own pass), recompile config, extractor and archive parsers, game hooks, HLE verification on SDK 1.6, sound drivers.
- **Recommendation:** approve a bounded, time-boxed Stage A (static build feasibility, §11) with the kill/reprice limits below. Do not authorise the full port yet; the real go/no-go is Stage B (first runtime), which needs game launches and your approval.

## 2. Kessen I architecture
- Disc: 176 files; `BOOT2 = cdrom0:\SLUS_200.98;1`, NTSC, VER 1.01. ELF 2,841,884 B, SHA-256 `0646190a…bbc7b53f`, CRC32 77CFE423, entry 0x200008, GP 0x4b77f0; code at 0x200000, data/bss at 0x3a0000 (memsz 0x6f52bc); `.text` 0x19f37c; stripped. PCSX2 GameIndex lists it only as "Kessen", NTSC-U, compat 5, no fixes.
- Functions: counts differ by method — 3,838 prologues, 3,867 jal targets, 4,875 (K2 analyzer), 5,374 (union used for similarity stats). Treat "≈4–5k" as the honest range. 23,130 `jal`; 3,245 COP2 instructions.
- Indirect flow: 698 `jalr`/`jr` non-return; 671 targets come from a `lw` (vtables/jump tables), 2 are constants in .text, 25 unresolved. The 339 switch sites are *sites*, not necessarily 339 tables. 127 RTTI names, gcc-style ones among them; `.gcc_except_table` is only 92 bytes (exceptions essentially unused, though the analyzer notes C++ exceptions).
- Syscalls: 143 instructions, 137 are SDK stubs in one block; ExecPS2/LoadExecPS2 have 0 callers; FlushCache called at 25 sites, all D-cache writebacks, **no I-cache flush** anywhere.
- SDK 1620 (libgraph/dma/cdvd/mpeg/ipu), 1630 (libmc/libpad); full software libmpeg/IPU decoder is linked in.
- IOP: IOPRP16.IMG (SIFCMD, FILEIO, CDVDMAN, CDVDFSV) + SIO2MAN, MCMAN, MCSERV, PADMAN, LIBSD, MODHSYN, MODMIDI, MODMSIN, KOEIADS (25.6 KB, RPC 0x40000099) and KESSOUND (12.9 KB, RPC 0x4000009A; imports modmidi).
- Data: ALLDATA.BIN 180 MB (table, dialogue text, 37 SCEI sound-bank chunks); 16 POL + 16 STG `.SDF`; 123 PSS movies (640x480 MPEG-2; 6 sampled headers identical; audio codec unconfirmed); SILENCE.DA. ELF names `\SOUND\KESSEN.*` paths that do not exist on disc (unexplained).
- Timing: own vblank handler (cause 2, `0x208E30`; only decrements/clears flags, returns 0 ⇒ frame sync is polled). The cause-5 (VIF1) handler is an empty stub, unreferenced ⇒ no interrupt-driven VIF1 chaining (static). K1's frame gate is **not** identified (GUESS: 0x208F70).
- VU1: one MPG upload (190 qwords) + 6 `.DVP.overlay` descriptors; programs possibly loaded from data not checked for VU microcode (different ISA than the code detector).

## 3. Comparison with Kessen II (CONFIRMED measurements; see caveats)
| Aspect | Measurement | Caveat |
|---|---|---|
| Sony IRX modules | older versions of same code, overlap 0.45–0.79 vs 0.03–0.07 unrelated | MODMSIN rewritten (0.011) |
| Koei drivers | KOEIADS/KESSOUND vs K2 KOEISND overlap 0.11/0.26; RPC ids differ | KESSOUND→KOEISND (0.26) exceeds KESSOUND→KOEIADS (0.19): K2's driver may descend from K1's; controls are weak |
| EE code exact match | 35 of 1,833 functions ≥64 instr (1.9%), =0.87% of text instructions; all Sony SDK | instruction n-grams cannot detect same source across compilers; no positive control |
| Engine near-match | 0.1% (4/3,511); SDK tail 38% (203/528) | the SDK/engine split at 0x375000 is a heuristic; not sensitivity-tested |
| VU1 | 1 of 6 matches (98.6% upper words, 87.6% full instruction) | both program counts are lower bounds |
| Containers | both little-endian offset tables, SCEI banks; layouts differ; K2's extractor rejects K1 | |
| Model format | "Legion .leg" v3.3 (K1) vs v4.4 (K2) | |
Interpretation: shared **lineage** is plausible; shared **code** is not demonstrated either way. K2 struct/timing knowledge may transfer more than assumed; this is testable (§12).

## 4. Subsystem compatibility matrix
Classes only (percentages withdrawn: no common denominator among source reuse, knowledge reuse and avoided effort). Status: Tested = measured on K1; Untested = reasoning only.
| Subsystem | Class | Basis / status |
|---|---|---|
| PS2Recomp fork & EE recompile | Direct | generic toolkit; K1 needs no overlay path. Untested on K1 |
| K2 pipeline scripts | Adapt substantially | `run-pipeline.sh` is built around BNS extraction, combined ELF, overlay row merge: those stages change |
| Ghidra function rows/config | New (method reused) | K2 rows are K2's; analyzer finds 0 jump tables on K1 |
| R5900/COP2 handling | Direct + verify | 3,245 COP2 ops; K2's VU0 MAC/flag fixes should be re-verified with fixtures |
| Jump tables / vtables | Adapt | method reusable, data new; no overlay dispatch |
| IOP interpreter + real IRX | Direct in kind; Unknown on K1 | needs full import/export, startup, RPC, interrupt checks; KESSOUND needs modmidi |
| Koei sound drivers | Unknown | different binaries; K2's driver fixes may or may not apply |
| SPU2, VU0/VU1, GS libs | Direct in kind | generic; K1 VU program set smaller/different; untested |
| DMA/GIF/VIF | Direct + verify | K2 tag-cap lesson to re-check; no VIF1 interrupts (good) |
| SDK HLE (cd, pad, mc, mpeg, ipu, sd, sif) | Adapt | 223/244 bound names exist in K1; K2's CD status stub always returns 6 (known limitation); async/callback semantics unaudited |
| HLE audit tool | Reusable tool, new rows | checks register/RAM equality only, not async behaviour |
| Movies | Adapt | K1 links a software MPEG decoder; codec of 123 movies unconfirmed |
| Input, saves | Adapt | libpad/libmc 1630 vs K2's newer; K1 pad words unknown |
| First-start build/extractor | Adapt skeleton, new parsers | hashes, ISO layout, no BNS |
| Launcher/updater/manifest | Direct | parameterise game id |
| 60 fps interpolation | New, deferred | K2's is game-specific (≈6 days of notes); concept only |
| Resolution scale / widescreen | Unknown | renderer generic; K1 projection not found |
| Diagnostics/replay/perf/selftest | Direct tools, re-keyed addresses | |
| "Dual GS" | Not applicable | K2's "second engine" is a second VU1 replay engine for interpolation |

## 5. Confirmed reusable (in kind)
PS2Recomp fork and kz* glue; IOP interpreter; PCSX2 VU/GS/SPU2 libraries; launcher/updater/manifest skeleton; first-start build skeleton; record/replay, PERF_LOG, sampler, selftest/HLE audit, replay classifiers, SOP guard and content-check hooks.

## 6. Requires adaptation
SDK HLE for 1.6.x; pad and memory-card layers; movie path; GS hooks; extractor; pipeline stages that assume overlays; diagnostic address keys.

## 7. Requires new implementation
K1 function rows and config incl. jump-table recovery; archive parsers (ALLDATA, SDF); game hooks (frame gate, pad words); K1 patches found in testing; later K1 interpolation.

## 8. Blockers and risks
**Confirmed blockers: none. Meaning: no blocker found; runtime has not been tried.** A clean emulator database entry has little predictive value (K2's was nearly as clean).
Static findings that reduce earlier worries:
- No data-loaded EE code: detector validated on K2 (code windows median 74/115, K2 non-code p99 <20, false-positive 0.036%, blind spot overlays <8 KB; 64 of 114 K2 overlays caught by the strict rule), then run over the whole ISO: only the ELF and IRX contain code. Not covered: compressed code, VU microcode, small (<8 KB) stubs. Support: all 3,867 jal targets lie in `.text`; no jr/jalr target lies in bss; no I-cache flush.
- No interrupt-driven VIF1; trivial vblank handler.
Ranked open risks (runtime, unexecuted):
1. IOP/sound: KOEIADS/KESSOUND behaviour on the interpreter (K2's sound faults: stale-ACK hang, poll-loop slowdown, heap leak). KESSOUND imports modmidi; RPC-to-driver mapping is a guess.
2. Indirect flow completeness: jump-table recovery for the 339 sites; ~1,500 function starts are never jal targets (vtable/pointer-only), the population the stock analyzer missed on K2 (12.2% recall).
3. SDK 1.6 library HLE: CD status stub, libmpeg/IPU (PS2Recomp #12/#121/#360 bodies unread), callbacks and blocking semantics.
4. Frame-gate/timing: not located; polled vblank with 55 VBlank/s possible beside a stalled guest.
5. VU program set: lower-bound counts; first-use mismatches.
6. COP2 correctness; disc streaming races with instant I/O; dump provenance (no redump compare yet).
Unanswered: compiler identity; PSS audio codec; ALLDATA/SDF structure; missing `\SOUND` paths; K1 pad word layout.
Research gaps: PCSX2 wiki (403), Recompendium, recomp.fyi beyond page 1, emulator compat comments (SOP requires all) and the three upstream issue bodies were not read.

## 9. Recommended strategy
1. Separate K1 project directory copying K2's skeleton; K2 is never edited.
2. Headless bring-up target first (no launcher, updater, interpolation or enhancements).
3. Minimise HLE at first: keep the game's own library code where it only computes; bind only platform boundaries (CD, pad, mc, sif, GS, SPU, mpeg output). Consider exposing original disc files to the guest instead of extracting archives, so K1's own loader parses ALLDATA/SDF.
4. Reference baseline: when you approve launching, capture K1 in PCSX2 (boot, movie, title, battle, save/load) before debugging divergences.
5. Shared Koei infrastructure: no abstraction yet; compare after K1 boots and factor only what both games demonstrably use identically.

## 10. Effort relative to Kessen II
No defensible numeric multipliers exist: K2's per-milestone durations were not reconstructed, the reference class is n=1, user test time is uncounted. Qualitative bins only (judgement, low confidence):
| Milestone | Relative to K2's same milestone | Main driver |
|---|---|---|
| First native boot | smaller | no overlays; pipeline exists; new unknown: tables, SDK HLE |
| Title screen | similar | sound drivers, pad, movie |
| First playable battle | similar | VU/GS, timing |
| Complete playable game | similar to smaller | no overlay burden; new formats |
| Original parity | unknown | unknown driver/engine faults |
| Modern enhancements | similar | interpolation redone |
| Release readiness | much smaller | launcher/updater/checklist reused |
Overall: "somewhat less than K2 if no major surprise, comparable or more if the sound driver or timing is hostile." A calendar/hour forecast will be produced after Stage A measurements (reconstruct K2 milestone dates from its git log/plan.md first).

## 11. Proposed milestones (limits fixed before running; not to be relaxed after seeing data)
**Stage A — static build feasibility (no game launch; time box 2 working sessions, Sonnet implementer, Haiku for mechanical scans).** Reprice/stop triggers:
- A1: Ghidra rows for the K1 ELF; every one of the 339 switch sites and the `.rodata` text pointers resolves to a row start, else the unresolved count is reported and >2% of sites unresolved = reprice.
- A2: recompile completes with **0 unexplained dropped branches** (K2's standard) on reachable code, builds a linked native executable.
- A3: analyzer/Ghidra name ≥90% of K2's bound HLE names (already 91%); the K1 frame gate and pad-word candidates located.
- A4: IOP module import/export matrix: every import of the 14 IOP modules resolved by the interpreter's kernel services or listed as missing.
- A5: PSS audio codec identified from a census of all 123 movies (not 6).
Any of: A2 non-zero unexplained, A4 with unresolvable imports for KOEIADS/KESSOUND, or time box exceeded ⇒ stop and report, not continue.
**Stage B — first runtime (needs your approval per launch):** M1 boot to logo for 60 s, guest progress checkpoint advancing (not only VBlank rate ≥55/s), KOEIADS/KESSOUND loaded and first RPC answered; M2 title/input/sound; M3 first battle + recorded replay; M4 full game, saves, movies; M5 parity (scene-by-scene versus PCSX2 reference, audio logs, gameplay-state compare, soak test); M6 enhancements (widescreen, scale, 60 fps) in that order; M7 release (checklist, VirusTotal, clean-folder start, AI statement, dependency/licence audit).

## 12. Independent reviewer findings (Codex; Fable as methodology challenger) and my responses
| # | Finding | Response |
|---|---|---|
| C1/F1 | "No overlays" unproven (negative with no positive control) | Accepted; detector built, validated on K2, K1 whole disc scanned (§8). Residual: compressed code, tiny stubs |
| C2/F spot A | 0.87% misworded | Accepted; fixed (1.9% of large functions, 0.87% of instructions) |
| C3/F7 | Dissimilarity claim exceeds evidence; no positive control | Accepted; claim downgraded to "not demonstrated either way". Open test: compiler-independent comparison (constant/float tables, string-reference sets, struct-offset histograms, one decompiled pair) as Stage A+ |
| C5/F6 | Reuse % numerological | Accepted; withdrawn, classes only |
| C14/F4 | Effort estimates unsupported | Accepted; numeric table withdrawn; forecast after K2 milestone reconstruction |
| C15/F2 | M0 could not fail | Accepted; Stage A limits fixed above; real go/no-go is Stage B |
| C6 | Pipeline K2-specific | Accepted (§4) |
| C7 | Indirect flow unquantified | Accepted; sites vs tables, A1 criteria |
| C8 | IOP assumed at wrong level | Accepted; A4 |
| C9 | CD status stub verified (always 6) | Accepted as known issue |
| C10 | HLE audit limited to sync equality | Accepted (§4) |
| C11/F10 | Timing/VIF1 | Resolved statically: no VIF1 interrupt chaining, trivial vblank; frame gate still open |
| C12 | Movie/save premature | Accepted; census in A5 |
| C13 | Parity criteria thin | Accepted; M5 broadened (further detail before Stage B) |
| F3 | SDK naming on stripped 1.6 ELF unexamined | Done: 562 names, 223/244 bound names found; 0 jump tables detected |
| F5 | "Overlays hardest" unevidenced | Accepted; statement removed |
| F8/F9 | Function-boundary heuristic and 0x375000 split uncalibrated | Accepted; open: score heuristic against K2's Ghidra rows (5,426 vs 4,480), rerun split at 0x372000/0x378000 |
| F11 | IRX control wrong; KESSOUND→KOEISND 0.26 suggests descent | Accepted; noted in §3 |
| F12 | "No blocker" = not looked | Accepted; reworded; research gaps listed |
| F14 | Dump provenance | Open: compare ELF CRC with redump/PCSX2 listing (PCSX2 lists no CRC) |
| F15 | M1 must test sound | Accepted; added |
| Codex opportunities | defer archive decoding; minimise HLE; headless target; baseline early; split decision | Adopted in §9/§11 |
Remaining disagreements: none rejected outright. Residual uncertainty: engine lineage, sound-driver behaviour, jump-table completeness, all runtime behaviour.

## 13. Final recommendation
Proceed with **Stage A only** (static, no game launches, ~2 sessions, limits above); then return to you with the measured result, a K2-calibrated forecast, and a request to approve Stage B launches. Rationale: the static evidence is better than feared (no hidden code, no VIF1 interrupts, SDK names found, K1 simpler in structure), no blocker found, but zero runtime evidence exists and the lineage question is open. Estimated cost of Stage A is small relative to a full port.
