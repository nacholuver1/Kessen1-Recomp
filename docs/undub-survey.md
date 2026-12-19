# Undub survey: English text + Japanese voices for Kessen (K1)

Date 2026-12-17. Read-only survey of the two discs; nothing was changed, launched or downloaded.
Discs: US `Kessen (USA).iso` (SLUS-20098) and JP `Kessen (Japan) (v2.10).iso` (boot file SLPM_650.01, i.e. SLPM-65001).
Scratch scripts and tables are in the session scratchpad only (not in the project).

## Plain-language summary

- Think of the game as a lab sample with three layers: pictures, text, and sound. The two discs share the pictures
  (3D models, stages, textures) almost byte for byte. The text and the sound differ.
- The big good news is the cutscene movies. In 104 of the 124 movies the picture is identical on both discs and only
  the soundtrack differs, and the soundtrack has the same length and the same format. That is the easy half of an undub:
  play the Japanese disc's movie sound with the US picture. One movie (GED_5) is identical on both discs.
- The in-battle and in-scene speech is the hard half. It lives in one big block of sound data at the end of the main
  game archive (ALLDATA.BIN, about 47 MB of sound). On the Japanese disc that block is a different size, laid out
  differently, and I found essentially no sound shared with the US one. It cannot be dropped in unchanged: the US game
  program looks sounds up by its own table of positions, so we would have to re-map it (a few days of reverse
  engineering at least, and it needs the sound-bank structure decoded first).
- The old Japanese-voice code in the project folder (`jp_voice.cpp`) belongs to Kessen II. It is not built into
  Kessen 1 and its tables (clip table, speech tables, movie positions) do not apply here. Only its idea transfers.
- Subtitles: the US archive holds roughly 1,560 timed text lines (start, end, text) in its first 250 sectors; the Japanese
  archive holds about 1,570 with the same layout. So subtitles are built into both discs' data, and the first lines'
  timing is identical on both discs. English text over Japanese voice is plausible.
- Recommended: do it in two steps. Step 1 (movies only, small, low risk) first; Step 2 (battle/scene speech) only if
  you want to pay for the reverse engineering. The decisions for you are at the end.

## 1. What `jp_voice` already does and its status

Files: `app\jp_voice.cpp` (about 23 KB), `jp_voice.h`, `jp_voice_movies.inc`.
- It is the Kessen II (PS2, SCUS-97402, Japanese disc SLPM-65015) voice swap, copied into this folder. The log text in
  it says "not the Japanese disc (SLPM-65015)". `docs\stage-b0-results.md` lists "Japanese voice (keyed by K2 movie LBNs...)"
  under "Not carried over (files copied but unused)", and `docs\k2-improvements-for-k1.md` says "Japanese voices (sector
  tables differ)". `CMakeLists.txt` does not mention it, and there is no `japanese_disc` / `voice` setting in
  `recomplauncher.json`. Status: dead code for K1.
- How the K2 version works (the reusable idea): it does not change any game file or guest code. It hooks what a disc
  read returns (toolkit header `ps2x/iop/iop_host_disc.h`; that hook exists in K1's toolkit copy at
  `external\PS2Recomp\ps2xIOP\src\emulator\imports\iop_cdvd.cpp`). When the game reads a US sector range for a
  voice clip, speech line or story movie, the hook returns the Japanese disc's bytes instead. Three parts: short clips
  (a table in LINKDATA.ANS), speeches (seven tables, remapped to a virtual area), and 81 of 85 story movies matched
  sector for sector.
- K1 has a different layout (no LINKDATA.ANS/CNS pair: one ALLDATA.BIN plus MOVIE\*.PSS), so everything table-specific
  must be rewritten. Licence: our own code, no problem.

## 2. File comparison of the two discs

Both discs have 176 files after accounting for names. Differences:
- Boot file differs: SLUS_200.98 (2,841,884 bytes) vs SLPM_650.01 (2,816,420 bytes). Only about 45% of the US code
  (32-byte windows) appears in the JP file: they are different builds. The US one is a later SDK build (IOP image
  IOPRP16.IMG vs the JP IOPRP151.IMG; the JP disc also ships SIFCMD.IRX and RSPU2DRV.IRX that the US disc does not).
  Conclusion: the JP executable is NOT a drop-in, and tables inside it (sector tables, bank tables) are not the US ones.
