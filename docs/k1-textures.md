# K1 texture sheets found by dumping (run105 trace, 150 s of title -> menus -> first battle; 2026-12-16)
Method: `K2_GS_TRACE` recording of the game, replayed offline with kzgs_replay `--dump-textures` (copy of K2's tool in
work\replaytool, run from there so K2's folders stay untouched). File name = texhash-palettehash-TEX0bits (0x2254 = 4-bit,
512x256; 0x2213 = 8-bit 256x256; 0x2654 = 4-bit 512x512). Sheet picture (game data, local only): work\sheet105.png.
63 textures in total. Hash = PCSX2 texture hash (first part of the name).

| Sheet | Hash | Format | What it holds | Palettes seen |
|---|---|---|---|---|
| Battle HUD sheet | 285cffb8c53d94f6 | 4-bit 512x256 | digits 0-9, "Troops / Special / Information", "% Left / Unit / Gone / Time", formation names (Pincer, Lance, Anvil, Reef, Horns, Arrow, Snake, Wedge, Block), L1/R1/F1/F2 boxes, tags | 12 (tints of one picture, as K2) |
| Officer name sheets | 5175cbe1..., 60f26cc1..., 6b534de9..., 92a43518..., 9e5a2f26..., c0348e45..., dce9eabd..., e5db1d5b..., f7beb4cc... (all palette ec084afd199a481c) and 442041106b2fbe9c, d5723b77ae552049 | 4-bit 512x256 | officer name lists (Tokugawa, Honda...; Yama, Asano...) in a serif face | |
| Battle unit panel words sheet (TBP 0x3840) | 72495fb895ccc3fc (2 palettes: d2e6c2556091ae69 digits, 1532d09c07806440 words) | 4-bit 512x256 | unit-type, status and stat words, thin digit row, formation names, vertical stat letters, "Insight"/"Battle", 4 black boxes (NOT names or stick icons: those are on 0x3a40 / 0x3b40, see work\review\panel-sheets.md) | item 9b second sheet |
| System font sheet | 4-bit 512x256 sheets starting with the letters "Checking memory card (8MB) for PlayStation 2 format" | 4-bit 512x256 | monospace Latin font used by the memory-card text | several |
| Title logo | e13a83e2f9a401cf | 4-bit 512x512 | KESSEN logo | |
## Findings
- K1 has NO PS2 face-button icons on these sheets: only L1/R1/F1/F2 boxes and L3/R3 stick icons on the HUD sheets.
  So "Xbox buttons" in K1 = the L1/R1/L3/R3 pieces (and any text prompts such as "Press Start") — to be confirmed in play.
- K1 layout is like K2's (one HUD sheet with tinted palettes + separate name sheets): the K2 HUD approach carries over,
  but sheet size is 512x256 (K2: 512x128), so K2's hook (TW==9, TH==7) must be extended to TH==8, and all rects redone.
- The big menu captions ("Enemy Officers", "Commander") are not in this list at all; they came from other dumps not yet seen
  (a longer recording through the save/officer screens is needed).

## 8-bit 256x256 sheets (36 distinct, same dump; picture work\sheet105b.png)
- Terrain map tiles (about 20 of them), troop sprites, cloud sprites, ring/orb effect sprites, sword/banner sprites,
  officer armour parts.
- Menu/format sheets: "1st/2nd/3rd, EAST/WEST, number plates 1-5" (formation/side-select), "PRESS START BUTTON + (c) 2000 KOEI"
  (text baked into pictures, so no PS2 button icon: the word "START" is part of the art).
- Parchment pages of "A note from the creator" (full-size bitmaps of text, 256 wide strips): pictures, not a font.
=> K1 text is almost all pre-rendered pictures. There is no runtime font to redraw except the memory-card system font.
   The realistic K1 options are therefore: (a) AI-upscale the text/HUD/menu pictures (item 8 HD textures), (b) redraw the
   few HUD words (digits, Troops/Special/Information...) procedurally, (c) swap the L1/R1/L3/R3 icons for Xbox LB/RB/L/R.

## CORRECTION (live run 108, same day)
The memory-card dialog draws a Triangle 'No' and Cross 'Yes' icon pair in the system font; so face-button icons and a runtime font DO exist in K1. The 'no face-button icons' finding above was wrong (it only reflected sheets looked at by eye). e13a83e2f9a401cf = the dialog's parchment box, not the logo.

## Memory-card dialog identified (2026-12-17, work\review\ident-result.md)
- Text: dynamic 28x28-cell glyph-cache atlas, 4-bit 512x256 at TBP 0x3d40, palette hash ec084afd, tex hash changes as glyphs
  are added (dialog: 9e5a2f2662986406). Icons: static cells of the HUD sheet 285cffb8c53d94f6 at TBP 0x3740
  (Triangle x194..222, Cross x162..190, y80..108); panel is a 9-slice from the same sheet (x24..96, y48..80).

