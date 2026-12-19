# Kessen I (USA) analysis (read-only; local game data, do not publish)
ISO: `E:\Kessen\Kessen (USA).iso`, 4,549,738,496 bytes (never modified). Output: `E:\Kessen\work\k1\`. Scripts: `E:\Kessen\work\tools\k1_*.py`.
Tools: 7-Zip 26.00 reads the ISO (`"C:\Program Files\7-Zip\7z.exe" l [-slt]`); own Python parser `k1_iso.py` agrees (176 files). No download needed.

## CONFIRMED (measured)
1. **Disc** - `7z l` -> `k1\filelist.txt` (`-slt` -> `filelist_slt.txt`); `python -I tools\k1_iso.py <iso> work\k1` -> `filelist2.txt` (path, LBA, size, first 16 bytes) and `files\` (files <= 300 KB plus the ELF).
   - SYSTEM.CNF: `BOOT2 = cdrom0:\SLUS_200.98;1`, `VER = 1.01`, `VMODE = NTSC`.
   - Root: SLUS_200.98 (2,841,884), KESSOUND.IRX, KOEIADS.IRX, SILENCE.DA (37,457,924; raw audio, no header, 1997 date = leftover template), LINKDATA/ALLDATA.BIN (179,732,480, LBA 1473954), MODULES/ (14 files), MOVIE/ (123 .PSS), POL/ (16 .SDF), STG/ (16 .SDF). There is NO \SOUND folder although the ELF names `\SOUND\KESSEN.ADX/.KSH/.BDX` (strings at 0x2ae2f0..) - dead strings or leftover paths.
2. **Main ELF** `SLUS_200.98` - SHA-256 `0646190ab5991efbc76e7a346b9802cbbaac0f35b3a90e0dd113ec3cbbc7b53f`, CRC32 77CFE423, MD5 b349998048d162d253156d41c97cab43 (`sha256sum`, zlib.crc32).
   - `python -I tools\k1_elf.py`: ELF32 LE MIPS (machine 8), type EXEC, entry 0x200008, flags 0x20924001.
   - PH0 LOAD R+X va 0x200000 filesz 0x19ff70; PH1 LOAD RW va 0x3a0000 filesz 0x112318 memsz 0x6f52bc (bss to 0xa952bc). Two segments only.
   - Sections: .text 0x200000 size 0x19f37c; .vutext 0x39f380 (0xbf0); .data 0x3a0000 (0xb4408); .vudata 0x454410 (0x1810); .rodata 0x455c80; .gcc_except_table; .lit4; .sdata; .sbss; .bss (0x5e2c3c); .reginfo.
   - GP = 0x4b77f0 (`.reginfo`, `k1_scan.py`).
   - No .symtab/.strtab/.comment: stripped (section list). No debug info.
   - `.DVP.ovlytab`, `.DVP.ovlystrtab` and 6 `.DVP.overlay..*` sections: SN Systems DVP (VU assembler) overlay metadata. Table entries (name, src, len): src 0x454ae8/0x4552f0/0x455458/0x39f390/0x39fb98 with lengths 0x1000/0x1800/0x3000/0x1000/0x1800. NOLOAD, no EE code overlays.
3. **SDK/libs** (`k1\strings.txt`, all strings with offsets): PsIIlibgraph/libdma/libcdvd/libmpeg/libipu 1620 (SDK ~1.6.2), libmc/libpad 1630. IRX loaded from cdrom0: SIO2MAN, MCMAN, MCSERV, PADMAN, LIBSD, MODHSYN, MODMIDI, MODMSIN (all `\MODULES\*.IRX;1`), `\KOEIADS.IRX`, `\KESSOUND.IRX`, `\MODULES\IOPRP16.IMG` (IOP reset image: SIFCMD, FILEIO, CDVDMAN, CDVDFSV; ROMDIR parsed). Present on disc but NOT named in ELF strings: MODDELAY, MODMONO, MODSSYN, MTAPMAN, SDRDRV (SDRDRV may be loaded by KESSOUND/other IRX; unverified). Koei drivers: `koeiads_driver`, `kessen_sound_driver` (imports libsd, modhsyn, modmidi, modmsin, cdvdman).
   - Strings also show sceGs*/libdma/libcdvd (CdSearchFile, CdReadChain, sceCdSt*) debug text, a libmpeg/IPU software MPEG error set, `data/FCE%02d.DAT`, `data/SCE%02d.DAT`, `\LINKDATA\ALLDATA.BIN`, `POL/EPn.SDF WPn STG/ESn WSn` file tables.
   - 127 C++ RTTI names (gcc mangling, e.g. `19CBattleEventScene04`, `13CPoliStgScene`, `Q212CEventScene29CEventObj`) -> heavy C++ with vtables.
4. **Single static image**: only one EE ELF on disc (16 ELF-magic files, all IRX apart from SLUS_200.98); no string naming another EE ELF/overlay file; no PT_LOAD overlay segments. `LoadExecPS2`/`sceSifLoadElf` text strings absent (grep). (`k1_scan.py` 143 syscall insns are SDK stubs, not analysed.)
5. **Code shape** (`python -I tools\k1_scan.py`): .text 0x19f37c bytes = 425,183 words. jal sites 23,130, unique jal targets 3,867 (all inside .text); `j` 2,284; `jalr` 356; `jr ra` 5,727; `jr` non-ra 342 (339 are `lw a0,(table)(idx); jr a0` switch jump tables, e.g. at 0x2039f4, 0x203cb0). sp-decrement prologues ~3,838 (approx function count 3.8-3.9k). .data words pointing into .text: 1,048; .rodata words pointing into .text: 5,834 (jump tables + vtables). COP2 insns 3,245 (lqc2/sqc2 1,882) = heavy VU0 macro code.
6. **VU1**: `.vutext` at 0x39f380: DMA tag `100000be` (cnt, 190 qwords) then VIF `MPG` (0x4a, imm 0x200) = a VU1 program upload; a header scan for DMA-tag+MPG found only this one genuine hit in the ELF (other 6 hits were false). `.vudata` (0x1810) holds VU data packets. More VU programs may be uploaded from ALLDATA.BIN/SDF data at run time (not checked).
7. **Movies** (`k1_pss.py`, reading straight from the ISO): 123 `.PSS`, MPEG-PS (pack `000001ba`), video stream 0xe0 MPEG-2 640x480, aspect code 2 (4:3), frame-rate code 5, sequence-extension present; audio = private stream 1 (0xbd) substream 0xff carrying `SShd` header (44100 Hz field 0xac44, 2 ch field), i.e. Sony PS2 .PSS audio; checked OPENING, KOEILOGO, GOP, MDS_1_0, SE_0_0_0, STAFF (identical headers). Software MPEG strings in ELF (libmpeg/IPU).
8. **Audio/containers**: ALLDATA.BIN header words `0x25, 1, 0xa9, 0x170` then ASCII dialogue text (script/text bank); 37 sector-aligned `IECS` (= "SCEI" Sony HD/BD sound-bank chunk "SCEIVers/Head/Sets...") headers found (first at ALLDATA+0xaaf5800) -> MIDI/sound banks for MODHSYN/MODMIDI. No TIM2, VAGp, RIFF, ADX "(c)CRI" magics at sector starts (`k1_magic.py`). SDF files (POL/STG): little-endian header, e.g. EP0.SDF `7,7,0x36,7,...`, then offset table (monotonic offsets 0x8063, 0x10143...) - an archive of sub-blobs; not parsed.
   - First-16-byte magics: all 123 PSS = `000001ba44000400040100bf8bf80000`; IRX = ELF; IOPRP16.IMG = `RESET`; ALLDATA = `25000000 01000000 a9000000 70010000`; SDF = table of counts (see `filelist2.txt`).

## Comparison with Kessen II (headline, from `D:\Kessen II\docs\research.md`; no data copied)
| | Kessen I (SLUS_200.98) | Kessen II (SLUS_202.75) |
|---|---|---|
| ELF size | 2,841,884 | 1,371,008 |
| Entry | 0x200008 | 0x100008 |
| Compiler | gcc-style (gcc_except_table, no .comment) GUESS ee-gcc | Metrowerks MW MIPS 2.4.1.01 |
| SDK | 1.6.2/1.6.3 | 2.3.0 |
| Symbols | none | none |
| Code overlays | none (single image) | 114 overlays from LINKDATA.BNS |
| Containers | ALLDATA.BIN, *.SDF | LINKDATA.ANS/BNS/CNS |
| IOP image | IOPRP16 | IOPRP23 |
| Sound | KOEIADS + KESSOUND IRX + MODHSYN/MODMIDI | KOEISND.IRX + MODHSYN |
Takeaways: Kessen I is the easier toolkit case (no overlay problem), but it is an older SDK (1.6: libcdvd/libpad/libmc old behaviour, IOPRP16) so K2's HLE (cdvd, pad, mc, libsd) may need version-specific checks. Different compiler -> different switch/vtable idioms (jump tables seen as `jr a0`).

## GUESS (not verified)
- Compiler is ee-gcc 2.9x (gcc_except_table + `Q2`/`Q3` mangled names), not CodeWarrior.
- `.DVP.overlay` sections are VU1 microprogram overlay descriptors; further VU1 programs probably live in ALLDATA/SDF and are uploaded via DMA at run time.
- Unlisted IRX (MODDELAY, MODMONO, MODSSYN, MTAPMAN, SDRDRV) are loaded indirectly or unused.
- SDF = archive of models/maps/terrain (POL = field/pol scenario, STG = stage), ALLDATA.BIN = text/script/sound-bank pack; layouts not decoded.
- SShd audio in PSS is PCM or ADPCM (codec field 0x10); not decoded.
- `\SOUND\KESSEN.*` paths are dead.

## Suggested next steps
Ghidra headless on the ELF (K2 `tools\ghidra\DumpFunctions.java`, `ghidra-headless.ps1`), jump-table recognition pass for the 339 `lw a0; jr a0` switches, trace the sceCdRead calls to find how ALLDATA.BIN/SDF offsets are addressed, and parse the SDF offset tables.
