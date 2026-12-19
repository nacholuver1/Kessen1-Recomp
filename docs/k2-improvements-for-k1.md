# Kessen II improvements over plain emulation, and what Kessen I has (2026-12-16 survey, read-only)

Source: read-only survey of D:\Kessen II (docs, settings, app headers) vs E:\Kessen\k1proj. Port: G = generic, A = needs K1 game addresses, R = needs per-game research. Items marked unverified were not checked in code.

## Already in Kessen I
GPU graphics backend (--gs pcsx2, K1 default since 2026-12-16), microVU VU1, bounded VBlank backlog, IOP poll fast-forward and the runtime fixes (shared fork), input script/record, screenshots, perf and timeline logs, audio capture, EE sampler, present_new_only hook.

## Not yet in Kessen I (ranked: port first)
1. Settings/launcher wiring: internal resolution 1-8x, anti-aliasing, anisotropic filtering, sharpening, fine_depth (armour flicker fix), display modes. G, effort S, low risk (the K1 PCSX2 tree has the hooks; K1 main does not set them).
2. Player defaults ee_loop_cycles=8 and VU1 thread: A/B on K1 replays first. G, S.
3. K1 frame gate (candidate 0x2081E0) + idle-skip hook. A, M, medium (trace first).
4. Widescreen Hor+ (K1 has a stub; needs the 3D projection address). A, M, medium.
5. Keyboard/mouse as controller, rumble: built, verify pad words (candidate 0x4B11B8..D0). G, S.
6. Launcher, updater (SHA-256 verified), recomplauncher.json, save import and card backup, disc finder: copied, not built; K1 save name and product code (SLUS-20098) differ. G, M.
7. AI-upscaled movies (same CD/MPEG hooks, shared fork). G, M.
8. HD textures, sharper HUD/menu-font/button-icon patches. R, L, medium.
9. wide2d HUD repositioning (needs K1 HUD rectangles from GS logs). R, L.
10. Smooth 60 fps figure interpolation (needs K1 VU1 figure layout; K2's own 60 unlock parked). R, L, high.

## Not portable by address / skip
K2-only: COP2 MAC-flag patch, sceVu0MulMatrix NaN fix, overlay resolvers, battle-music IOP leak fix addresses, map-menu Triangle fix, far_soldiers patch words (K1 would need its own research), Japanese voices (sector tables differ), 60 fps unlock (abandoned in K2).
Sound: PCSX2 SPU2 gives silence in K1 until K1's sound driver is wired (runs 61/62); keep --spu2 toolkit.
Dev tools missing in K1: --selftest and HLE audit (needs K1 bound-function list).

# DECIDED ORDER AND PLAN (Fable as the user's stand-in, 2026-12-16)
0. Regression harness first: `work\s30.txt` walk, 150 s, lean, default GS, shots at fixed game times (title, menu, side select, battle map). Run twice on the current exe to learn if shot hashes repeat; if not, use mean pixel difference with a threshold set from those two runs. Pass = scene sequence equals runs 42/44, shots match, min vps >= 55, 0 errors, audio holes no worse. Run after every item. The 1900 s run-42 walk runs after items 2 and 6 only. Copy exe and changed files aside before each item (no git).
1. Settings wiring (resolution 1-8x, AA, aniso, sharpening, fine_depth, display modes), all off by default. Pass: log shows value applied; a 4x shot shows more edge detail on title and battle map; min vps >= 59. Codex review.
2. Widescreen Hor+. Trace first, no patch. Pass at 2560x1080: 3D wider, vertical extent unchanged on the battle map, 0 errors, 4:3 still passes regression. Stretched 2D accepted for now. Codex review. Opus only if Sonnet fails twice on the projection address.
3. Keyboard/mouse and rumble: scripted keyboard input drives the same walk; pad words 0x4B11B8..D0 match a controller run.
4. Launcher, recomplauncher.json, save import, card backup, disc finder (SLUS-20098). Pass: builds; clean-folder first start reaches title; manifest validates; card backup restored byte-identical. Updater built, not tested against GitHub. Codex review.
5. ee_loop_cycles=8 and VU1 thread: ABBA, 4 runs of 420 s on the run-35 battle script under a CPU limit (4 cores, boost off). Keep only if median vps or 5th percentile improves >= 5% with no regression failure. One batch only.
6. Frame gate (0x2081E0) + idle skip: trace run first. Pass: vps 60 +-0.1, CPU cores busy down >= 10%, same scene sequence, 0 new audio holes. Codex review.
7-9. AI movies, HD textures/HUD patches, wide2d.
Common: one change per run; criterion written into stage-a-plan.md before the run; max 3 attempts per item, then revert and park. Sonnet implements, Haiku reads logs and shots, Codex reviews items 1, 2, 4, 6. Windows <= 2560x1440.
Dropped: figure interpolation, 60 fps unlock, K2-address patches, Japanese voices. Deferred: PCSX2 SPU2, --selftest/HLE audit, far_soldiers.
For the human (not blocking): eye test of widescreen and 4x; hands-on keyboard/mouse/rumble feel; whether any setting ships on by default; launcher look; anything public; runs after 14:00 EST need fresh approval.
