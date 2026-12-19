"""Writes docs\\stage-a-reconciliation.md from the recon_ outputs (items 1-5). Read-only on game data."""
import json, importlib.util, os, collections, struct
T = r"F:\Kessen\k1proj"
D = json.load(open(os.path.join(T, 'work', 'recon_dataword.json')))
U = D['unresolved']
# strict block-start check (A1 wording: after jr/j/b + delay slot, or a stack prologue)
spec = importlib.util.spec_from_file_location("k1jt", os.path.join(T, "tools", "k1_jumptables.py"))
jt = importlib.util.module_from_spec(spec); spec.loader.exec_module(jt)
img = jt.Img(r"F:\Kessen\work\k1\files\SLUS_200.98")
def strict(t):
    p2, p1 = img.word(t - 8), img.word(t - 4)
    if p2 is None or p1 is None: return False
    jr_b = (p2 >> 26) == 0 and (p2 & 63) == 8 or (p2 >> 26) == 2 or ((p2 >> 26) == 4 and ((p2 >> 21) & 31) == 0 and ((p2 >> 16) & 31) == 0)
    return jr_b
strict_n = sum(1 for o in U if strict(int(o['value'], 16)))
secs = ['.rodata', '.data', '.vudata', '.gcc_except_table', '.sdata', '.lit4', 'padding/other']
cls = collections.Counter(o['classification'] for o in U)
sec_unres = collections.Counter(o['section'] for o in U)
rows = []
for i, o in enumerate(U, 1):
    prev = o['prev'] + (f" {o['prev_val']}" if o['prev'] == 'text-ptr' else '')
    nxt = o['next'] + (f" {o['next_val']}" if o['next'] == 'text-ptr' else '')
    rows.append(f"| {i} | {o['addr']} | {o['section']} | {o['value']} | {o['target_row'] or 'none'} | {prev} | {nxt} | {o['run_len_text_ptrs']} | {'yes' if o['block_start'] else 'no'} | {', '.join(o['code_refs']) or 'none found'} | {o['classification']} |")
