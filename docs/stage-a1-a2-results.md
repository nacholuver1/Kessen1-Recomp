# Kessen I Stage A1 + A2 results (static build feasibility)
Date 2026-12-15. Limits as fixed in `docs/stage-a-plan.md` (not relaxed). No game or emulator was launched; nothing under
`D:\Kessen II` was modified (its built tools `ps2_analyzer.exe`, `ps2_recomp.exe`, ghidra, clang were only run; the K2
guest-ABI headers were read for the compile). Game data and generated code stay under `E:\Kessen\k1proj\` (local only).
All heavy steps ran at idle priority on the upper half of the cores (mask FF00, 8 of 16), at most 4 compile jobs.
ELF: `game/SLUS_200.98`, SHA-256 `0646190a...bbc7b53f` (matches the disc hash in `k1-analysis.md`).

## Verdicts
| Limit | Result | Verdict |
|---|---|---|
| A1 switch sites (339 `lw;jr` switches) | 339/339 mapped to in-function entries, 324 with a proven `sltiu` bound, 15 with a heuristic extent (4.4%); 0 targets outside their function; 3 other `jr` (setjmp/longjmp/EH) are not switches | **REPRICE by the letter** (proven 95.6%, unresolved 4.4% > 2%); PASS if the 15 heuristic extents are accepted (see 1.3) |
| A1 `.rodata/.data` words pointing into `.text` (6,907) | 4,960 inside recovered tables, 1,641 function-row starts, 306 (4.4%) not resolved: none is a code start (packed GS/VIF/float data) | **REPRICE by the letter** (4.4% > 2%); substance: 0 unexplained code pointers (see 1.4) |
| A2 PS2Recomp completes | yes, 44 s, 35,733 rows, 0 unhandled instructions, 0 skipped, 0 decode failures | PASS |
| A2 0 unexplained dropped branches | 0 `// ERROR`; all 67,468 literal hand-overs registered (after 2 added rows); 0 jumps to 0 | PASS |
| A2 linked native library builds | generated code compiles with clang (559 batches, 0 failures, 268 s) into a static library, and links into a 67 MB DLL with no imports, exporting only `k1RegisterResident` (293 s + <1 s link). No executable: no K1 host exists yet | PASS for library; executable deferred to Stage B |

Needs from the user: nothing downloaded or installed. No blocker.

