# Kessen I Stage B2: why the sound drivers could not be opened (static debug, NO launch)
Date 2026-12-15. Nothing was started. The ISO was only read. Nothing under `D:\Kessen II` was written (one file, `iso_extract.py`, was copied out of it).

## Cause in plain words
Think of the disc image as a sealed sample box and the program as a technician who works only from the bench next to it. K2's technician never opens the box during work: at first start a script unpacks the small set of drivers (the `MODULES` folder, the two sound drivers, `SYSTEM.CNF`) onto the bench, and the technician fetches them from there. Our K1 program was set up the same way (it looks for drivers in the folder holding the boot file, `game\`), but nobody had done the unpacking step: `game\` held only the boot file. So every driver request found an empty shelf. Five had a built-in stand-in (a generic substitute), so the game limped on; MODHSYN has no stand-in, the game asked again and again (57,747 times), and the screen stayed magenta. The disc was never at fault, and no loader code was wrong.

## Technical detail
- `PS2Runtime::setIoPaths`/`loadELF` set `cdRoot = hostRoot = directory of the boot ELF` (`ps2_runtime.cpp` ~1281-1288). `main.cpp` then only sets `cdImage` (used for sector reads of game data), not `cdRoot`.
- IRX loads go `IopSubsystem::loadModule -> IopEmulator::loadModule -> IopModuleLoader::readWholeHostFile -> PS2IopHostAdapter::translateGuestPath/openHostFile` (`ps2_iop_host.cpp`): the path is resolved by `PS2Vfs::resolveHostPath` against `cdRoot` (loose host files) and opened with `_wfopen`. It never reads the ISO. `parsePs2Path` strips the `;1` suffix correctly and the `\` separators, so `cdrom0:\MODULES\MODHSYN.IRX;1` -> `game\MODULES\MODHSYN.IRX`. Only a missing file explained the failures.
- K2 proof: `D:\Kessen II\game\disc\` holds `SLUS_202.75`, `SYSTEM.CNF`, `MODULES\*.IRX` (incl. MODHSYN, MODMSIN, LIBSD, MCMAN, SIO2MAN, PADMAN), put there by `app/boot_elf.cpp::extractBootElf` (K2 extractor). K2 loads MODHSYN/MODMSIN as the real Sony IRX on the IOP interpreter (physical load first, HLE only as fallback; K2's HLE has no MODHSYN provider either). So K1 now behaves the same way: all K1 modules come from loose files, run as real IRX; the stand-ins are no longer used when the file is found.
- Files K1 needs (from the game's own strings): `cdrom0:\KOEIADS.IRX;1`, `\KESSOUND.IRX;1` (disc root, not MODULES), `\MODULES\{IOPRP16.IMG,LIBSD,MCMAN,MCSERV,MODHSYN,MODMIDI,MODMSIN,PADMAN,SIO2MAN}`.

## Fix (minimum)
1. Extraction, not a loader change: `tools\iso_extract.py` (copy of K2's minimal ISO9660 reader, MIT-style own tool, refuses unsafe names) run once into `game\` (local game data, never committed):
   `python -I tools\iso_extract.py "E:\Kessen\Kessen (USA).iso" game SYSTEM.CNF KOEIADS.IRX KESSOUND.IRX MODULES/`
   Result: `game\MODULES\` 14 files (all `.IRX` plus `IOPRP16.IMG`), `game\KOEIADS.IRX` (25,653 bytes), `game\KESSOUND.IRX` (12,877 bytes), `game\SYSTEM.CNF`. Sizes equal the ISO directory records.
2. Bounded failure (code, so a missing file can never again loop silently):
   - `external/PS2Recomp/ps2xIOP/src/emulator/iop_emulator.cpp`: "failed to open IRX" logged only for the first 3 failures per path (it printed 57,747 times).
   - `external/PS2Recomp/ps2xIOP/src/iop_subsystem.cpp`: a process-wide count of loads that failed for good (no file, no HLE stand-in), exported as `ps2x::iop::k1ModuleLoadFailures()` (declared where used, no shared header, so no ABI change); an Error line at failure #1 and #4.
   - `app/main.cpp`: the watchdog thread (runs when `--seconds` is given) stops the run after 4 such failures with a `[kessen1] FATAL: an IOP module could not be loaded 4 times ...` line. Run `--seconds` always.
   No HLE value was changed; the cdvdman#39 return-1 fix was NOT applied; no other baseline behaviour changed (the 3-per-path log cap and the stop are the only differences when something fails).

## Rebuild
Low priority, 8 jobs on the upper cores (`work\b0\run_low.bat` + `build_exe.bat`, log `work\b0\build_b2.log`): 3 files recompiled, 2 links, 0 errors. Exe `E:\Kessen\k1proj\out\k1\Release\kessen1.exe`, 6,871,040 bytes, 2026-12-15 18:10:13, **SHA-256 `8DCAFA3D09F66F1E7456A11F873EB90D46558CD5C3F323A84303A8D863975C05`** (previous `52c0f5fc...deea21`). `k1_game.dll` was restaged unchanged. Never started.

## Static check (no game start)
A script scanned the boot ELF for every `cdrom0:` path and resolved each exactly as `parsePs2Path` + `resolveHostPath` do (strip `;1`, `\` -> `/`, join to `game\`): all 11 paths (KESSOUND, KOEIADS, IOPRP16.IMG, LIBSD, MCMAN, MCSERV, MODHSYN, MODMIDI, MODMSIN, PADMAN, SIO2MAN) now exist. A live call of the lookup function needs the runtime, i.e. a launch, so it is not done. What stays unproven until a run: that the real IRX (MODHSYN etc.) load and start cleanly on the IOP interpreter, and what the cdvdman#39 recorder then shows (KOEIADS/KESSOUND finally load). Expect that the 5.0 s cdvdman#39 wait may now appear (that is what run 2 is meant to measure; the fix is not applied).

## Files changed
`E:\Kessen\k1proj\tools\iso_extract.py` (new), `external\PS2Recomp\ps2xIOP\src\iop_subsystem.cpp`, `external\PS2Recomp\ps2xIOP\src\emulator\iop_emulator.cpp`, `app\main.cpp`, extracted data under `game\` (local only). Add the two fork-file changes to `patches\` as a diff before any commit.

## Next run (needs the user's approval: 1 launch, up to 120 s, hands off)
Same as run 1 (`work\run1.ps1`; quote the ISO path, it has a space and brackets):
`kessen1.exe --iso "E:\Kessen\Kessen (USA).iso" --elf E:\Kessen\k1proj\game\SLUS_200.98 --seconds 118 --gs cpu --spu2 toolkit`
with `K1_B0_LOG=all`, `PS2X_MISSING_TARGET_DIALOG=0`, `PS2X_PERF_LOG=1`, a fresh throwaway working directory. Note: `cdRoot` is `game\`, so the card folders `game\mc0`/`mc1` are used, not the cwd ones; back them up first as run 1's script does.
