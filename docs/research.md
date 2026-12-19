# Kessen I research

> **Recovered note.** Copied 2026-12-19 from `_recovered/Kessen-work/k1-research.md` (rebuilt from session records after the
> E: drive failed; may be incomplete). Original date 2026-12-15. Paths in it that start with `E:\Kessen\work` no longer
> exist. Some rows are older than the work since done: see `agents/symptoms.md` and `stage-a-plan.md`.

# Kessen I (PS2, SLUS-20098) - known-blockers research (2026-12-15)

Method: short targeted public search plus local KB (`kb/consoles/ps2.md`, `kb/publishers/koei.md`, `kb/symptoms.md`).
Anything marked UNVERIFIED was not opened or confirmed. Local facts about the ELF are in `k1-analysis.md`.

## 1. Emulation fidelity (PCSX2)
- PCSX2 `GameIndex.yaml` (fetched from master, 2026-12-15): `SLUS-20098` has only name/region/`compat: 5` (Perfect). No
  gameFixes, gsHWFixes, clampModes or patches. Same for JP `SLPM-65001` (compat 5), JP Best `SLPM-74401`, PAL
  `SLES-50018/19/20` (no entries beyond name/region). Kessen II (SLES-50578/79/80) by contrast has a COP2 MAC-flag patch.
- PCSX2 wiki page for Kessen: search snippet says "no known active issues" (page itself returned 403 - UNVERIFIED).
- Consequence: no known emulator-side hack to copy; stock PCSX2 settings are the oracle. Unlike Kessen II, there is no
  published VU0 flag patch, but the same Koei VU0 macro code may exist: still check `cfc2 vi17` / MAC-flag use in the generated code.

## 2. Blocker table