## 1. A1 steps, commands, counts, timings
All commands run from `E:\Kessen\k1proj` (`sh tools/run-pipeline.sh --from STEP` runs the same chain; steps ghidra analyzer config recomp scan).
1. **ELF**: raw K1 ELF copied to `game/SLUS_200.98` (no overlays; K2's `elf`/`extract`/`overlays` steps dropped). ELF entry 0x200008 is read from the ELF by the recompiler (log: `ELF entry point: 0x200008`); the config needs no entry setting.
2. **Ghidra** (`tools/run-ghidra.sh`: K2's step, K1 ELF, `ExportPS2Functions.java` unchanged from `external/PS2Recomp/ps2xRecomp/tools/ghidra`): 79 s. 4,958 functions and 29,846 executable labels, 34,804 CSV rows (labels are rows too, as in K2's CSV).
3. **Analyzer** (`ps2_analyzer.exe k1.elf kessen1_analyzer.toml`): 2 s; 252 stub names, 310 entry points, 0 jump tables, no `[patches]` section.
4. **fix_ghidra_csv** (K2 script): stopped on 2 overlaps (FUN_0021c300 range 0x21c300-0x278170 and FUN_002af1b0 range 0x2af1b0-0x2d1870, each a Ghidra function folded with a shared 8-byte `jr ra` tail that has its own row). Script changed (log below); both trimmed, 2 trims.
5. **Jump-table recovery** (`tools/k1_jumptables.py`, 0.4 s, new): see 1.3.
6. **Row completion** (`tools/k1_merge_rows.py`, new, using K2's `merge_resident_csv` gap-fill helpers): see 1.2.
7. **Config** (`tools/make_recomp_config.py`, K2's script adapted): 252 stub names, 310 entry points, 339 jump tables, 0 overrides. Guest-ABI mode as K2 (`guest_abi = true`, register function `k1RegisterResident`).

### 1.2 Function rows: what Ghidra missed
Ghidra rows cover the text except 35,404 bytes (2.1% of 1.66 MB) of code without a row in 804 chunks (small leaf functions, VU0 macro code, case blocks). Added by K2-style gap fill (804 `gap_` rows). Further rows added: 107 `ptr_` rows (data-pointer targets that sit inside a function: 8-byte `j target` thunks such as the vtable entries at 0x224f78), 17 `case_` rows (jump-table case labels outside the row that holds their `jr`), 2 `xref_` rows (0x3354BC, 0x39C690: branch targets found by the generated-code scan, list in `analysis/k1_extra_targets.txt`). Final: 35,733 rows (4,884 FUN, 27,642 entry label rows, 2,092 caseD, 804 gap, 107 ptr, 24 thunk, 17 case, 2 xref, 114 default).
K2's gap-fill text filter rejected K1's VU0 helper code (COP2 words 0x4Axxxxxx have all-printable bytes); fixed (log below). This was found by A2's scan: 3 literal jumps (0x2099B8, 0x209A60, 0x209B28) hit unrowed COP2 code before the fix.

### 1.3 The 339 switch sites (limit A1 part 1)
Population: 342 `jr rs` (rs != ra) in `.text`; 340 are `lw; jr` and 339 of those are gcc switches; 3 are not switches (0x38CC18 longjmp-style context restore, 0x38D5C0 and 0x38D79C `jr a0` after a stack switch, setjmp/EH runtime) and stay runtime-dispatched.
Idiom recovered: `sltiu t,idx,N; beqz; lui; sll idx,2; addiu; addu; lw; jr` (table address = lui + addiu + lw offset; N from the bound check on the same value, looking through register moves and a spilled stack slot). Entries must be 4-aligned `.text` words.
- 324 sites: bound proven, 324 distinct tables, 4,764 entries.
- 15 sites: no bound check exists in the function (the index is a function argument). Extent = run of text pointers from the table, clipped at the next table; 14 end at a zero word, 1 (0x2D0534) is clipped by the adjacent table. 196 entries. These are declared in the config too (separate file `k1_jumptables_heuristic.toml`); if an index beyond the extent occurs, the generated switch falls to the runtime dispatch, which finds any registered address (see 2.2), so the risk is a slower path, not a lost case.
- A first version of the bound search accepted a `sltiu` from before the function start (12 sites); fixed to require the same defining instruction. Cross-check: 0 targets outside their function for all 339 sites.
- Format: `[[jump_tables.table]] address = "0x..", base_register = 0, entries = [{ index, target }]`, i.e. what `config_manager.cpp` reads (key = table address; the recompiler matches it from the lui/addiu/lw pattern of each `jr`).
Result of the recompile on these: 320 of 339 sites became a local `switch/goto` in the generated code; 19 only the runtime dispatch (the row that holds the `jr` does not contain its cases: nested Ghidra rows such as `caseD_17`, `entry_` rows). For those 19 all targets are registered addresses (checked), so they dispatch at run time.
Verdict: strictly (proven bounds) 15/339 = 4.4% unresolved > 2% = REPRICE trigger; counting the 15 heuristic extents as mapped, 0 unresolved.

### 1.4 Data words pointing into `.text` (limit A1 part 2)
6,907 aligned words in the data segment point into `.text`.
| Class | Ghidra rows only | After row completion |
|---|---|---|
| inside a recovered jump table | 4,960 | 4,960 |
| equal to a function-row start | 1,354 | 1,641 |
| inside a function, not a start | 460 | 301 |
| no row at all | 133 | 5 |
| **unresolved** | **593 (8.6%)** | **306 (4.4%)** |
The 306 left: none of their targets begins a code block (not after a `jr/j/b` + delay slot, no stack prologue). Contexts sampled: GS/VIF packet words (0x1a1d0018, 0x300000, 0x3000c0), interleaved floats and packed bytes; 190 distinct values, 22 times 0x200020, 12 times 0x300000. They are not code pointers, so no row is needed; but the criterion as written cannot tell them apart mechanically, so by the letter it is 4.4% > 2% = REPRICE trigger. The effect on cost is nil. A tighter criterion for a later stage: count only words whose target is a block start.

### 1.5 Calibration of the 2% limit
Both A1 numbers sit at 4.4%. The cause is the criterion (all numeric data words; a switch whose index has no local bound), not missing code: every code target found is covered.

## 2. A2
### 2.1 Recompile
`ps2_recomp.exe kessen1.toml` (run from `generated/`): 44 s wall at idle priority, 15 workers. Functions processed 35,733 (recompiled 35,473, stubs 260), skipped 0, decode failures 0, unhandled instructions 0, correctness-critical guest fallbacks 0, errors 0, warnings 778. Output: 35,734 files, 247 MB (`generated/`).
The 778 warnings are all "unresolved JR/JALR ... promoted N fallback entries": the function has an indirect jump or call the recompiler cannot bind statically, so the generated code uses `dispatchGuestBranch` at run time. They cover 355 `jalr` sites (vtable and callback calls), the 3 non-switch `jr` and, because the warning lists every indirect jump of the function, rows that also hold resolved switches. Not dropped branches.

### 2.2 Dropped-branch scan (`tools/k1_scan_generated.py`)
K2's definition: `// ERROR` markers; plus in this toolkit version a hand-over whose literal target is not a registered address, or is 0 (the toolkit does not delete an unknown branch, it emits a call, a goto or a runtime dispatch).
- `// ERROR` markers: 0 (K2 standard).
- Literal `dispatchGuestBranch` targets: 38,571 (38,566 DirectCall, 5 DirectJump); `ctx->pc = T; return;` hand-overs: 28,897; target 0: 0. Registered guest addresses: 85,993.
- First run: 3 unregistered (the 3 unrowed COP2 jumps, cause fixed) plus 2 (0x3354BC, 0x39C690: branch targets of nested label rows). Fixed by adding rows; final scan: 0 unregistered. Rerun the scan after any config change (`sh tools/run-pipeline.sh --from scan`).
- All 93,259 `return;` lines fall in 6 classes, each explained: return after a failed literal dispatch (38,571), `ctx->pc = T; return;` (28,897 as above, all targets registered), `jr ra` return (9,418 sites, two `return;` lines each: the active one and one in a `PS2X_STRICT_RETURN_DIAGNOSTICS` variant that is compiled out), indirect dispatch returns (1,122: jalr 605, jr 517), checkpoint returns (5,833).
- Indirect dispatches remain run-time only (10,538 sites in the generated code): their targets cannot be checked statically; 4,960 jump-table entries have their targets registered (4 are label-only inside a local switch).
Verdict: 0 unexplained dropped branches in the generated code.

### 2.3 Compile to a native library
`python -I tools/k1_build_clang.py --jobs 4 [--dll]` (K2's flags: clang from the Crimson Skies `compiler` folder, `-O2 -march=x86-64-v2 -ffreestanding -nostdlibinc`, guest-ABI header from K2's `ps2xRuntime/include`, read only; 64 files per translation unit; BELOW_NORMAL priority, upper 8 cores, 4 jobs).
- Static library: 35,734 files in 559 batches, 268 s, 0 failures, `work/clang/k1_generated.lib` 92.9 MB (`lld-link /lib`).
- DLL mode (K2's `-DPS2_GUEST_DLL`, `-dll -noentry -nodefaultlib`, K2's `ps2_guest_dll_support.cpp` for memcpy and friends): 293 s, 0 failures, link under 1 s, `work/clang-dll/k1_game.dll` 67.0 MB: no entry point, no import table, exception directory present, exports exactly `k1RegisterResident`. This is a linked native library with every symbol resolved against nothing but itself; it is not an executable (no K1 host/runtime exists until Stage B).
- Generated code compiles with 0 diagnostics shown (K2's `-w` flag suppresses warnings, as in K2).

## 3. Changes to K2-derived scripts (what, why)
| File (copy of) | Change | Why |
|---|---|---|
| `tools/fix_ghidra_csv.py` (K2 `tools/py/fix_ghidra_csv.py`) | trim test subtracts the far chunk's own size (`start + body - far_size <= next`) | K1's two folded functions include an 8-byte shared `jr ra` tail in their body size, so K2's `start + body <= next` failed by 8 bytes and stopped the script |
| `tools/make_recomp_config.py` (K2 `make_recomp_config.py`) | ROOT one directory level up; register name `k1RegisterResident`; `[patches]` section added when the analyzer wrote none; jump tables from the two toml files merged and asserted (339); `analysis/recomp_overrides.json` empty | K1 layout; analyzer made no patches; K1 needs the jump tables the analyzer did not find. K2's unbind list (pow, fabs, sprintf, rand, `_mbtowc_r`, `__ieee754_rem_pio2f`) and COP2 patch are NOT applied yet: they are runtime findings (A3/Stage B) |
| `tools/k1_gapfill_lib.py` (K2 `merge_resident_csv.py`, helpers only) | BOOT_BASE 0x200000, pointer range to K1 text end 0x39F37C; the "two printable words = text" rule skips COP2 words | K1 addresses; K1's VU0 code was rejected as ASCII |
| `tools/run-pipeline.sh` (K2 `run-pipeline.sh`) | steps ghidra analyzer config recomp scan; no extract/elf/overlays/build; low priority via `cmd start /low /affinity FF00`; `MSYS2_ARG_CONV_EXCL` | no overlays, no build tree yet |
| `tools/k1_build_clang.py` (K2 `build_game_clang.py`) | one static set, no DLL/overlay/audit modes, K2's flags kept | A2 only needs "compiles and archives" |
New tools: `k1_jumptables.py`, `k1_merge_rows.py`, `k1_scan_generated.py`, `run-ghidra.sh`.

## 4. Open items and risks for later stages
- 19 switch sites rely on the run-time dispatch; 3 non-switch `jr` and 355 `jalr` sites too. The runtime table must resolve any registered address (K2's does).
- K2's HLE unbinds (pow, fabs, sprintf, rand...) probably apply to K1 (same newlib; unverified): A3/Stage B.
- Gap rows (804, 35 KB) include SDK/VU0 helper code; whether they are reachable is unknown until runtime. Unreferenced rows cost nothing.
- 24 `thunk` rows came from Ghidra itself.
- Executable not linked: no K1 host exists yet (that is Stage B); the library is compile-only evidence.