TABLE = "\n".join(rows)
doc = f"""# Kessen I Stage A reconciliation (bookkeeping, static only)

Date 2026-12-15. Read-only on game data and on D:\\Kessen II; nothing launched; `F:\\Kessen\\k1proj\\app` and `generated` not touched. Scripts: `tools\\recon_*.py` (each runs with `python -I`). Raw outputs: `work\\recon_dataword.json` (local, game-derived).

## Summary (10 lines)
1. IOP modules: the "14" in the plan counts IOPRP16.IMG (an IOP image, a container), so the plan's 14 + 2 is 13 IRX + the image + 2 drivers; Stage A's "13 + 2" leaves out the image. 10 modules are loaded by the ELF, 5 are not named in it, the image is loaded as the reset image.
2. KESSOUND imports: 60, not 59. 32 handled by the kernel-service table, 27 by other loaded modules, 1 unhandled (cdvdman#39). The 60 is the right total; the "59" was a slip.
3. Function rows: 35,733 = 35,686 in the categories + 47 named SDK rows (16-byte stubs at 0x39A6A0-0x39AEE0). The `entry` row is counted under entry labels.
4. Data words: .rodata 163 of 5,834 unresolved (2.8%), .data 128 of 1,048 (12.2%), others 15 of 25. Total 306 of 6,907 (4.4%). .rodata alone is still above the 2% limit. Classes: 10 code pointer, 135 not code (evidence), 161 ambiguous.
5. A3 names: the correct count is 223 of 244 = 91.4% (not 222 of 243). A3 lost sceGsResetGraph when it split the K2 list on commas, one of which sits inside a comment. The PASS does not change.
6. Open: the 37 unresolved targets that look like code block starts (after a branch) need a rule the team agrees on; the A1 statement "none is a block start" holds only under the strict jr/j/b definition ({strict_n} of 306 under that definition).
7. Open: gp-relative data references could not be checked, because no instruction loads $gp in the ELF (the A3 value 0x4B77F0 is not re-derived here).
8. Nine code-pointer words in .gcc_except_table (probably exception landing pads) point into rows that exist (entry_0038FCC0 and others): code inside recovered functions, not missing rows.
9. One .rodata word (0x4A78B8 -> 0x37C260) lies in a run of 12 text pointers and points at a block start: a candidate unrecovered jump table; check in Stage B.
10. Correction list for earlier reports: A3 line "222 of 243" and "223/244" note; A1 "none is a block start" wording; A4 KESSOUND "59". No other file was edited.

## 1. IOP module inventory
Files: `F:\\Kessen\\work\\k1\\files\\MODULES\\` (14 entries) and the two root drivers (`KESSOUND.IRX`, `KOEIADS.IRX`). ELF check: `tools\\recon_iop.py` (names in SLUS_200.98).

| Group | Files | Loaded by ELF | Not named in ELF |
|---|---|---|---|
| MODULES IRX | 13 | 8: SIO2MAN, MCMAN, MCSERV, PADMAN, LIBSD, MODHSYN, MODMIDI, MODMSIN | 5: MODDELAY, MODMONO, MODSSYN, MTAPMAN, SDRDRV |
| Root drivers | 2 | 2: KOEIADS, KESSOUND | 0 |
| IOP image (container) | 1 (IOPRP16.IMG) | loaded as the reset image (named in ELF) | - |
| Total on disc | 16 files | 10 modules + image | 5 |

IOPRP16.IMG holds 4 modules by ROMDIR (plus the RESET, ROMDIR, EXTINFO structural entries): SIFCMD (9,441 B), FILEIO (9,085 B), CDVDMAN (38,581 B), CDVDFSV (34,437 B). Not executed as separate files (see A4).

Missing/extra item: the plan's "14" = 13 IRX + IOPRP16.IMG. Stage A's "13 + 2" omitted the image, so the reconciled count is 13 IRX + 1 image + 2 drivers = 16 files, of which 10 are loaded modules.

## 2. KESSOUND and KOEIADS import counts (`tools\\recon_kessound.py`, raw import tables)
Categories are mutually exclusive, in K2 dispatch order (kernel-service table first, then a loaded module's export, else unhandled).

| Module | Total imports | Kernel service (HLE) | Other loaded module | Unhandled |
|---|---|---|---|---|
| KESSOUND (13 import entries) | 60 | 32 (cdvdman 6, thbase 6, timrman 5, thsemap 4, sifcmd 4, intrman 3, sifman 2, sysmem 1, loadcore 1) | 27 (libsd 5, modhsyn 12, modmidi 7, modmsin 3) | 1 (cdvdman#39) |
| KOEIADS (11 import entries) | 57 | 47 | 9 (libsd) | 1 (cdvdman#39) |

KESSOUND: 32 + 27 + 1 = 60. The "59" in Stage A was a miscount. The raw matrix rows (`work\\a4_matrix_rows.json`) also total 60. cdvdman#39 is "MISSING-LIB" in the matrix and "unhandled" here: same case.

## 3. Function rows (`analysis\\kessen1_ghidra.merged.csv`, 35,733 rows; `tools\\recon_rows.py`, `recon_rows_named.py`, `recon_rows_stubs.py`)

| Category | Rows |
|---|---|
| FUN_ | 4,884 |
| entry_ labels | 27,641 |
| bare `entry` (ELF entry 0x200008) | 1 |
| caseD_ | 2,092 |
| gap_ | 804 |
| ptr_ | 107 |
| thunk | 24 |
| case_ | 17 |
| xref_ | 2 |
| default | 114 |
| named SDK rows (missing from the Stage A category list) | 47 |
| **Total** | **35,733** |

The 47 rows are all named (SetGsCrt, _Exit, CreateThread, SleepThread, WaitSema, sceSifSetDma, Deci2Call, and so on), each 16 bytes, at 0x39A6A0-0x39AEE0. The 1 `entry` row is counted in the "27,642 entry label rows" of the Stage A report. None of the 47 start addresses is a stub from the analyzer list (those stubs are FUN_/gap_ rows), so the names come from the Ghidra label export; their origin is not traced here. Row names are not unique: caseD_N repeats per function (e.g., caseD_0 244 times), so names cannot be used as keys.

## 4. Data words pointing into .text (`tools\\recon_dataword.py`; census logic reused from `tools\\k1_jumptables.py`)
Reproduced: 6,907 words; in recovered table 4,960, function-row start 1,641, inside function not start 301, no row 5. Unresolved 306 = 301 + 5, as before.

| Section (ELF) | Words pointing into .text | Unresolved | Unresolved share |
|---|---|---|---|
| .rodata | 5,834 | 163 | 2.8% |
| .data | 1,048 | 128 | 12.2% |
| .rodata + .data | 6,882 | 291 | 4.2% |
| .gcc_except_table | 21 | 13 | - |
| .sdata | 3 | 1 | - |
| .vudata | 1 | 1 | - |
| .lit4 | 0 | 0 | - |
| **All data segment** | **6,907** | **306** | **4.4%** |

The plan's criterion names .rodata. On .rodata alone the rate is 2.8%, above the 2% limit, so the REPRICE stands by the letter.

Classification rules (fixed before reading the table):
- code pointer: target is a block start (after a jump or branch and its delay slot) AND (word is in a run of at least 2 text pointers OR code refers to it).
- not code (evidence): target is not a block start, no code refers to the word, neither neighbour is a text pointer, and at least one neighbour is float-like, a small integer or zero.
- ambiguous: everything else.
Result: code pointer 10, not code (evidence) 135, ambiguous 161 (sum 306). Block-start test (after a branch or jump and its delay slot): 37 targets, of which 10 are code pointers and 27 ambiguous. Under the strict jr/j/b-only definition, {strict_n} targets are block starts (matches the A1 statement).

Code references: found by scanning .text for lui plus load/add pairs that form the exact address: 2 words. The gp-relative check was not possible (see summary item 7). Absence of a found reference is not proof of none.

Per-word table (all 306; prev/next: text pointer value shown when that is the kind; run = length of the run of text-pointer words containing it):

| # | Address | Section | Value | Containing row | Prev | Next | Run | Block start (after branch) | Code refs | Class |
|---|---|---|---|---|---|---|---|---|---|---|
{TABLE}

## 5. A3 bound-name count (K2 list: `D:\\Kessen II\\work\\recomp\\kessen2.toml`, read only)
- The K2 list has 244 entries (244 lines, 244 distinct names, no duplicate addresses, every line parses).
- The A3 script (`tools\\a3_names.py`) splits the list on commas. Entry sceCdDiskReady has a comment containing commas, so the next entry (sceGsResetGraph) was swallowed and lost. Its parse gave 243.
- Correct count: 223 of 244 found in the K1 list = 91.4% (PASS, limit 90%). The correct form is 223/244; 222/244 would mix a stale count.
- Not found (21, same set as A3): InitAlarm, InitThread, _sceFsSemInit, _sceSifLoadModuleBuffer, iRotateThreadReadyQueue, memcmp, sceCdDelayThread, sceCdMmode, sceCdStSeekF, sceDmaPause, sceFsReset, sceGsSyncVCallback, sceMcChangeThreadPriority, sceMcGetSlotMax, scePadEnterPressMode, scePadExitPressMode, scePadGetFrameCount, scePadSetWarningLevel, sceSifAllocSysMemory, sceSifLoadFileReset, sceSifSearchModuleByAddress.

## Open items
- The 37 targets that look like after-branch block starts (inside functions, no row start) need a decision: count them as code targets (then the plan's "100% of block starts" fails for them) or as basic blocks inside a row. Proposed check: each is inside a recovered row, so generated code exists; the risk is only indirect calls to them, which the runtime table must register.
- .data unresolved share is 12.2%: the .data words should be checked by section once Stage B runs.
- gp value: no instruction loads $gp in the ELF, so the A3 gp-based candidate (0x4B77F0) is not confirmed here.
- The A1 wording "none is a block start" depends on the definition; see above.
"""
open(os.path.join(T, 'docs', 'stage-a-reconciliation.md'), 'w', encoding='utf-8', newline='\n').write(doc)
print("written", len(doc), "chars; table rows", len(rows), "strict block starts", strict_n, "cls", dict(cls), "sec", dict(sec_unres))
