# Item 8b inventory: HD upscale of the 3D battle-world textures (2026-12-17)

Read-only inventory. No source, game file or build was changed. Sources: `docs\stage-a-plan.md` (items 8a, 8b, B7bx, B7cm, B7cq, B7cs, B7ct, B7cv), `work\review\disc-scanner-feasibility.md`, `work\review\kill-test.md`, `docs\k1-textures.md`, `app\hd_disc.cpp`, `app\hd_pictures_list.h`, `app\hd_textures.cpp`, `app\hd_textures_disc.cpp` (Kessen II code, the origin of the method), `work\replaytool\textures\SLUS-20098\dumps_run105_63\` (63 dumped sheets), `docs\stage-b7-black-screen-analysis.md` (stripe root cause).

## 1. Plain-English summary

**What 8b would change.** The battle map is drawn from small picture files: the ground tiles, the troop and unit figures drawn as flat pictures, the cloud and mist layers, the ring and orb effects, the banners and the sky. Item 8b would make a cleaner 2x copy of those pictures with the same AI-plus-check method we already use for the menu pictures (8a). The palette, the colours and the shapes stay the same. It is meant to look like a sharper PS2 game, not a new art style.

**How big the job is.** Bigger than 8a, and not yet measured. The menu pictures (8a) are a fixed list of 10 pictures that are known and checked. The battle pictures are not yet fully listed: we have seen 36 different 8-bit picture sheets in one 150-second recording (title, menus, first battle), and the game's disc holds about 570 distinct picture blobs in total. We have not yet recorded the other battle scenes (second terrain, camera pan, other units, weather, the mist), so the full list of what the battle needs is unknown.

**What could go wrong.**
- Seams: a ground tile is cut into pieces that join each other. A 2x copy can blur the edge pixels so a visible line appears where two tiles meet. The check for this is a seam-step test.
- Moving scenes: when the camera pans, a sharpened picture can shimmer or crawl compared with the original. The check is a pan recording.
- Pictures that are not pictures: some sheets carry data (colour tables, masks, the 3D armour and face textures). Upscaling them changes the game, not just the look. These must stay out. Our earlier test already removed the armour and face textures from the menu list for this reason.
- Mist and the PS2 dither pattern: the mist is built from a dither (a fine weave of dots). When the window is shrunk below the game's internal size, this weave can show as vertical streaks. We found that cause (run 134 and after). An upscaled mist layer must not make that worse. The internal-size setting must be checked with it.
- Speed: a bigger picture costs more memory and more time on each frame. The frame rate must stay within 5% of the original.

**What you would need to judge by eye.** You would view the same battle scenes twice, with the original and with the 2x version, and say which looks like a cleaner PS2 game without looking different in style. In the 8a test, two blind pictures were shown (you did not know which was which) and you picked the AI version both times. Item 8b would need the same kind of blind check on terrain close-ups, a slow camera pan, and a unit close-up. You would also check the mist and sky against the dither. The numbers (seam step, shimmer, colour change) are checked by the program, but the final judgement is yours.

## 2. Texture categories in the battle world

Counts come from the one recording we have (`dumps_run105_63`: 63 sheets, 37 of them 8-bit 256x256, 25 of them 4-bit 512x256, 1 of them 4-bit 512x512) and from the disc scanner's totals (`work\review\disc-scanner-feasibility.md`: 674 containers in `LINKDATA\ALLDATA.BIN`, 571 distinct blobs). Where a category has no measured count, the table says unknown.

| Category | What we know | Count / size | Covered by 8a now? | Known risks for 8b |
|---|---|---|---|---|
| Terrain map tiles | Listed in `docs\k1-textures.md` as "about 20" in the 8-bit 256x256 group, seen in the first-battle recording. Only one battle map seen. | About 20 seen (one map). Other maps unknown. 256x256 8-bit. | No (8a list excludes terrain on purpose). | Seams between tiles (the main risk); tiles may repeat across the map; palettes may be made at run time for some. |
| Troop and unit sprites (soldier figures, officers' armour parts) | Listed as troop sprites and officer armour parts in the 8-bit group. The armour/face textures `ae6bccff5e792ec7` and `79410103de5f8452` are 3D model textures and are out of scope for the 2D method (kill-test finding). | Not separately counted. Sizes unknown. | No. | Figures are drawn with transparent edges; upscaling can make halos. Some are 3D model textures and must not be touched. |
| Cloud and mist layers | Listed as cloud sprites. Mist is a dither (dot pattern) over the battle map. | Unknown. | No. | Mist plus dither: upscaling can change the weave; the streak problem seen at high internal size in 16:9 is downscale aliasing of this dither (B7fe). Not yet a texture fix. |
| Ring and orb effects | Listed as ring/orb effect sprites. | Unknown. | No. | Blend and alpha must stay as the game sets them; a changed edge can change the glow. |
| Banners and sword pictures | Listed as sword/banner sprites. | Unknown. | No. | Lettering or emblems on banners must not be redrawn; check any text is unchanged. |
| Sky | Not identified as its own sheet in the recording. Most likely part of the 8-bit or 4-bit groups; unconfirmed. | Unknown. | No. | Gradients: AI tends to change smooth gradients (the 8a test saw grain wiped flat on grass and earth), so a sky gradient may band or flatten. |
| Palette-animated textures | None identified yet. The 12 tints seen are on the battle HUD sheet `285cffb8c53d94f6` (item 9b, not 8b). | Unknown for the world. | No. | An animated palette changes colours each frame; an upscaled picture with a fixed palette could be wrong. Must be found before any 8b change. |
| Textures used as data or masks | Names of such sheets are known only by look: the glyph atlas (run-time), the dialog box, and the memory-card text. In the world, masks and lookup tables are not yet identified. | Unknown. | Glyph atlas and dialog are excluded. | Masks and tables used as data: upscaling changes the game, not the look. Must be excluded by name and look. |
| Glyph and text pictures in the battle | The battle HUD text is item 9b. Name plates in battle are item 8a. | Covered elsewhere. | Partly (8a plates). | None new for 8b. |

Totals, for planning: 8-bit 256x256 is the largest group on disc (395 of 674 containers, from the scanner). Terrain and most figures are probably in this group, but this is not yet proven per sheet. The 256x128 group (105 containers) and 50x192 group (80) are not yet matched to any category. The 95 non-power-of-two containers are unnamed.

## 3. Data that already exists locally, and what is still missing

**Already exists:**
- `work\replaytool\textures\SLUS-20098\dumps_run105_63\`: 63 picture dumps from one 150-second recording (title, menus, first battle). Sheet names carry the hash, palette and format, as in `app\hd_pictures_list.h`. Covers the menus and the start of one battle only.
- `work\replaytool\textures\SLUS-20098\dumps\`: a second folder of 63 files (content not compared in this inventory).
- `work\hd7\`, `work\run116dump\`: movie dumps (item 7), not battle textures.
- Disc scanner: `app\hd_disc.cpp` (540 lines). Scans `LINKDATA\ALLDATA.BIN` for the picture containers, returns the name and pixels of each. Test result: 674 containers, 40 of 50 hashes reproduced, 37 of 63 full names matched, about 0.19 s warm. Covers the static disc pictures, not the run-time ones.
- Older Kessen II texture code for reference: `app\hd_textures.cpp` (740 lines) and `app\hd_textures_disc.cpp` (353 lines). These hold the method (GS block order, hash rule). Not battle-specific.
- Analysis notes: `docs\k1-textures.md` (sheet table), `work\review\kill-test.md` (AI versus plain upscale, blind picks), `docs\stage-b7-black-screen-analysis.md` (stripe root cause).
- Not battle-specific: `work\a5_census.json` and `work\a5_census.log` describe the 124 movie files (item 7), not textures.

**Still missing (to produce before any 8b build):**
1. A full battle recording: a second terrain map, a camera pan across one map, a unit close-up, the mist and sky. The first recording shows one map only (B7cu, B7bx: "need 3-4 more traces").
2. A name list for every battle picture: texture hash, palette, format, and what it shows (terrain, figure, mist, sky, banner, effect). Done by matching the new dumps to the disc scanner's output.
3. The palette rule for run-time palettes. The disc scanner names about 15 pictures wrongly or not at all because their palettes are made in memory. Any battle sheet with a run-time palette needs a separate route.
4. A per-tile check of seams and palette changes across a pan (offline replay of the recording).
5. Confirmation which sheets are data, masks or lookup tables (by look and by how the game reads them).

## 4. Ranked first experiment (smallest useful test)

Goal: decide whether a 2x copy of battle pictures can pass the checks and the eye test, using as few pictures as possible.

Ranking, from the evidence:
1. One terrain tile sheet, the most-used 8-bit 256x256 tile from the first-battle recording (not an armour or face texture; no run-time palette). Why first: terrain covers most of the screen, and its seams can be measured offline on a replayed pan.
2. One troop sprite sheet with a plain palette (no tint), judged on a still close-up. Why second: figures are small on screen, so the risk is lower but the halo check matters.
3. Mist and cloud layers: only after the stripe fix holds at the chosen internal size, because the dither weave interacts with any sharpened layer.
4. Sky, banners and ring effects last, one at a time.

Test design (criteria written before the run, as the SOP requires):
- Build three packs for the one tile sheet: the original (no pack), a plain 2x (bicubic plus back-projection, no AI), and an AI 2x with the same back-projection. Same as the 8a kill test.
- Offline replay of a battle pan (the recording used for 8a is the baseline). Frames with the pack on and off must differ only inside the replaced tile.
- Seam test: the step across a tile edge at the 2x copy must be no more than 1.5 times the step with a plain bilinear 2x (the limit already set in `docs\stage-a-plan.md`).
- Shimmer test: high-frequency energy across the pan at most 1.2 times the original (also from the plan).
- Colour and shape: mean change after shrinking back to the original size within the 8a limits; no new colours (palette unchanged).
- Frame rate: median within 5% of the original, in one session, with a settled run (ABBA order).
- Judgement: a blind pick by you, as in the 8a test (three versions of the same close-up, labelled afterwards). Pass means you pick the AI or plain version, or cannot tell the difference, and the original is not preferred because it looks wrong.

What to report to you after the run: the seam number, the shimmer number, the frame-rate number, and the blind-pick result, in plain words. If the AI and plain versions look the same, we ship the plain one or hold 8b, as decided for 8a.

Not yet decided, and needs your say before a build: whether 8b is worth doing at all, given the cost, and whether to start after the mist stripe fix (recommended) or before it.