## Battle HUD sheet 285cffb8c53d94f6: lettering cells and palette indices (item 9b, 2026-12-17, work\review\hud9b-result.md)
Method: the real palette indices of the sheet were read at run time (rtxP in the hook, dumped once per palette from the trace110 replay): the same 512x256 index
picture under all 12 palettes. Index 0 = clear; 1..13 = a ramp (dark stroke 1-2, greys, light 12-13); 14-15 = white highlights (alpha 0 in the pale 1f98 tint, 128 in 60d4,
alpha 1 in the red/blue tints). Lettering is the artists' pixel art: a dark stroke, a light highlight at one side and grey in-between texels. Palettes in trace110 (build
order): 60d4, 642d, d879, 1f98, fc5d, 92d1, be37, 9ae7, 6e99, 8e81, a414, fd15.
Cells (x0,y0,x1,y1 texels, end exclusive; the redraw touches only these):
| Cell | Rect | Background |
|---|---|---|
| Troops / Special / Information | (248,50,312,76) (312,50,383,76) (383,50,501,76) | clear |
| % / Left / Unit / Gone / Time | (264,76,285,94) (294,76,336,94) (354,76,394,94) (398,76,447,94) (454,76,507,94) | clear |
| Horse / Rifle / Bow | (255,241,309,256) (309,241,352,256) (352,241,401,256) | clear |
| Defect / Bide / Build / Ambush (command boxes) | (353,101,399,116) (359,125,392,140) (356,149,396,164) (353,173,399,188) | grainy box (ink = index 1..7) |
| Pincer Lance Anvil Reef Horns | (257,197,303,211) (306,197,350,211) (353,197,397,211) (405,197,442,211) (449,197,495,211) | button |
| Arrow Snake Wedge Block | (256,221,303,235) (305,221,349,235) (352,220,399,238) (402,221,445,235) | button |
| digits 0-9 ? + (grey outline, 10 texels apart: 0:0-9 1:11-16 2:20-29 ... 9:90-98 ?:100-108 +:110-118) | (0,160,120,177) | clear |
| small black digits 0-9 (7 wide, rows 242-254) | (0,241,80,256) | clear |
| small ? + | (65,225,81,236) | clear |
Not touched: SELECT / START (bold sans art), "? ? ?" boxes, L1/R1/L2/R2 + face buttons + D-pad (Button Icons), the W / E plate, the big parchment frames.
IMPORTANT (found in 9b): the unit panel's "Attack" / "Firm" word, its 4-digit number and the officer names are NOT on this sheet. Painting the whole 285c replacement
sheet magenta in frame 6600 recoloured only the panel background, the dialogue box and the health frame. The words come from other 4-bit 512x256 sheets at TBP 0x3840
(status words Attack Firm Battle Relief Stand March Ambush Pursuit Retreat Rest Routed, unit-type names Foot Spear Bow Rifle Horse Lancer Cavalry, Zeal Fame Plot Task
Insight Total Morale Fatigue, a thin digit row; two palettes seen, grey and green), and the name sheets at 0x3a40 / 0x3b40. The 0x3840 sheet's hash is not in the dumps
(--dump-textures did not capture it); it needs its own item (hash discovery first).

## Battle unit panel sheet cells (72495fb895ccc3fc, 512x256, item 9b)

Texel rectangles (x0,y0)-(x1,y1), end exclusive, read from the index picture (live palette indices; both palettes share one index picture: 0 clear, 1 darkest ink, 2..13 ramp, 14/15 highlights). These are the cells `kzDrawPanelWords` rounds when battle_hud = sharp (the same hook and one build per palette as sheet 285cffb8c53d94f6). Officer-name picture cells (0x3a40 / 0x3b40) are item 8a and not listed.

| Cells | Rect(s) | Ink guard |
|---|---|---|
| Unit types Foot Spear Bow Rifle Horse Lancer Cavalry Cavalry-f Rifle-f Ninja-f (raised 96x22 buttons at x256, pitch 24, k = 0..9) | (257, 24k+2)-(351, 24k+20) | near index 1..7 |
| Status words, column x352 (48x20 cells, pitch 20): Battle Attack March Ambush Pursuit Retreat Reform Form (j = 0..7), Stock (j = 8) | (354, 20j+2)-(399, 20j+18) | 1..3 (Stock: 1..7) |
| Status words, column x400: Relief Stand Firm Rest Routed (j = 0..4), "??" (j = 5) | (402, 20j+2)-(447, 20j+18) | 1..3 (??: 1..7) |
| Stat words on clear ground | Zeal (455,0)-(501,20); Fame (454,24)-(502,45); Plot (455,48)-(497,68); Task (455,72)-(501,92); Total (448,97)-(500,117); Morale (448,120)-(512,140); Fatigue (448,143)-(512,168) | any non-clear |
| Thin digit row 0-9 ? + (10-texel cells, digit d at x = 256+10d) | (256,240)-(376,256) | any non-clear |

Not touched (not in the brief): formation names at x0-250, the small icon column x176-250, vertical letters Z-e-a-l / I-N-T / C-H-R (x400-440, y120-250), "Insight" and "Battle" (352,190), the four black boxes. The "Attack"/"Firm" cell draws U352.5-400.5 V20.5-40.5 (and 400.5-448.5, 40.5-60.5); the 4-digit number is four 10x16 sprites of the digit row.
