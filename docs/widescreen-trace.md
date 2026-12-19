# Kessen I (SLUS-20098) widescreen trace: where the 3D projection is built

Offline analysis of the ELF and the run 81 dumps (battle map, 4:3). Nothing launched, nothing edited.

## Result

The perspective projection is built on the EE, once per scene setup, by **FUN_0020c6f0**
(0x20C6F0) into a fixed matrix at **EE 0x3FB5C0** (row-major, rows of 4 floats). It is the only
code that writes that address (only address construction of 0x3FB5C0 for writing: 0x20C74C).

FUN_0020c6f0 (0x20C6F0..0x20C778):
- A = identity, A[0][0] = A[1][1] = [gp-0x7F24] (0x4AF8CC = 7.45069e-6), A[2][2] = [gp-0x7F20]
  (0x4AF8D0 = 1.5259e-5).
- B = identity, B[2][2] = [gp-0x7F1C] (0x4AF8D4 = 1.00196), B[2][3] = 1, B[3][2] = [gp-0x7F18]
  (0x4AF8D8 = -0.00195506), B[3][3] = 0.
- 0x3FB5C0 = A x B via func_37A920. Row 0 = [s,0,0,0]: the horizontal scale lives only in
  **[0x3FB5C0] (proj[0][0])**. proj[1][1] (0x3FB5D4) is the vertical scale, same value.
  The globals at 0x4AF8CC.. are static (ELF value = RAM value); 0x4AF8CC is shared by X and Y, so
  do not patch the global, patch the matrix.

Run 81 RAM 0x3FB5C0: [7.45069e-6,0,0,0] [0,7.45069e-6,0,0] [0,0,1.52889e-5,1.5259e-5] [0,0,-0.00195506,0].

Callers: only through the thunk **0x20C7C8** (`j func_20C6F0`), called from 0x2093BC (in
FUN_00209130, scene init, followed by FUN_0020C658) and 0x21BD88. The generated thunk
(generated/thunk_FUN_0020c6f0_0x20c7c8.cpp) calls FUN_0020c6f0_0x20c6f0 **directly**, while the
callers' `jal` go through `dispatchGuestBranch` (table). So a replacement must be registered on
**0x20C7C8** (or on both 0x20C7C8 and 0x20C6F0); replacing only 0x20C6F0 is bypassed.

Downstream (no other aspect source found):
- Per frame (FUN containing 0x20CA4C): view matrix built at 0x3FB580 (func_37AF20, look-at), then
  func_37A920(dst = *(gp-0x6598), 0x3FB5C0, 0x3FB580) = proj x view into the VU1 staging slot
  qw7..10 (EE 0x3FB680 + buf*0x100). Then FUN_0020C780(*(gp-0x6594)) writes the screen matrix
  qw11..14: 2048 at [0][0],[1][1],[3][0],[3][1], [gp-0x7F14]=32735.5 at [2][2],[3][2]
  (no aspect there: X and Y both 2048).
- Check: view row0 [0.686,-0.364,0.630] x 7.45e-6 = 5.11e-6 = staging qw7.x (second buffer
  5.114e-6); qw7.w = 0.630 x 1.5259e-5 = 9.61e-6. Consistent.
- 0x26ECFC: another proj x look-at product (from 0x3FB5C0) into $s6: inherits the patch.
- 0x2010B0 (world point -> screen, divides by w): uses the combined staging matrix: inherits.
- Effective focal length: screen x = 2048 + 1000 * Xview/Zview (GS units; 640-wide frame,
  half-width 320 -> horizontal half-FOV atan(0.32) = 17.7 deg at 4:3).

## Patch

Hook 0x20C7C8: call the original, then `float at 0x3FB5C0 *= (4/3) / aspect`
(16:9 -> 0.75; 21:9 2560x1080 -> 0.5625). Vertical extent is unchanged because proj[1][1] and the
screen matrix are untouched; only clip-space X narrows, so more world fits across the 640-wide frame
(Hor+). Same idea as K2's projectionBuilder, except K1's builder takes no matrix argument
(fixed destination 0x3FB5C0; do not read $a0). Idempotent as long as the original runs first
every call (it rebuilds the matrix from the globals).

## Confidence

High for the 3D world (battle map units/terrain go through the 0x3FB680 staging matrix that is
proj x view, verified numerically). Not checked: EE-side culling with its own FOV constants (objects
popping in at the side bands), 2D sprites/billboards with their own focal constants, other scenes
that point gp-0x6598 elsewhere (0x21CC40, 0x238D14, 0x272EA8, 0x2ACBCC, 0x2F72A4 redirect the
staging pointers; they may use their own matrices for menus/overlays). Search hits for 4/3 floats
(0x3FAAAAAB at 0x38A008 only) were not followed.