| Blocker | Source | Existing fix / licence | Take it or write our own |
|---|---|---|---|
| No PCSX2 hacks needed for this title (compat 5, stock) | [GameIndex.yaml](https://github.com/PCSX2/pcsx2/blob/master/bin/resources/GameIndex.yaml) (GPL-3.0) | none needed | Nothing to take; use PCSX2 as oracle with the user's own BIOS only |
| libmpeg HLE: callbacks run inside demux call, 0 = offer again; `mp->sys` words 0/1; end on sequence end code; stream type numbers | local KB (Kessen II) | creativeprofit22/kessen2 and nacholuver1/PS2Recomp-kessen2 (GPL-3.0); upstream PS2Recomp PRs | Take from our own Kessen II fork (GPL, same author). K1 has libmpeg + libipu 1620 strings (software MPEG, SDK ~1.6.2): older API revision, re-check struct layouts |
| libipu / toIPU DMA: upstream IPU emulation takes every toIPU DMA | ps2.md section 7 note on PS2Recomp PR #359 | PS2Recomp upstream main (GPL-3.0) | Take upstream; K1 uses libipu directly, so the game's own IPU code likely runs on the emulated IPU (unlike Kessen II's HLE path): UNVERIFIED which path K1 takes |
| Open issues likely to hit K1: [#12 MPEG/Media](https://github.com/ran-j/PS2Recomp/issues/12), [#121 Dark Cloud 2 hang waiting for video](https://github.com/ran-j/PS2Recomp/issues/121), [#360 sceCdStatus stub always READ (6)](https://github.com/ran-j/PS2Recomp/issues/360), [#438 multiple images in one exe](https://github.com/ran-j/PS2Recomp/issues/438) | ran-j/PS2Recomp issue search (titles only, bodies not read) | GPL-3.0; fixes unknown | #360 and #12: write/verify our own (K1 uses sceCdSt* streaming per strings). #438 matters only if K1 has code overlays: K1 ELF has NO EE overlays (analysis), so likely irrelevant |
| CD streaming: ELF has sceCdSearchFile, sceCdReadChain, sceCdSt* | `k1-analysis.md`; KB ps2.md section 7 item 3 | Kessen II fork HLE (GPL-3.0) | Take from Kessen II fork; all CD paths must read one image (ALLDATA.BIN LBA 1473954) |
| IOP modules (KOEIADS.IRX, KESSOUND.IRX) run emulated, not HLE | KB koei.md section 1 | ps2xIOP in PS2Recomp (GPL-3.0) | Run real modules; K1 drivers differ from Kessen II's KOEISND: decompile at load address if a wait gives up (KB recipe) |
| IOP heap free not bound -> leaks per movie (Kessen II bug) | KB koei.md section 2 | Kessen II `app/kessen2_overrides.cpp` | Check K1 has the same game-copy `sceSifFreeSysMemory`; 123 PSS movies on disc makes this relevant |
| Bound libm double functions (pow/fabs) read wrong register | KB ps2.md house rules | Kessen II fork | Unbind or audit with `--selftest` before first boot |
| VU1/GS speed (toolkit VU1 interpreter and CPU GS too slow) | KB ps2.md house rules | kzvu/kzgs/kzspu2 from KillzoneRecomp (GPL-3.0+) | Take (plan from the start, behind switches) |
| DMA chain cap 4096 tags, VU1 cycle budget 65536 | KB symptoms | Kessen II fork lifts it | Take |
| Pad port 2 mirrors port 1, report idle | KB symptoms | Kessen II fork | Take |
| Stripped ELF, ee-gcc vs Metrowerks unknown (no .comment); SN Systems DVP VU overlay sections only | `k1-analysis.md` | n/a | Own analysis. Hypothesis (UNVERIFIED): SDK 1.6.x era likely means ee-gcc 2.95 idioms, unlike Kessen II's Metrowerks |
| Existing Kessen I decomp/recomp project | GitHub repo search "kessen" (15 hits): only Kessen II repos (creativeprofit22/kessen2, nacholuver1/*) plus unrelated (SNES Kessen translation Krokodyl/kessen-english). recomp.fyi front page: first page only, Kessen not seen (UNVERIFIED, table paged) | none found | Nothing to take. Recompendium not checked (UNVERIFIED) |

## 3. Kessen / Koei format documentation (public)
Found: none for Kessen I. Searches for ALLDATA / LINKDATA / SDF / Kessen with Noesis, Game Extractor, romhacking, Xentax
returned nothing specific.
- Local own analysis (the only documentation): `E:\Kessen\work\k1-analysis.md`, `tools\k1_iso.py`, `tools\k1_elf.py`
  (176 files; `LINKDATA/ALLDATA.BIN` 179,732,480 bytes; POL/ and STG/ `.SDF`; `data/FCE%02d.DAT`, `SCE%02d.DAT`).
- Kessen II containers (own project, GPL-3.0): `LINKDATA.ANS/BNS/CNS`, MWo3 overlay headers: `kb/publishers/koei.md`. Different game, may share habits only.
- Loose leads, none verified for Kessen: [DeathChaos25/fdata_dump](https://github.com/DeathChaos25/fdata_dump) (Koei Tecmo fdata, modern titles, licence not checked); [Game Extractor](https://sourceforge.net/projects/gameextractor/) (5200+ archive plugins, has a Kessen plugin: UNVERIFIED; licence not checked); [allogic/Nippon](https://github.com/allogic/Nippon) (Okami, unrelated).
- PS2 tooling already in the KB: chaoticgd ccc and ghidra-emotionengine-reloaded for analysis (stripped ELF: no STABS).

## 4. Local KB symptoms relevant to older-SDK games
Rows at `kb/symptoms.md` that apply: movie stops/black screen after movie (libmpeg HLE, sequence end code, line 42/152);
loud tone at movie start (callback returns, line 140); intermittent hang after load, IOP RPC waits (lines 14, 41);
jump to 0/missing-target (lines 40, 241: pointer-only functions, indirect entries); slow game with one host thread busy and IOP inline
(lines 150, 151); no sound without upstream PR #359 (line 242); `PS2X_ENABLE_AGRESSIVE_LOGS` giant log (line 149);
`sceGsSetDefLoadImage`/DBuff struct layout (ps2.md section 7 item 1; line 82 upstream PR #336).

## 5. Gaps / next
- Open bodies of PS2Recomp #12, #121, #360 and read the Kessen II BRINGUP before the first boot.
- Check recompendium.com and recomp.fyi search for "Kessen" properly (JSON catalogue).
- Open the PCSX2 wiki page in a browser (403 to fetch tools).