- IOP sound modules differ: KOEIADS.IRX 25,653 vs 24,853 bytes; KESSOUND.IRX 12,877 vs 12,709 bytes. Other modules differ
  slightly (LIBSD, MCMAN, PADMAN, SDRDRV, MODMIDI) or are identical (MODHSYN and others).
- Byte-identical in content (MD5 of the whole file): all 32 stage/terrain files `POL\*.SDF` and `STG\*.SDF` (same sizes
  too), and `SILENCE.DA`. So models, stages and terrain are shared. SYSTEM.CNF differs only by the boot name.
- `LINKDATA\ALLDATA.BIN`: US 179,732,480 bytes (87,760 sectors) vs JP 180,686,848 bytes (88,226 sectors). Layout (sector
  numbers inside the file; US vs JP):

| Region | JP sectors | US sectors | Content | Compared |
|---|---|---|---|---|
| Text/subtitle table | 0..251 | 0..254 | ~1,560 timed text lines (US English; JP Shift-JIS) | different (JP is 3 sectors smaller) |
| Textures, models, tables | 252..36197 | 255..36200 | identical block, shifted by 3 sectors | 9,042 + 11,004 + ... sectors byte-identical |
| Menu/UI art with text | ~36198..38700 and scattered gaps up to ~63800 | +3 .. +982 shifted | most is identical but moved; about 5,000 sectors differ (Japanese lettering) | partly different |
| Sound banks (SPU samples + headers) | 63807..88225 (24,419 sectors) | 64789..87759 (22,971 sectors) | about 47 MB of ADPCM plus SCEI headers at the end | essentially no match (0.4% of sampled windows) |

  About 58,800 of the JP archive's 88,226 sectors appear unchanged in the US archive (only shifted).
  Sound banks differing so completely, including sound effects, suggests the Japanese banks are rebuilt (different
  voices, different layout) rather than a few swapped voice lines in a shared bank. I have not decoded the banks to
  separate voice samples from effects samples; that is the first job of Step 2.
- Movies: 124 PSS files on each disc, same names, same sizes for most. Stream-level comparison (video and audio
  separated per 16 KB pack, headers skipped):

| Group | Count | What it means |
|---|---|---|
| Video identical, audio different | 104 | Drop-in for the sound. Audio is the same format (PS2 `SShd` ADPCM, header `ffa1`, 44.1 kHz stereo per the earlier census) and the same length in almost all of them (differences of 0 to 17 bytes). |
| Video and audio both identical | 1 | GED_5. |
| Video differs | 19 | GOP, OPENING, STAFF, HEV_20, SE_6_1_1, and SOP_0..SOP_10_9 (14). Mostly tiny differences (about 28 KB out of 30-100 MB, i.e. a few frames: logo/title card/credits or edited frames); GOP is very different (US 45,080 sectors vs JP 37,496) and probably contains the US-only legal/studio screens. These need a case-by-case look. |

  Position and size: in 63 of the 105 movies with the same picture the movie occupies the same number of sectors on both
  discs; in 41 the JP movie is longer (usually by exactly one 16 KB pack = 8 sectors, never more than 88), in 1 shorter.
  The audio is the same length, so the extra pack is just muxing padding. The same trick K2 used (read the JP movie in
  the US slot, keep the US length) applies.

## 3. How voice lines are addressed (what is known and not known)

- Movies: the US game knows each movie by a movie index and finds its sectors through the disc's own file system
  (`MOVIE\NAME.PSS`), as the earlier K1 notes show (boot plays movie index 0x16, the Koei logo). A hook that answers
  reads of a US movie with the matching JP movie is enough; no table has to be patched.
- Text and subtitles: records of four 32-bit numbers followed by a text, ended by `$` padding. First records on both
  discs: (37, 1, 169, 368), (180, 1, 255, 400), (326, 1, 439, 400), (482, 1, 559, 400): identical on both discs, then the
  fifth differs (US 640 vs JP 625 as the middle number). Looks like start frame, flag, end frame and duration, but this
  is a reading, not proven. Counts: about 1,558 US vs 1,572 JP lines.
- Battle speech, war-council and event voices: not located. The US exe has a table of (start sector, length) pairs for
  the archive's items (found one: 292 entries around file offset 0x23AC20 in the US exe, 0x235700 in the JP one, with the
  same shape, 3 sectors apart), but the sound-bank region is addressed through the sound driver (KOEIADS/KESSOUND over
  the IOP), and I did not trace the voice-to-bank-index mapping. Open question: are voices addressed by bank number plus
  a program/tone index, as in the SCEI HD/BD format the banks end with? The exe also names `\SOUND\KESSEN.ADX/KSH/BDX`,
  which are not on either disc.