## One-run verification

Widescreen 2560x1440 (16:9), boot to the same battle map as run 81:
1. Log once at install and once after the first call: [0x3FB5C0] before/after (expect 7.45069e-6
   -> 5.588e-6) and [0x3FB5D4] unchanged.
2. Dump or log staging qw7.x vs qw7.w ratio at the battle map: x column should be 0.75 x run 81's.
3. Screenshot the battle map: round objects (unit circles, castles) not stretched horizontally,
   more map visible at the sides, same vertical framing as the 4:3 run 81 screenshot; watch the
   side bands for units popping in/out (would mean a separate EE cull).

## Follow-up (after run 82): grey wedges at the side edges = terrain tile culling

Picture: docs/widescreen-169-vs-43.png. Hypothesis (b) confirmed: the EE culls battle-map terrain tiles
with its **own 4:3 cull projection**, separate from the render projection at 0x3FB5C0.

Terrain renderer FUN_00288328 (0x288328):
- 0x288374: `M = [0x9B5880] x view(0x3FB580)` (func_37A920) on its stack.
- Loop over tiles (count = [0x972070] x [0x972074], tile stride 0x2B0 from 0x972080):
  `func_287758(tile, ..., M, 0x3FB580, ...)`.
- FUN_00287758: transforms the tile's 4 corner points (tile+0x260..0x29F) by M, divides by w,
  and builds outcodes against **+-1** on x, y and z. If all 4 corners are past the same plane,
  `tile+0x258 = 0` and the tile is not drawn (the draw loop at 0x288490 skips flag 0). Whole tiles
  disappear, which gives the straight diagonal and sawtooth edges.

Cull projection **0x9B5880**, built by **FUN_00288a00** (a0 = dst; its only caller is 0x286A18 in
FUN_00286918, map/scene setup, through dispatchGuestBranch):
`diag([gp-0x7994], [gp-0x7990], [gp-0x798C], 1) x persp([gp-0x7988], [gp-0x7984])`.
- gp-0x7994 = **0x4AFE5C = 4.76844e-5** (X) = 7.45069e-6 x 6.4 = render X scale x 2048/320.
- gp-0x7990 = 0x4AFE60 = 6.81206e-5 (Y) = 7.45069e-6 x 2048/224.
  So the cull frustum is exactly the 640x448 4:3 picture mapped to +-1, and it was not widened
  by the 0x3FB5C0 patch.
- Run 81 RAM 0x9B5880: [4.76844e-5,0,0,0] [0,6.81206e-5,0,0] [0,0,1.52889e-5,1.5259e-5] [0,0,-0.00195506,0].
- 0x4AFE5C is static (ELF = RAM) and FUN_00288a00 (0x288A2C) is the only reader. 0x9B5880 is read only by
  0x288350 (the terrain renderer) and written only via 0x286A1C.

### Patch (either one)
1. Simplest: once at boot (before any map loads), `*(float*)(rdram + 0x4AFE5C) *= (4/3)/aspect`.
   Only the X cull scale changes. Y, near and far stay the same.
2. If aspect can change at runtime: hook **0x288A00**: save a0, call the original, then
   `*(float*)(rdram + a0) *= (4/3)/aspect` (proj[0][0] of 0x9B5880; row 0 is [sx,0,0,0], same
   structure as the render projection). The matrix is rebuilt only at scene setup, so an aspect change takes
   effect at the next map load. To apply it immediately, also rescale [0x9B5880] directly.
Use the same factor as the 0x3FB5C0 patch, so the cull frustum matches the drawn picture exactly.

### Ruled out / not checked
- (c) VU1 clipping against fixed screen X: cannot produce this. The render patch narrows clip-space X,
  but GS-space coordinates stay in the same 640-wide range, so any fixed screen-X clip in the
  microcode behaves exactly as at 4:3. VU1 code was not read.
- (a) Map border: no. The wedge edges move with the view frustum (diagonal on the left, tile sawtooth on the right),
  and the cull math above explains them exactly.
- Not checked: unit/object culling (other code paths, not via 0x9B5880). The FOV constant search
  (320/240 hits at 0x31F83C.., 0x322C5C..) is 2D UI layout, not culling. The 3D sound code at 0x272330 reads
  0x3FB4D0/0x3FB4E0 but does not cull.

### Verify (one run, same battle map at 16:9)
Log [0x9B5880] (the built cull matrix; expect 3.5763e-5 at 16:9). The global [0x4AFE5C] stays 4.76844e-5 (static; only the built matrix is scaled). Screenshot: no grey wedges at
the left/right edges; terrain continuous to the window edges. Also watch units near the side edges
for pop-in (it would point to a separate object cull).
