# Kessen I Stage A reconciliation (bookkeeping, static only)

Date 2026-12-15. Read-only on game data and on D:\Kessen II; nothing launched; `E:\Kessen\k1proj\app` and `generated` not touched. Scripts: `tools\recon_*.py` (each runs with `python -I`). Raw outputs: `work\recon_dataword.json` (local, game-derived).

## Summary (10 lines)
1. IOP modules: the "14" in the plan counts IOPRP16.IMG (an IOP image, a container), so the plan's 14 + 2 is 13 IRX + the image + 2 drivers; Stage A's "13 + 2" leaves out the image. 10 modules are loaded by the ELF, 5 are not named in it, the image is loaded as the reset image.
2. KESSOUND imports: 60, not 59. 32 handled by the kernel-service table, 27 by other loaded modules, 1 unhandled (cdvdman#39). The 60 is the right total; the "59" was a slip.
3. Function rows: 35,733 = 35,686 in the categories + 47 named SDK rows (16-byte stubs at 0x39A6A0-0x39AEE0). The `entry` row is counted under entry labels.
4. Data words: .rodata 163 of 5,834 unresolved (2.8%), .data 128 of 1,048 (12.2%), others 15 of 25. Total 306 of 6,907 (4.4%). .rodata alone is still above the 2% limit. Classes: 10 code pointer, 135 not code (evidence), 161 ambiguous.
5. A3 names: the correct count is 223 of 244 = 91.4% (not 222 of 243). A3 lost sceGsResetGraph when it split the K2 list on commas, one of which sits inside a comment. The PASS does not change.
6. Open: the 37 unresolved targets that look like code block starts (after a branch) need a rule the team agrees on; the A1 statement "none is a block start" holds only under the strict jr/j/b definition (0 of 306 under that definition).
7. Open: gp-relative data references could not be checked, because no instruction loads $gp in the ELF (the A3 value 0x4B77F0 is not re-derived here).
8. Nine code-pointer words in .gcc_except_table (probably exception landing pads) point into rows that exist (entry_0038FCC0 and others): code inside recovered functions, not missing rows.
9. One .rodata word (0x4A78B8 -> 0x37C260) lies in a run of 12 text pointers and points at a block start: a candidate unrecovered jump table; check in Stage B.
10. Correction list for earlier reports: A3 line "222 of 243" and "223/244" note; A1 "none is a block start" wording; A4 KESSOUND "59". No other file was edited.

## 1. IOP module inventory
Files: `E:\Kessen\work\k1\files\MODULES\` (14 entries) and the two root drivers (`KESSOUND.IRX`, `KOEIADS.IRX`). ELF check: `tools\recon_iop.py` (names in SLUS_200.98).

| Group | Files | Loaded by ELF | Not named in ELF |
|---|---|---|---|
| MODULES IRX | 13 | 8: SIO2MAN, MCMAN, MCSERV, PADMAN, LIBSD, MODHSYN, MODMIDI, MODMSIN | 5: MODDELAY, MODMONO, MODSSYN, MTAPMAN, SDRDRV |
| Root drivers | 2 | 2: KOEIADS, KESSOUND | 0 |
| IOP image (container) | 1 (IOPRP16.IMG) | loaded as the reset image (named in ELF) | - |
| Total on disc | 16 files | 10 modules + image | 5 |

IOPRP16.IMG holds 4 modules by ROMDIR (plus the RESET, ROMDIR, EXTINFO structural entries): SIFCMD (9,441 B), FILEIO (9,085 B), CDVDMAN (38,581 B), CDVDFSV (34,437 B). Not executed as separate files (see A4).

Missing/extra item: the plan's "14" = 13 IRX + IOPRP16.IMG. Stage A's "13 + 2" omitted the image, so the reconciled count is 13 IRX + 1 image + 2 drivers = 16 files, of which 10 are loaded modules.

## 2. KESSOUND and KOEIADS import counts (`tools\recon_kessound.py`, raw import tables)
Categories are mutually exclusive, in K2 dispatch order (kernel-service table first, then a loaded module's export, else unhandled).

| Module | Total imports | Kernel service (HLE) | Other loaded module | Unhandled |
|---|---|---|---|---|
| KESSOUND (13 import entries) | 60 | 32 (cdvdman 6, thbase 6, timrman 5, thsemap 4, sifcmd 4, intrman 3, sifman 2, sysmem 1, loadcore 1) | 27 (libsd 5, modhsyn 12, modmidi 7, modmsin 3) | 1 (cdvdman#39) |
| KOEIADS (11 import entries) | 57 | 47 | 9 (libsd) | 1 (cdvdman#39) |

KESSOUND: 32 + 27 + 1 = 60. The "59" in Stage A was a miscount. The raw matrix rows (`work\a4_matrix_rows.json`) also total 60. cdvdman#39 is "MISSING-LIB" in the matrix and "unhandled" here: same case.

## 3. Function rows (`analysis\kessen1_ghidra.merged.csv`, 35,733 rows; `tools\recon_rows.py`, `recon_rows_named.py`, `recon_rows_stubs.py`)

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

## 4. Data words pointing into .text (`tools\recon_dataword.py`; census logic reused from `tools\k1_jumptables.py`)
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
Result: code pointer 10, not code (evidence) 135, ambiguous 161 (sum 306). Block-start test (after a branch or jump and its delay slot): 37 targets, of which 10 are code pointers and 27 ambiguous. Under the strict jr/j/b-only definition, 0 targets are block starts (matches the A1 statement).

Code references: found by scanning .text for lui plus load/add pairs that form the exact address: 2 words. The gp-relative check was not possible (see summary item 7). Absence of a found reference is not proof of none.

Per-word table (all 306; prev/next: text pointer value shown when that is the kind; run = length of the run of text-pointer words containing it):

| # | Address | Section | Value | Containing row | Prev | Next | Run | Block start (after branch) | Code refs | Class |
|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 0x40d1f4 | .data | 0x200050 | entry_00200018 | other | other | 1 | no | none found | ambiguous |
| 2 | 0x40d33c | .data | 0x300000 | entry_002fff98 | other | text-ptr 0x300018 | 2 | no | none found | ambiguous |
| 3 | 0x40d340 | .data | 0x300018 | entry_002fff98 | text-ptr 0x300000 | other | 2 | no | none found | ambiguous |
| 4 | 0x40d350 | .data | 0x380018 | FUN_0037fff8 | other | other | 1 | no | none found | ambiguous |
| 5 | 0x40d378 | .data | 0x380020 | FUN_0037fff8 | other | other | 1 | no | none found | ambiguous |
| 6 | 0x40d3a0 | .data | 0x300068 | entry_00300038 | other | text-ptr 0x200008 | 2 | no | none found | ambiguous |
| 7 | 0x40d3b4 | .data | 0x300078 | entry_00300038 | other | text-ptr 0x200008 | 2 | no | none found | ambiguous |
| 8 | 0x40d3c0 | .data | 0x200060 | entry_00200018 | small-int | other | 1 | no | none found | not code (evidence) |
| 9 | 0x40d3cc | .data | 0x200020 | entry_00200018 | other | small-int | 1 | no | none found | not code (evidence) |
| 10 | 0x40d3d4 | .data | 0x200080 | entry_00200018 | small-int | other | 1 | no | none found | not code (evidence) |
| 11 | 0x40d3e0 | .data | 0x200020 | entry_00200018 | other | small-int | 1 | no | none found | not code (evidence) |
| 12 | 0x40d3f0 | .data | 0x300080 | entry_00300038 | other | other | 1 | no | none found | ambiguous |
| 13 | 0x40d404 | .data | 0x3000a8 | entry_00300038 | other | other | 1 | no | none found | ambiguous |
| 14 | 0x40d438 | .data | 0x380070 | FUN_00380060 | other | other | 1 | no | none found | ambiguous |
| 15 | 0x40d4a8 | .data | 0x200020 | entry_00200018 | other | other | 1 | no | none found | ambiguous |
| 16 | 0x40d4bc | .data | 0x200020 | entry_00200018 | other | other | 1 | no | none found | ambiguous |
| 17 | 0x40d4d0 | .data | 0x200020 | entry_00200018 | other | small-int | 1 | no | none found | not code (evidence) |
| 18 | 0x40d4e4 | .data | 0x200020 | entry_00200018 | other | other | 1 | no | none found | ambiguous |
| 19 | 0x40d4f8 | .data | 0x200020 | entry_00200018 | other | other | 1 | no | none found | ambiguous |
| 20 | 0x40d50c | .data | 0x200020 | entry_00200018 | other | other | 1 | no | none found | ambiguous |
| 21 | 0x40d514 | .data | 0x200098 | entry_00200018 | other | other | 1 | no | none found | ambiguous |
| 22 | 0x40d520 | .data | 0x200020 | entry_00200018 | other | other | 1 | no | none found | ambiguous |
| 23 | 0x40d528 | .data | 0x2000d8 | FUN_002000c0 | other | other | 1 | no | none found | ambiguous |
| 24 | 0x40d534 | .data | 0x200020 | entry_00200018 | other | small-int | 1 | no | none found | not code (evidence) |
| 25 | 0x40d638 | .data | 0x300030 | entry_002fff98 | small-int | other | 1 | yes | none found | ambiguous |
| 26 | 0x40d640 | .data | 0x300000 | entry_002fff98 | other | other | 1 | no | none found | ambiguous |
| 27 | 0x40d64c | .data | 0x300030 | entry_002fff98 | small-int | other | 1 | yes | none found | ambiguous |
| 28 | 0x40d654 | .data | 0x300000 | entry_002fff98 | other | other | 1 | no | none found | ambiguous |
| 29 | 0x40d660 | .data | 0x300030 | entry_002fff98 | small-int | other | 1 | yes | none found | ambiguous |
| 30 | 0x40d668 | .data | 0x300000 | entry_002fff98 | other | other | 1 | no | none found | ambiguous |
| 31 | 0x40d674 | .data | 0x300030 | entry_002fff98 | small-int | other | 1 | yes | none found | ambiguous |
| 32 | 0x40d67c | .data | 0x300000 | entry_002fff98 | other | other | 1 | no | none found | ambiguous |
| 33 | 0x40d688 | .data | 0x300030 | entry_002fff98 | small-int | other | 1 | yes | none found | ambiguous |
| 34 | 0x40d690 | .data | 0x300000 | entry_002fff98 | other | other | 1 | no | none found | ambiguous |
| 35 | 0x40d69c | .data | 0x300030 | entry_002fff98 | small-int | other | 1 | yes | none found | ambiguous |
| 36 | 0x40d6a4 | .data | 0x300000 | entry_002fff98 | other | other | 1 | no | none found | ambiguous |
| 37 | 0x40d6b0 | .data | 0x300030 | entry_002fff98 | small-int | other | 1 | yes | none found | ambiguous |
| 38 | 0x40d6b8 | .data | 0x300000 | entry_002fff98 | other | other | 1 | no | none found | ambiguous |
| 39 | 0x40d6c4 | .data | 0x300030 | entry_002fff98 | small-int | other | 1 | yes | none found | ambiguous |
| 40 | 0x40d6cc | .data | 0x300000 | entry_002fff98 | other | other | 1 | no | none found | ambiguous |
| 41 | 0x40d6d8 | .data | 0x300030 | entry_002fff98 | small-int | other | 1 | yes | none found | ambiguous |
| 42 | 0x40d6e0 | .data | 0x300000 | entry_002fff98 | other | other | 1 | no | none found | ambiguous |
| 43 | 0x40d6f4 | .data | 0x3000c0 | entry_00300038 | other | other | 1 | no | none found | ambiguous |
| 44 | 0x40d708 | .data | 0x3000c0 | entry_00300038 | other | other | 1 | no | none found | ambiguous |
| 45 | 0x40d71c | .data | 0x3000d8 | entry_003000c8 | other | other | 1 | no | none found | ambiguous |
| 46 | 0x40d730 | .data | 0x3000c0 | entry_00300038 | other | other | 1 | no | none found | ambiguous |
| 47 | 0x40d744 | .data | 0x300098 | entry_00300038 | other | other | 1 | no | none found | ambiguous |
| 48 | 0x40d758 | .data | 0x300078 | entry_00300038 | other | other | 1 | no | none found | ambiguous |
| 49 | 0x40d76c | .data | 0x3000a8 | entry_00300038 | other | other | 1 | no | none found | ambiguous |
| 50 | 0x40d778 | .data | 0x200020 | entry_00200018 | other | other | 1 | no | none found | ambiguous |
| 51 | 0x40d780 | .data | 0x200080 | entry_00200018 | other | other | 1 | no | none found | ambiguous |
| 52 | 0x40d78c | .data | 0x200020 | entry_00200018 | other | other | 1 | no | none found | ambiguous |
| 53 | 0x40d794 | .data | 0x200060 | entry_00200018 | other | other | 1 | no | none found | ambiguous |
| 54 | 0x40d7a0 | .data | 0x200020 | entry_00200018 | other | other | 1 | no | none found | ambiguous |
| 55 | 0x40d7a8 | .data | 0x2000a0 | entry_00200018 | other | float-like | 1 | no | none found | not code (evidence) |
| 56 | 0x40d7b4 | .data | 0x200020 | entry_00200018 | other | other | 1 | no | none found | ambiguous |
| 57 | 0x40d7bc | .data | 0x200080 | entry_00200018 | other | float-like | 1 | no | none found | not code (evidence) |
| 58 | 0x40d7c8 | .data | 0x200020 | entry_00200018 | other | other | 1 | no | none found | ambiguous |
| 59 | 0x40d7d0 | .data | 0x200060 | entry_00200018 | other | other | 1 | no | none found | ambiguous |
| 60 | 0x40d7dc | .data | 0x200020 | entry_00200018 | other | other | 1 | no | none found | ambiguous |
| 61 | 0x40d7e4 | .data | 0x2000a0 | entry_00200018 | other | other | 1 | no | none found | ambiguous |
| 62 | 0x40d7f0 | .data | 0x200020 | entry_00200018 | other | other | 1 | no | none found | ambiguous |
| 63 | 0x40d7f8 | .data | 0x200080 | entry_00200018 | other | other | 1 | no | none found | ambiguous |
| 64 | 0x40d804 | .data | 0x200020 | entry_00200018 | other | other | 1 | no | none found | ambiguous |
| 65 | 0x40d80c | .data | 0x200060 | entry_00200018 | other | float-like | 1 | no | none found | not code (evidence) |
| 66 | 0x40d818 | .data | 0x200020 | entry_00200018 | other | other | 1 | no | none found | ambiguous |
| 67 | 0x40d820 | .data | 0x2000a0 | entry_00200018 | other | other | 1 | no | none found | ambiguous |
| 68 | 0x40d87c | .data | 0x240010 | entry_00240000 | other | other | 1 | no | none found | ambiguous |
| 69 | 0x40d890 | .data | 0x200020 | entry_00200018 | other | other | 1 | no | none found | ambiguous |
| 70 | 0x40d898 | .data | 0x200098 | entry_00200018 | other | other | 1 | no | none found | ambiguous |
| 71 | 0x40d8a4 | .data | 0x300030 | entry_002fff98 | small-int | other | 1 | yes | none found | ambiguous |
| 72 | 0x40d8dc | .data | 0x200130 | FUN_00200128 | other | other | 1 | no | none found | ambiguous |
| 73 | 0x40d8f0 | .data | 0x200130 | FUN_00200128 | other | other | 1 | no | none found | ambiguous |
| 74 | 0x40d92c | .data | 0x3000f8 | entry_003000dc | other | other | 1 | no | none found | ambiguous |
| 75 | 0x40d940 | .data | 0x300180 | entry_00300154 | other | other | 1 | no | none found | ambiguous |
| 76 | 0x40d960 | .data | 0x380048 | FUN_0037fff8 | other | other | 1 | yes | none found | ambiguous |
| 77 | 0x40d9f4 | .data | 0x300058 | entry_00300038 | other | other | 1 | no | none found | ambiguous |
| 78 | 0x40da3c | .data | 0x300018 | entry_002fff98 | other | other | 1 | no | none found | ambiguous |
| 79 | 0x40da50 | .data | 0x300030 | entry_002fff98 | other | other | 1 | yes | none found | ambiguous |
| 80 | 0x40da64 | .data | 0x300060 | entry_00300038 | other | other | 1 | no | none found | ambiguous |
| 81 | 0x40da78 | .data | 0x3000a8 | entry_00300038 | other | other | 1 | no | none found | ambiguous |
| 82 | 0x40da8c | .data | 0x3000c0 | entry_00300038 | other | other | 1 | no | none found | ambiguous |
| 83 | 0x40dad0 | .data | 0x3000e0 | entry_003000dc | other | other | 1 | no | none found | ambiguous |
| 84 | 0x40dbcc | .data | 0x300014 | entry_002fff98 | other | other | 1 | no | none found | ambiguous |
| 85 | 0x40dbd4 | .data | 0x280160 | FUN_00280128 | other | other | 1 | no | none found | ambiguous |
| 86 | 0x40dbe0 | .data | 0x300028 | entry_002fff98 | other | other | 1 | no | none found | ambiguous |
| 87 | 0x40dbf4 | .data | 0x300014 | entry_002fff98 | other | other | 1 | no | none found | ambiguous |
| 88 | 0x40dc08 | .data | 0x300028 | entry_002fff98 | other | other | 1 | no | none found | ambiguous |
| 89 | 0x40dc1c | .data | 0x300000 | entry_002fff98 | other | other | 1 | no | none found | ambiguous |
| 90 | 0x40dc30 | .data | 0x300064 | entry_00300038 | other | other | 1 | no | none found | ambiguous |
| 91 | 0x40dc44 | .data | 0x300078 | entry_00300038 | other | other | 1 | no | none found | ambiguous |
| 92 | 0x40dc58 | .data | 0x300000 | entry_002fff98 | other | other | 1 | no | none found | ambiguous |
| 93 | 0x40dc6c | .data | 0x3000a0 | entry_00300038 | other | other | 1 | no | none found | ambiguous |
| 94 | 0x40dd2c | .data | 0x200020 | entry_00200018 | other | other | 1 | no | none found | ambiguous |
| 95 | 0x40dd34 | .data | 0x200080 | entry_00200018 | other | float-like | 1 | no | none found | not code (evidence) |
| 96 | 0x40dd40 | .data | 0x200020 | entry_00200018 | other | other | 1 | no | none found | ambiguous |
| 97 | 0x40dd48 | .data | 0x200080 | entry_00200018 | other | float-like | 1 | no | none found | not code (evidence) |
| 98 | 0x40dd68 | .data | 0x280030 | entry_0027fffc | other | other | 1 | no | none found | ambiguous |
| 99 | 0x40dd70 | .data | 0x3000d8 | entry_003000c8 | other | other | 1 | no | none found | ambiguous |
| 100 | 0x40dd7c | .data | 0x280030 | entry_0027fffc | other | other | 1 | no | none found | ambiguous |
| 101 | 0x40dd84 | .data | 0x3000d8 | entry_003000c8 | other | other | 1 | no | none found | ambiguous |
| 102 | 0x40dd90 | .data | 0x280030 | entry_0027fffc | other | other | 1 | no | none found | ambiguous |
| 103 | 0x40dd98 | .data | 0x3000d8 | entry_003000c8 | other | other | 1 | no | none found | ambiguous |
| 104 | 0x40dda4 | .data | 0x280030 | entry_0027fffc | other | other | 1 | no | none found | ambiguous |
| 105 | 0x40ddac | .data | 0x3000d8 | entry_003000c8 | other | other | 1 | no | none found | ambiguous |
| 106 | 0x40ddb8 | .data | 0x280030 | entry_0027fffc | other | other | 1 | no | none found | ambiguous |
| 107 | 0x40ddc0 | .data | 0x3000d8 | entry_003000c8 | other | float-like | 1 | no | none found | not code (evidence) |
| 108 | 0x40ddcc | .data | 0x280030 | entry_0027fffc | other | other | 1 | no | none found | ambiguous |
| 109 | 0x40ddd4 | .data | 0x3000d8 | entry_003000c8 | other | float-like | 1 | no | none found | not code (evidence) |
| 110 | 0x40dde0 | .data | 0x280030 | entry_0027fffc | other | other | 1 | no | none found | ambiguous |
| 111 | 0x40dde8 | .data | 0x3000d8 | entry_003000c8 | other | float-like | 1 | no | none found | not code (evidence) |
| 112 | 0x40ddf4 | .data | 0x280030 | entry_0027fffc | other | other | 1 | no | none found | ambiguous |
| 113 | 0x40ddfc | .data | 0x200098 | entry_00200018 | other | float-like | 1 | no | none found | not code (evidence) |
| 114 | 0x40de10 | .data | 0x2700a8 | FUN_00270028 | other | float-like | 1 | no | none found | not code (evidence) |
| 115 | 0x40de74 | .data | 0x3000d8 | entry_003000c8 | other | other | 1 | no | none found | ambiguous |
| 116 | 0x412b28 | .data | 0x2d0020 | entry_002cffd8 | other | other | 1 | no | none found | ambiguous |
| 117 | 0x41568c | .data | 0x320004 | entry_0031fff8 | other | other | 1 | no | none found | ambiguous |
| 118 | 0x43e500 | .data | 0x2d0020 | entry_002cffd8 | other | other | 1 | no | none found | ambiguous |
| 119 | 0x43e508 | .data | 0x2d0020 | entry_002cffd8 | other | other | 1 | no | none found | ambiguous |
| 120 | 0x440c04 | .data | 0x250040 | entry_00250030 | other | other | 1 | no | none found | ambiguous |
| 121 | 0x440cac | .data | 0x2c0040 | entry_002c0024 | other | other | 1 | no | none found | ambiguous |
| 122 | 0x440cf4 | .data | 0x2f0040 | FUN_002f0010 | other | other | 1 | no | none found | ambiguous |
| 123 | 0x440d0c | .data | 0x210040 | FUN_00210028 | small-int | other | 1 | no | none found | not code (evidence) |
| 124 | 0x440d24 | .data | 0x2e0040 | entry_002e0038 | other | other | 1 | no | none found | ambiguous |
| 125 | 0x440d3c | .data | 0x210040 | FUN_00210028 | small-int | other | 1 | no | none found | not code (evidence) |
| 126 | 0x440dc0 | .data | 0x310040 | entry_00310024 | other | other | 1 | yes | none found | ambiguous |
| 127 | 0x440dd8 | .data | 0x330040 | entry_0033003c | other | other | 1 | no | none found | ambiguous |
| 128 | 0x440e08 | .data | 0x350040 | entry_0034ffd0 | other | other | 1 | no | none found | ambiguous |
| 129 | 0x454cbc | .vudata | 0x20055c | FUN_00200558 | other | other | 1 | no | none found | ambiguous |
| 130 | 0x459df4 | .rodata | 0x20bb18 | FUN_0020bb10 | other | zero | 1 | no | none found | not code (evidence) |
| 131 | 0x459e10 | .rodata | 0x30bb18 | entry_0030bad0 | other | zero | 1 | no | none found | not code (evidence) |
| 132 | 0x45c868 | .rodata | 0x30b014 | entry_0030b000 | other | float-like | 1 | no | none found | not code (evidence) |
| 133 | 0x45cad0 | .rodata | 0x309c14 | entry_00309bd0 | other | float-like | 1 | no | none found | not code (evidence) |
| 134 | 0x45daa8 | .rodata | 0x280110 | entry_002800f8 | other | float-like | 1 | no | none found | not code (evidence) |
| 135 | 0x45e064 | .rodata | 0x20ad14 | entry_0020acd8 | other | float-like | 1 | yes | none found | ambiguous |
| 136 | 0x45e084 | .rodata | 0x30ad14 | entry_0030ad10 | other | float-like | 1 | no | none found | not code (evidence) |
| 137 | 0x45eb10 | .rodata | 0x20a318 | entry_0020a30c | other | zero | 1 | no | none found | not code (evidence) |
| 138 | 0x45f1a0 | .rodata | 0x200110 | FUN_002000f8 | other | float-like | 1 | no | none found | not code (evidence) |
| 139 | 0x45f1bc | .rodata | 0x300110 | entry_00300100 | other | float-like | 1 | no | none found | not code (evidence) |
| 140 | 0x4601d4 | .rodata | 0x202f10 | entry_00202ea0 | other | float-like | 1 | no | none found | not code (evidence) |
| 141 | 0x46037c | .rodata | 0x302f10 | entry_00302ef4 | other | float-like | 1 | no | none found | not code (evidence) |
| 142 | 0x460578 | .rodata | 0x209914 | gap_00209908 | other | float-like | 1 | no | none found | not code (evidence) |
| 143 | 0x460720 | .rodata | 0x309914 | entry_003098ec | other | float-like | 1 | yes | none found | ambiguous |
| 144 | 0x460f34 | .rodata | 0x28b520 | FUN_0028b460 | other | zero | 1 | no | none found | not code (evidence) |
| 145 | 0x4612f8 | .rodata | 0x200820 | entry_00200818 | other | zero | 1 | no | none found | not code (evidence) |
| 146 | 0x461368 | .rodata | 0x300f20 | entry_00300f1c | other | zero | 1 | no | none found | not code (evidence) |
| 147 | 0x461eb4 | .rodata | 0x28e41c | FUN_0028e360 | other | zero | 1 | no | none found | not code (evidence) |
| 148 | 0x461ed0 | .rodata | 0x38e41c | entry_0038e3e4 | other | zero | 1 | no | none found | not code (evidence) |
| 149 | 0x4628c4 | .rodata | 0x20e020 | caseD_4 | other | zero | 1 | no | none found | not code (evidence) |
| 150 | 0x462e20 | .rodata | 0x200420 | FUN_002003f0 | other | zero | 1 | no | none found | not code (evidence) |
| 151 | 0x462e74 | .rodata | 0x289520 | entry_0028951c | other | zero | 1 | no | none found | not code (evidence) |
| 152 | 0x463034 | .rodata | 0x207620 | FUN_00207548 | other | zero | 1 | no | none found | not code (evidence) |
| 153 | 0x4634f8 | .rodata | 0x20e020 | caseD_4 | other | zero | 1 | no | none found | not code (evidence) |
| 154 | 0x463c14 | .rodata | 0x386e20 | FUN_00386e00 | other | zero | 1 | no | none found | not code (evidence) |
| 155 | 0x463ea4 | .rodata | 0x30e020 | entry_0030dfd4 | other | zero | 1 | no | none found | not code (evidence) |
| 156 | 0x464d78 | .rodata | 0x287520 | entry_00287454 | other | zero | 1 | no | none found | not code (evidence) |
| 157 | 0x46581c | .rodata | 0x20c020 | gap_0020bfd8 | other | zero | 1 | no | none found | not code (evidence) |
| 158 | 0x466ea4 | .rodata | 0x280114 | entry_002800f8 | other | float-like | 1 | yes | none found | ambiguous |
| 159 | 0x46741c | .rodata | 0x300110 | entry_00300100 | other | float-like | 1 | no | none found | not code (evidence) |
| 160 | 0x46a90c | .rodata | 0x305a14 | entry_003058bc | other | float-like | 1 | no | none found | not code (evidence) |
| 161 | 0x46adac | .rodata | 0x209814 | gap_002097d8 | other | float-like | 1 | no | none found | not code (evidence) |
| 162 | 0x46adc8 | .rodata | 0x309814 | entry_003097cc | other | float-like | 1 | no | none found | not code (evidence) |
| 163 | 0x46c0ac | .rodata | 0x309710 | entry_003096d0 | other | float-like | 1 | no | none found | not code (evidence) |
| 164 | 0x46ce20 | .rodata | 0x208414 | entry_00208400 | other | float-like | 1 | no | none found | not code (evidence) |
| 165 | 0x46d3c0 | .rodata | 0x308414 | entry_003083f0 | other | float-like | 1 | no | none found | not code (evidence) |
| 166 | 0x46dbbc | .rodata | 0x381620 | entry_00381614 | other | zero | 1 | yes | none found | ambiguous |
| 167 | 0x46de3c | .rodata | 0x200920 | entry_0020091c | other | zero | 1 | no | none found | not code (evidence) |
| 168 | 0x46e51c | .rodata | 0x289820 | entry_002897dc | other | zero | 1 | no | none found | not code (evidence) |
| 169 | 0x46e68c | .rodata | 0x20a81c | entry_0020a7f0 | other | zero | 1 | no | none found | not code (evidence) |
| 170 | 0x46efa4 | .rodata | 0x20e020 | caseD_4 | other | zero | 1 | no | none found | not code (evidence) |
| 171 | 0x4704e8 | .rodata | 0x20c020 | gap_0020bfd8 | other | zero | 1 | no | none found | not code (evidence) |
| 172 | 0x470504 | .rodata | 0x306c20 | entry_00306c04 | other | zero | 1 | no | none found | not code (evidence) |
| 173 | 0x470d94 | .rodata | 0x20d11c | FUN_0020d100 | other | zero | 1 | no | none found | not code (evidence) |
| 174 | 0x47135c | .rodata | 0x20e020 | caseD_4 | other | zero | 1 | no | none found | not code (evidence) |
| 175 | 0x47139c | .rodata | 0x287820 | entry_00287810 | other | zero | 1 | yes | none found | ambiguous |
| 176 | 0x4713dc | .rodata | 0x30e020 | entry_0030dfd4 | other | zero | 1 | no | none found | not code (evidence) |
| 177 | 0x471f48 | .rodata | 0x30d11c | entry_0030d0e8 | other | zero | 1 | no | none found | not code (evidence) |
| 178 | 0x472bd0 | .rodata | 0x386e18 | FUN_00386e00 | other | float-like | 1 | no | none found | not code (evidence) |
| 179 | 0x47304c | .rodata | 0x307f18 | entry_00307f04 | other | zero | 1 | no | none found | not code (evidence) |
| 180 | 0x473d08 | .rodata | 0x205218 | FUN_00205040 | other | zero | 1 | yes | none found | ambiguous |
| 181 | 0x473e74 | .rodata | 0x286b14 | FUN_00286a50 | other | float-like | 1 | no | none found | not code (evidence) |
| 182 | 0x474034 | .rodata | 0x386b14 | FUN_00386b08 | other | float-like | 1 | no | none found | not code (evidence) |
| 183 | 0x47492c | .rodata | 0x304a18 | entry_003049f8 | other | float-like | 1 | yes | none found | ambiguous |
| 184 | 0x475ac0 | .rodata | 0x285714 | entry_002856f4 | other | float-like | 1 | no | none found | not code (evidence) |
| 185 | 0x475bf4 | .rodata | 0x385714 | entry_00385710 | other | float-like | 1 | no | none found | not code (evidence) |
| 186 | 0x476f28 | .rodata | 0x300114 | entry_00300100 | other | float-like | 1 | yes | none found | ambiguous |
| 187 | 0x477fd0 | .rodata | 0x30ad18 | entry_0030ad10 | other | float-like | 1 | no | none found | not code (evidence) |
| 188 | 0x479418 | .rodata | 0x20a114 | FUN_0020a0f8 | other | float-like | 1 | no | none found | not code (evidence) |
| 189 | 0x479610 | .rodata | 0x204314 | FUN_002042d8 | other | float-like | 1 | no | none found | not code (evidence) |
| 190 | 0x47962c | .rodata | 0x304314 | entry_003042fc | other | float-like | 1 | no | none found | not code (evidence) |
| 191 | 0x479ac4 | .rodata | 0x30a114 | FUN_0030a0a8 | other | float-like | 1 | no | none found | not code (evidence) |
| 192 | 0x47c0ec | .rodata | 0x20941c | gap_00209418 | other | zero | 1 | no | none found | not code (evidence) |
| 193 | 0x47c400 | .rodata | 0x28b520 | FUN_0028b460 | other | float-like | 1 | no | none found | not code (evidence) |
| 194 | 0x47c534 | .rodata | 0x30941c | entry_00309418 | other | zero | 1 | no | none found | not code (evidence) |
| 195 | 0x47cd6c | .rodata | 0x204920 | FUN_002048c8 | other | zero | 1 | yes | none found | ambiguous |
| 196 | 0x47ce4c | .rodata | 0x304920 | entry_00304904 | other | zero | 1 | no | none found | not code (evidence) |
| 197 | 0x47cfa0 | .rodata | 0x308d20 | entry_00308d18 | other | zero | 1 | no | none found | not code (evidence) |
| 198 | 0x47e3e4 | .rodata | 0x203a18 | caseD_0 | other | zero | 1 | no | none found | not code (evidence) |
| 199 | 0x47e4a4 | .rodata | 0x289520 | entry_0028951c | other | zero | 1 | no | none found | not code (evidence) |
| 200 | 0x47e4c4 | .rodata | 0x207820 | entry_00207800 | other | zero | 1 | yes | none found | ambiguous |
| 201 | 0x481e64 | .rodata | 0x209010 | entry_00208fa4 | other | float-like | 1 | no | none found | not code (evidence) |
| 202 | 0x4824ac | .rodata | 0x280b14 | FUN_00280af0 | other | float-like | 1 | no | none found | not code (evidence) |
| 203 | 0x48268c | .rodata | 0x20d714 | caseD_f | other | float-like | 1 | no | none found | not code (evidence) |
| 204 | 0x4826a8 | .rodata | 0x30d714 | entry_0030d6fc | other | float-like | 1 | no | none found | not code (evidence) |
| 205 | 0x482ad8 | .rodata | 0x309010 | entry_00308fc4 | other | float-like | 1 | no | none found | not code (evidence) |
| 206 | 0x4847b8 | .rodata | 0x30a91c | entry_0030a900 | other | zero | 1 | yes | none found | ambiguous |
| 207 | 0x484cbc | .rodata | 0x307620 | entry_00307608 | other | float-like | 1 | no | none found | not code (evidence) |
| 208 | 0x484e28 | .rodata | 0x30b818 | entry_0030b7b8 | other | float-like | 1 | no | none found | not code (evidence) |
| 209 | 0x484e7c | .rodata | 0x28b520 | FUN_0028b460 | other | float-like | 1 | no | none found | not code (evidence) |
| 210 | 0x485ee0 | .rodata | 0x208420 | entry_00208400 | other | zero | 1 | no | none found | not code (evidence) |
| 211 | 0x486dd4 | .rodata | 0x286818 | entry_002867d8 | other | zero | 1 | no | none found | not code (evidence) |
| 212 | 0x486e34 | .rodata | 0x386818 | entry_00386808 | other | zero | 1 | no | none found | not code (evidence) |
| 213 | 0x487808 | .rodata | 0x207418 | FUN_00207360 | other | zero | 1 | no | none found | not code (evidence) |
| 214 | 0x4899ec | .rodata | 0x209518 | gap_00209510 | other | zero | 1 | no | none found | not code (evidence) |
| 215 | 0x48b4a0 | .rodata | 0x20cf14 | FUN_0020cee8 | other | float-like | 1 | no | none found | not code (evidence) |
| 216 | 0x48bce4 | .rodata | 0x20e818 | entry_0020e7d8 | other | float-like | 1 | no | none found | not code (evidence) |
| 217 | 0x48c08c | .rodata | 0x285420 | entry_00285400 | other | zero | 1 | no | none found | not code (evidence) |
| 218 | 0x48c4c8 | .rodata | 0x385420 | FUN_003853b8 | other | zero | 1 | no | none found | not code (evidence) |
| 219 | 0x48c51c | .rodata | 0x28b520 | FUN_0028b460 | other | zero | 1 | no | none found | not code (evidence) |
| 220 | 0x48c988 | .rodata | 0x208220 | FUN_002081e0 | other | zero | 1 | yes | none found | ambiguous |
| 221 | 0x48e3ac | .rodata | 0x307520 | entry_003074f0 | other | zero | 1 | no | none found | not code (evidence) |
| 222 | 0x48e4e4 | .rodata | 0x289520 | entry_0028951c | other | zero | 1 | no | none found | not code (evidence) |
| 223 | 0x48e638 | .rodata | 0x206220 | entry_00206190 | other | zero | 1 | no | none found | not code (evidence) |
| 224 | 0x491fa4 | .rodata | 0x20c214 | entry_0020c20c | other | float-like | 1 | no | none found | not code (evidence) |
| 225 | 0x492084 | .rodata | 0x30c214 | entry_0030c210 | other | float-like | 1 | no | none found | not code (evidence) |
| 226 | 0x492cb4 | .rodata | 0x280714 | entry_002806fc | other | float-like | 1 | no | none found | not code (evidence) |
| 227 | 0x49455c | .rodata | 0x20ac18 | entry_0020ac10 | other | float-like | 1 | no | none found | not code (evidence) |
| 228 | 0x4948e4 | .rodata | 0x205520 | entry_0020551c | other | zero | 1 | no | none found | not code (evidence) |
| 229 | 0x494e90 | .rodata | 0x28b520 | FUN_0028b460 | other | zero | 1 | no | none found | not code (evidence) |
| 230 | 0x495f14 | .rodata | 0x304f20 | entry_00304ed4 | other | zero | 1 | no | none found | not code (evidence) |
| 231 | 0x4966b4 | .rodata | 0x208320 | entry_002082ec | other | zero | 1 | no | none found | not code (evidence) |
| 232 | 0x496d04 | .rodata | 0x308920 | entry_00308910 | other | zero | 1 | no | none found | not code (evidence) |
| 233 | 0x496e74 | .rodata | 0x289520 | entry_0028951c | other | zero | 1 | no | none found | not code (evidence) |
| 234 | 0x499308 | .rodata | 0x20cc10 | entry_0020cc0c | other | float-like | 1 | no | none found | not code (evidence) |
| 235 | 0x499324 | .rodata | 0x30cc10 | entry_0030cbe0 | other | float-like | 1 | no | none found | not code (evidence) |
| 236 | 0x49997c | .rodata | 0x30cd18 | entry_0030ccd8 | other | float-like | 1 | no | none found | not code (evidence) |
| 237 | 0x49b44c | .rodata | 0x280114 | entry_002800f8 | other | float-like | 1 | yes | none found | ambiguous |
| 238 | 0x49b4a0 | .rodata | 0x38b014 | entry_0038b000 | other | float-like | 1 | no | none found | not code (evidence) |
| 239 | 0x49b9a8 | .rodata | 0x301f14 | entry_00301f00 | other | float-like | 1 | no | none found | not code (evidence) |
| 240 | 0x49bc10 | .rodata | 0x201914 | entry_00201910 | other | float-like | 1 | no | none found | not code (evidence) |
| 241 | 0x49bd9c | .rodata | 0x388418 | entry_00388400 | other | float-like | 1 | no | none found | not code (evidence) |
| 242 | 0x49c040 | .rodata | 0x389c14 | entry_00389bd8 | other | float-like | 1 | no | none found | not code (evidence) |
| 243 | 0x49c4e4 | .rodata | 0x306f14 | entry_00306ef8 | other | float-like | 1 | no | none found | not code (evidence) |
| 244 | 0x49dd34 | .rodata | 0x308820 | entry_00308814 | other | zero | 1 | no | none found | not code (evidence) |
| 245 | 0x49dd54 | .rodata | 0x201520 | entry_0020149c | other | zero | 1 | no | none found | not code (evidence) |
| 246 | 0x49de50 | .rodata | 0x301520 | entry_003014f8 | other | zero | 1 | no | none found | not code (evidence) |
| 247 | 0x49eb64 | .rodata | 0x20e020 | caseD_4 | other | float-like | 1 | no | none found | not code (evidence) |
| 248 | 0x49edcc | .rodata | 0x289320 | entry_00289310 | other | zero | 1 | no | none found | not code (evidence) |
| 249 | 0x49fbcc | .rodata | 0x306820 | entry_003067d0 | other | zero | 1 | no | none found | not code (evidence) |
| 250 | 0x4a02cc | .rodata | 0x20a81c | entry_0020a7f0 | other | zero | 1 | no | none found | not code (evidence) |
| 251 | 0x4a097c | .rodata | 0x20c020 | gap_0020bfd8 | other | zero | 1 | no | none found | not code (evidence) |
| 252 | 0x4a09dc | .rodata | 0x20e020 | caseD_4 | other | zero | 1 | no | none found | not code (evidence) |
| 253 | 0x4a09fc | .rodata | 0x30e020 | entry_0030dfd4 | other | zero | 1 | no | none found | not code (evidence) |
| 254 | 0x4a1580 | .rodata | 0x20051c | entry_002004f0 | other | zero | 1 | no | none found | not code (evidence) |
| 255 | 0x4a169c | .rodata | 0x30051c | entry_003004e8 | other | zero | 1 | no | none found | not code (evidence) |
| 256 | 0x4a22cc | .rodata | 0x20301c | entry_00203000 | other | zero | 1 | no | none found | not code (evidence) |
| 257 | 0x4a2f80 | .rodata | 0x380000 | FUN_0037fff8 | zero | other | 1 | no | 0x271600 | ambiguous |
| 258 | 0x4a43e8 | .rodata | 0x300048 | entry_00300038 | other | text-ptr 0x3000b8 | 2 | no | none found | ambiguous |
| 259 | 0x4a43ec | .rodata | 0x3000b8 | entry_00300038 | text-ptr 0x300048 | other | 2 | no | none found | ambiguous |
| 260 | 0x4a440c | .rodata | 0x280010 | entry_0027fffc | other | text-ptr 0x2800f0 | 2 | no | none found | ambiguous |
| 261 | 0x4a4410 | .rodata | 0x2800f0 | entry_002800e0 | text-ptr 0x280010 | other | 2 | no | none found | ambiguous |
| 262 | 0x4a443c | .rodata | 0x280048 | entry_00280040 | other | text-ptr 0x2800b8 | 2 | no | none found | ambiguous |
| 263 | 0x4a445c | .rodata | 0x280048 | entry_00280040 | other | text-ptr 0x2800b8 | 2 | no | none found | ambiguous |
| 264 | 0x4a4480 | .rodata | 0x280018 | entry_0027fffc | other | text-ptr 0x2800e8 | 2 | no | none found | ambiguous |
| 265 | 0x4a4484 | .rodata | 0x2800e8 | entry_002800e0 | text-ptr 0x280018 | other | 2 | no | none found | ambiguous |
| 266 | 0x4a44b4 | .rodata | 0x280010 | entry_0027fffc | other | text-ptr 0x2800f0 | 2 | no | none found | ambiguous |
| 267 | 0x4a44b8 | .rodata | 0x2800f0 | entry_002800e0 | text-ptr 0x280010 | other | 2 | no | none found | ambiguous |
| 268 | 0x4a44c4 | .rodata | 0x280080 | entry_00280040 | other | other | 1 | yes | none found | ambiguous |
| 269 | 0x4a44d4 | .rodata | 0x280010 | entry_0027fffc | other | text-ptr 0x2800f0 | 2 | no | none found | ambiguous |
| 270 | 0x4a44d8 | .rodata | 0x2800f0 | entry_002800e0 | text-ptr 0x280010 | other | 2 | no | none found | ambiguous |
| 271 | 0x4a44fc | .rodata | 0x300010 | entry_002fff98 | other | text-ptr 0x3000f0 | 2 | no | none found | ambiguous |
| 272 | 0x4a4500 | .rodata | 0x3000f0 | entry_003000dc | text-ptr 0x300010 | other | 2 | no | none found | ambiguous |
| 273 | 0x4a7880 | .rodata | 0x2e5e90 | entry_002e5e6c | zero | text-ptr 0x2e5f10 | 7 | no | 0x2f6fb0 | ambiguous |
| 274 | 0x4a7884 | .rodata | 0x2e5f10 | entry_002e5e98 | text-ptr 0x2e5e90 | text-ptr 0x35d890 | 7 | no | none found | ambiguous |
| 275 | 0x4a7888 | .rodata | 0x35d890 | entry_0035d860 | text-ptr 0x2e5f10 | text-ptr 0x35d880 | 7 | no | none found | ambiguous |
| 276 | 0x4a788c | .rodata | 0x35d880 | entry_0035d860 | text-ptr 0x35d890 | text-ptr 0x2c6ac0 | 7 | no | none found | ambiguous |
| 277 | 0x4a7890 | .rodata | 0x2c6ac0 | entry_002c6a98 | text-ptr 0x35d880 | text-ptr 0x2ae800 | 7 | no | none found | ambiguous |
| 278 | 0x4a7894 | .rodata | 0x2ae800 | entry_002ae7cc | text-ptr 0x2c6ac0 | text-ptr 0x2cc490 | 7 | no | none found | ambiguous |
| 279 | 0x4a78a0 | .rodata | 0x233850 | gap_00233838 | other | text-ptr 0x248140 | 12 | no | none found | ambiguous |
| 280 | 0x4a78a4 | .rodata | 0x248140 | FUN_00248130 | text-ptr 0x233850 | text-ptr 0x2aed10 | 12 | no | none found | ambiguous |
| 281 | 0x4a78b4 | .rodata | 0x365c20 | entry_00365b4c | text-ptr 0x341e20 | text-ptr 0x37c260 | 12 | no | none found | ambiguous |
| 282 | 0x4a78b8 | .rodata | 0x37c260 | entry_0037c244 | text-ptr 0x365c20 | text-ptr 0x2a8a70 | 12 | yes | none found | code pointer |
| 283 | 0x4a78bc | .rodata | 0x2a8a70 | entry_002a8994 | text-ptr 0x37c260 | text-ptr 0x22e860 | 12 | no | none found | ambiguous |
| 284 | 0x4a78c0 | .rodata | 0x22e860 | entry_0022e82c | text-ptr 0x2a8a70 | text-ptr 0x2a8a70 | 12 | no | none found | ambiguous |
| 285 | 0x4a78c4 | .rodata | 0x2a8a70 | entry_002a8994 | text-ptr 0x22e860 | text-ptr 0x2a8a70 | 12 | no | none found | ambiguous |
| 286 | 0x4a78c8 | .rodata | 0x2a8a70 | entry_002a8994 | text-ptr 0x2a8a70 | text-ptr 0x209eb0 | 12 | no | none found | ambiguous |
| 287 | 0x4a7974 | .rodata | 0x200000 | none | other | small-int | 1 | no | none found | not code (evidence) |
| 288 | 0x4a7980 | .rodata | 0x200000 | none | other | text-ptr 0x200000 | 3 | no | none found | ambiguous |
| 289 | 0x4a7984 | .rodata | 0x200000 | none | text-ptr 0x200000 | text-ptr 0x200000 | 3 | no | none found | ambiguous |
| 290 | 0x4a7988 | .rodata | 0x200000 | none | text-ptr 0x200000 | small-int | 3 | no | none found | ambiguous |
| 291 | 0x4ad318 | .rodata | 0x313b48 | entry_00313b40 | other | zero | 1 | no | none found | not code (evidence) |
| 292 | 0x4add20 | .rodata | 0x297838 | entry_002977e4 | other | zero | 1 | no | none found | not code (evidence) |
| 293 | 0x4af784 | .gcc_except_table | 0x38fcc8 | entry_0038fcc0 | text-ptr 0x38fcc0 | text-ptr 0x38fcd0 | 21 | yes | none found | code pointer |
| 294 | 0x4af788 | .gcc_except_table | 0x38fcd0 | entry_0038fcc0 | text-ptr 0x38fcc8 | text-ptr 0x38fcd0 | 21 | yes | none found | code pointer |
| 295 | 0x4af78c | .gcc_except_table | 0x38fcd0 | entry_0038fcc0 | text-ptr 0x38fcd0 | text-ptr 0x38fdf0 | 21 | yes | none found | code pointer |
| 296 | 0x4af798 | .gcc_except_table | 0x38fcd0 | entry_0038fcc0 | text-ptr 0x38fdf0 | text-ptr 0x38fdcc | 21 | yes | none found | code pointer |
| 297 | 0x4af79c | .gcc_except_table | 0x38fdcc | entry_0038fdbc | text-ptr 0x38fcd0 | text-ptr 0x38fde8 | 21 | yes | none found | code pointer |
| 298 | 0x4af7a4 | .gcc_except_table | 0x38fcdc | entry_0038fcc0 | text-ptr 0x38fde8 | text-ptr 0x38fdc4 | 21 | no | none found | ambiguous |
| 299 | 0x4af7a8 | .gcc_except_table | 0x38fdc4 | entry_0038fdbc | text-ptr 0x38fcdc | text-ptr 0x38fdd8 | 21 | yes | none found | code pointer |
| 300 | 0x4af7b0 | .gcc_except_table | 0x38fd5c | entry_0038fd40 | text-ptr 0x38fdd8 | text-ptr 0x38fd6c | 21 | yes | none found | code pointer |
| 301 | 0x4af7b4 | .gcc_except_table | 0x38fd6c | entry_0038fd40 | text-ptr 0x38fd5c | text-ptr 0x38fdcc | 21 | no | none found | ambiguous |
| 302 | 0x4af7b8 | .gcc_except_table | 0x38fdcc | entry_0038fdbc | text-ptr 0x38fd6c | text-ptr 0x38fdf8 | 21 | yes | none found | code pointer |
| 303 | 0x4af7c0 | .gcc_except_table | 0x38fe20 | ptr_0038fdf8 | text-ptr 0x38fdf8 | text-ptr 0x38fe68 | 21 | no | none found | ambiguous |
| 304 | 0x4af7c4 | .gcc_except_table | 0x38fe68 | ptr_0038fdf8 | text-ptr 0x38fe20 | text-ptr 0x38fe78 | 21 | yes | none found | code pointer |
| 305 | 0x4af7cc | .gcc_except_table | 0x38fea0 | FUN_0038fe78 | text-ptr 0x38fe78 | text-ptr 0x38fee8 | 21 | no | none found | ambiguous |
| 306 | 0x4b15f0 | .sdata | 0x200000 | none | other | other | 1 | no | none found | ambiguous |

## 5. A3 bound-name count (K2 list: `D:\Kessen II\work\recomp\kessen2.toml`, read only)
- The K2 list has 244 entries (244 lines, 244 distinct names, no duplicate addresses, every line parses).
- The A3 script (`tools\a3_names.py`) splits the list on commas. Entry sceCdDiskReady has a comment containing commas, so the next entry (sceGsResetGraph) was swallowed and lost. Its parse gave 243.
- Correct count: 223 of 244 found in the K1 list = 91.4% (PASS, limit 90%). The correct form is 223/244; 222/244 would mix a stale count.
- Not found (21, same set as A3): InitAlarm, InitThread, _sceFsSemInit, _sceSifLoadModuleBuffer, iRotateThreadReadyQueue, memcmp, sceCdDelayThread, sceCdMmode, sceCdStSeekF, sceDmaPause, sceFsReset, sceGsSyncVCallback, sceMcChangeThreadPriority, sceMcGetSlotMax, scePadEnterPressMode, scePadExitPressMode, scePadGetFrameCount, scePadSetWarningLevel, sceSifAllocSysMemory, sceSifLoadFileReset, sceSifSearchModuleByAddress.

## Open items
- The 37 targets that look like after-branch block starts (inside functions, no row start) need a decision: count them as code targets (then the plan's "100% of block starts" fails for them) or as basic blocks inside a row. Proposed check: each is inside a recovered row, so generated code exists; the risk is only indirect calls to them, which the runtime table must register.
- .data unresolved share is 12.2%: the .data words should be checked by section once Stage B runs.
- gp value: no instruction loads $gp in the ELF, so the A3 gp-based candidate (0x4B77F0) is not confirmed here.
- The A1 wording "none is a block start" depends on the definition; see above.