## 4. Per-category verdict

| Category | JP drop-in unchanged? | Evidence | Verdict |
|---|---|---|---|
| Movie audio (104 movies) | Yes, by swapping the movie's sectors at read time | video identical, audio same length and format | Good: Step 1 |
| Movies with differing video (19) | Not blindly | video differs by a few frames up to a whole-movie edit (GOP) | Needs a look; keep US audio for any that fail the check, or re-mux (not planned) |
| Event-scene / war-council voices | Not as-is | sound region differs, sizes differ by 1,448 sectors, tables are build-specific | Needs bank decoding and a remap |
| Battle speech | Not as-is | same sound region | Same as above |
| System sounds and music | Unknown | music is likely MIDI/HSYN on the IOP (modules shared); effects live in the banks that did not match | Probably keep the US ones; separate effects from voices first |

## 5. Risks

1. Subtitle/voice timing: the Japanese lines have different length; the US subtitle timings (end frames) were set against
   English audio. In the movies the audio length is identical, so subtitles may drift slightly but stay inside the scene;
   the first lines happen to have identical timing numbers. Needs an eye test per movie group.
2. In the 19 movies with changed video, the JP soundtrack may refer to changed picture (an extra or missing shot).
3. Version: v2.10 is a later Japanese revision (the disc is a Redump of the v2.10 reissue). The US build is
   SDK 1.6 and the JP is 1.5.1, so engine behaviour and bank formats can differ; the US and JP KOEIADS drivers are
   not the same binary. A JP sound bank loaded by the US driver might need different header handling.
4. In-game speech that is triggered by the game's own logic cannot just be re-timed: line counts per scene may differ
   (JP has 14 more text records).
5. Legal/shipping: the project may not ship any Japanese data; the player must supply their own Japanese disc. The hook
   reads the JP ISO at run time (same model as K2). The user must own the Japanese disc (they have it).
6. Setup cost: the player must point the game at two disc images (the current finder only knows the US disc).

## 6. Recommended minimal plan

Step 1 (movies only, a day or two, low risk):
1. Build a movie map: for each of the 105 same-picture movies, the US file's first sector, the JP file's first sector,
   US length. Use the ISO directory (done here); no game data in the repo, only numbers.
2. Port the K2 hook idea: when the game reads a sector range of a US movie file, return the JP bytes of the same movie
   (same sector offset, JP start LBN, US length).
3. Add settings `voice = english | japanese` and `japanese_disc = <path>` (setting + CLI flag + launcher row + manifest).
4. Check: log counters for how many movie reads were redirected; byte-compare redirected audio with the JP disc;
   watch one movie in each size class (same size / +1 pack) and the five not-identical-picture ones; user listens.
5. For the 19 movies with differing video: default them to the US movie until someone inspects the picture.

Step 2 (speech/effects in the sound banks, larger, uncertain):
1. Decode the 37 SCEI chunks in both ALLDATA.BIN files (HD header + BD samples), list programs/tones and sample sizes.
2. Find which samples are voice and which are effects, and how the US exe selects a voice (bank id + index).
3. If the index spaces match, build a read-time remap of the US sound-bank area to the JP banks (like K2's virtual
   speech area). If they do not, stop and report.
4. Check the JP-bank-through-US-driver combination with one battle in a replay; Codex review of any hook.

Step 1 gives a Japanese-voiced story with English subtitles for the cutscenes; Step 2 is needed for battle shouts and
war-council voices.

## 7. What you need to decide

1. Go or no-go for Step 1 (movies only)? It is cheap and keeps all risk low.
2. Is "Japanese cutscene voices, English battle voices" acceptable as a first release, or do you want everything
   Japanese (then Step 2 must be approved as a separate, uncertain piece of work)?
3. For the 19 movies with changed picture (opening, credits, GOP, story-card movies): keep the US audio and picture, or
   we inspect each one before deciding?
4. The Japanese disc stays your own copy and is read at run time (never shipped). OK to add a second disc path setting
   and a launcher row for it?
5. Eyes needed later: someone to watch the cutscenes for subtitle timing; I cannot judge that from the files.
