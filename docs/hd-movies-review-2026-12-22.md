# HD movies: review of the "filter at 1x inside the MPEG HLE" plan (2026-12-22)

Nothing built, nothing launched. Brief: `work/hdlive-brief.md`. Codex: `work/hdlive-codex-out.md`. Fable: report in session only,
summarised here.

## Findings, rechecked against `work/hdmov_fog.csv` (opening movie, LBN 1589147, 6192 presents)
- The overlay dropped out 6 times in near-white fog (presents 1038, 1108, 1154, 1238, 1712, 1719; 2 to 10 presents each)
  although the match was good (diff 0.35-0.73). Probably the "flat frame" rule (`hd_movies_play.cpp:489,526`): inferred, not logged.
- The sharp picture led the game's by mostly 3 pictures, sometimes 2 (brightness alignment), not "about one present" (B7er).
  That explains the 4-9 level sharp-versus-game difference. No sign of a game-drawn fog layer.
- Which of the two the user saw as flicker is not established.
- Fable, by code order (not rechecked here): F12 shots include the HD overlay (`player.cpp:469` draws before the capture).

## Objections and answers
| Objection | Who | Answer |
|---|---|---|
| "About the same gain at 1x" is unsupported; probably less than the old, already "minor", gain | both | Accepted: claim withdrawn |
| Offline blind comparison before any code | both | Accepted: next step |
| New method removes overlay faults but cannot promise no flicker (source 15 Hz ripple remains) | Codex | Accepted |
| Better: swap a 2x/AI picture at the game's texture upload, keyed by the MPEG hand-over; game still draws it | both | Accepted as preferred if sharpness is wanted; needs a GS trace of a movie (one launch) |
| AI upscaling does not require an overlay | both | Accepted: my statement was wrong |
| Fix conversion flags (`MPEG.cpp:412`), filter on YUV, filter once per delivered picture | Fable | Noted for any 1x work |
| A flat-frame fix would probably have cured most of the old flicker | Fable | Open: the picture lead is also a candidate |

## Comparison to make (predeclared)
About 6 crops (face, fog, text, motion) from original frames, labels hidden: (A) original enlarged plus the present
sharpening, (B) deblock + sharpen at 1x, (C) the old 2x recipe, (D) Real-ESRGAN. Pass for an arm: the user prefers it over A in
at least 5 of 6 crops with no halos, grid or lost texture. No arm passes: leave HD movies off and close the item.
Stills cannot judge flicker or shimmer; a winner still needs a moving and in-game check.

## Pictures made 2026-12-22
`work/hdcompare/Kessen-cutscene-comparison.html` (scripts in `work/hdcompare/scripts`, labels in `work/hdcompare/key.json`). Six scenes, shown as a
simulated 1920x1440 movie box (not captured from the game); arm D has the back-projection step (AI picture forced to match
the original when shrunk back). Awaiting the user's choices.

## Result (user, 2026-12-22): answer `1:4 bad=12 | 2:4 | 3:same | 4:4 | 5:4 | 6:4`
Decoded with key.json: scene 1 AI (light and old 2x marked bad), 2 light, 3 no difference, 4 old 2x, 5 old 2x, 6 old 2x.
Picked over today's picture: old 2x 3 of 6, AI 1, light 1. NO ARM PASSES the predeclared 5 of 6. Note: version 4 was picked in
all 5 scenes that had a pick although the labels were shuffled, so position in the list probably drove choices more than the
processing did. By the predeclared rule HD movies stay off (already off and hidden in the launcher); no code changed.

## Retest (user asked, 2026-12-22): design and pass mark, written before building
Why: every pick in round 1 was position 4. Now two pictures at a time (today against one candidate), flipped in place, A/B
assignment random per trial, order random. Candidates: old 2x and AI (light cleaning dropped: marked bad once, picked once).
6 scenes x 2 candidates x 2 showings (A/B swapped) = 24 trials, plus 4 blanks (today against itself) = 28.
PASS for a candidate: preferred over today in at least 10 of its 12 trials ("no difference" counts against), with its
damage marks no more than today's. Blanks: a preference claimed on 3 or 4 of 4 means the picks are not reliable and a pass
does not count. Neither passes: HD movies stay off, item closed, no third round on stills.

## Retest result (user, 2026-12-22): `Bx.A.B.B.A.A.S.B.A.B.S.S.S.B.A.A.A.B.B.S.B.A.A.S.Ay.B.A.B` (key2.json, scripts/score.py)
- AI: preferred over today 12 of 12, no damage marks. PASS.
- Old 2x: 8 of 12 (today 2, no difference 2), 2 damage marks. FAIL.
- Blanks: "no difference" 4 of 4, so the picks count.
Next: moving check of the AI arm (with back-projection) before any game work; then the route into the game (preferred: swap
the picture at the game's texture upload; needs one GS trace of a movie, ask before launching).

## Moving clips (user: "Make the clips", 2026-12-22), rules written before building
Six 4 s clips around the still scenes, today against AI + back-projection, A/B random per clip, flipped in place in step,
plus 2 blank clips (today twice). PASS: AI preferred in at least 5 of the 6 clips AND marked for shimmer/flicker/crawl in no
more clips than today. Blanks: a preference on both means the picks are unreliable. Also measured (reported, not the gate):
mean frame-to-frame change, AI over today (earlier PoC limit 1.2).
Clips made: `work/hdcompare/Kessen-cutscene-clips.html` (+ `clips/`), labels `key3.json`, 8 trials; playback checked (800x600,
4 s, pair in step). Frame-to-frame change AI/today per scene: 1.089, 1.100, 1.041, 1.060, 1.208 (map lettering, just over the
PoC's 1.2), 1.095. Awaiting the user's answers.

## Moving clips result (user, 2026-12-22): `A.A.S.B.B.S.A.B`
AI preferred 6 of 6, no shimmer marks, blanks "no difference" 2 of 2. PASS (includes the map lettering, 1.208 frame change).
NOT yet tested: in the game. Next: one GS trace of the opening movie (K2_GS_TRACE) to see how the game uploads the frame,
to decide whether the AI picture can be swapped in there. Ask before launching. Full pack estimate from the earlier PoC:
about 2-3 h on the RTX 4070 SUPER; F had 42 GB free.

## GS trace of the opening (user: "Start the run", 2026-12-22)
`work/hdcompare/scripts/trace_run.ps1` (45 s, test cards, all four card folders unchanged, exit 0, no log errors; guest_vps
fell to about 36 late in the run, presumably the 1.2 GB trace writing, not checked). Trace: `work/hdcompare/tracerun/gs.bin`;
readers `trace_parse.py`, `trace_draws.py`.
- A movie picture is 1120 host-to-local uploads of 16x16 CT32 blocks (640x448) straight into a FRAME BUFFER, alternating
  dbp 0 and 4480 (FBP 0 / 140), one picture per 2 vsyncs. No texture, so no texture replacement is possible.
- In the sampled stretches (vsync 600, 1200, 1700, 8 each) nothing else is drawn: no game fade or fog over the movie.
- Design this allows: tag each frame buffer with the picture number whose upload filled it; at present draw the AI picture for
  the displayed buffer's tag. Exact identity, so no brightness matching, veto or tint. To settle when building: which 448 of
  the 480 rows are uploaded; fades at movie start/end; how the tag is taken (upload data against the delivered picture).

## Build (user: "Build it", 2026-12-22)
Geometry (`scripts/geometry.py`, 5 pictures of the opening): uploaded data = decoded rows 16..463 bit for bit (difference 0.00).
Design: the MPEG HLE reports each delivered picture (number, RGBA); the app hashes its 40x28 blocks. The GS wrapper hashes the
uploaded blocks per frame buffer, looks the picture up, tags the buffer; any vertex draw clears the tags. At present the tag of
the displayed buffer picks the AI frame; rows 32..927 of the 1280x960 picture cover the frame. No matching, veto or tint.
PASS, written before the test run (opening movie, K1_HD_MOVIES_CSV log):
1. at least 99% of movie presents that have a picture tag draw the AI frame, and at least 99% of the movie's presents have a tag
   (fade frames the game draws itself excepted and reported);
2. among moving presents, the tagged picture matches the presented frame better than N-1 and N+1 in at least 99%;
3. exit 0, no new log errors, guest_vps median >= 59, card folders unchanged;
4. setting off: no observer registered, no parsing, no decoder thread (by code reading).
Then the user watches it; that decides acceptance. One launch now, asked first.
Built: `app/hd_tag.{h,cpp}`, rewired `hd_movies_play.cpp`, `gs_pcsx2.cpp`, one observer in the toolkit's `MPEG.cpp`
(originals in `work/backup-hdtag/`; `patches/ps2recomp-k1-on-a7e07ff.patch` NOT yet refreshed, do before any commit).
Test switch K1_HD_MOVIES_PARTIAL=1 (incomplete pack). Offline replay of the trace (`work/hdcompare/tagtest`): no untagged
vsync, skip or backward step inside the opening. Codex: 6 rounds, last "no issues" on hd_tag.cpp (earlier rounds covered the
other files; `work/hdtag-codex-out*.md`). Opening AI video: `scripts/make_ai_movie.py` -> `out/k1/Release/movies/hd/1589147.mp4`.
The builder for all 124 movies (hd_movies.cpp) still makes the old filtered ones: change after the user accepts the opening.

## Test run 1 (2026-12-22, opening, `work/hdcompare/hdrun`)
- Exit 0, no errors logged, cards and settings unchanged, guest_vps median 59.9 (pass). User: "Video quality is good".
- (1) FAIL as written: tagged 98.34% of logged presents (26 untagged before the first picture, 89 after the last; not
  verified to be game-drawn fades), drawn of tagged 97.63%. 159 of the 162 misses fall 1-3 presents after a PNG dump
  (every 60th present), so the test's own dumps caused them; without those 99.95% (post hoc).
- (2) FAIL as written: N best in 71.72% of moving presents. The measure does not separate near-identical neighbours:
  a neighbour never beat N by more than 1.0 (0-255), median diff N 1.35, prev 3.56, next 3.29. Screens vs source
  frames: 81 of 86 moving dumps best at N; the other 5 are near-identical frames or white fog.
  Restated for the next logged run: a neighbour beats N by more than 1.0 in under 1% of moving presents.
- host_fps median 46 (user saw about 44), 7 audio underruns: cause not shown. Next: run without CSV and dumps.

## Viewing run 2 (2026-12-22, `hd_run.ps1 -Watch`: no CSV, no dumps)
host_fps 59.7 and guest_vps 60.0 (2 audio underruns, in the second 5 s window; none after). Opening: 8768 of 8883
presented frames from the AI video (114 unlabelled, 1 not decoded in time). So run 1's ~46 fps came from its logging.
Cards and settings unchanged. Waiting for the user's verdict before the 124-movie builder work.

## Auto Mode until 2026-12-23 14:00 EST (user: "Yes, make all 124. Auto mode until 2pm tomorrow.")
User accepted the opening (picture and sound). Disc: 124 movies, 4.0 GB, about 108 minutes (~194k frames), about 9 GB out.
Plan: (1) builder (hd_movies.cpp): Real-ESRGAN via hd_pictures' pinned download (no new download), per movie: idet, PNG
decode at fps=30 (number = index), 300-frame chunks, realesr-animevideov3 x2, 10 back-projection rounds as an FFmpeg
filter graph, h264_mf 1280x960 q90 14M segments, concat copy; new recipe string; (2) check against the accepted Python
output; (3) Codex review; (4) build all 124 with it; (5) verify every movie; (6) one game run; (7) commit (Fable).
Held for the user: release, push.
Pass marks (written before the runs):
- Recipe match: on 300 opening frames, FFmpeg back-projection vs the Python one (before encoding) >= 45 dB PSNR, and its
  shrunk-back PSNR to the original not more than 1 dB below Python's.
- Every movie: MP4 exists, 1280x960, frame count = last picture number + 1 of its source, 30 fps steps, sampled frames
  shrunk to 640x480 >= 35 dB PSNR to the source frame of the same number.
- Game run (opening, builder's file, logging off): >= 98% of presented movie frames from the AI video, host_fps median
  >= 58, no new log errors, cards and settings unchanged.

### Progress (2026-12-22 18:41)
- Builder done; recipe check: FFmpeg back-projection vs Python 49.8 dB (pass), shrunk-back 64 dB. `-j 4:2:4`, about 20 fps.
- Three-movie trial: verify_movies.py flagged one opening frame: the player's SWS_POINT conversion darkened by 1-2 levels.
  Fixed in hd_movies_play.cpp (BILINEAR|ACCURATE_RND|FULL_CHR_H_INT); all three pass.
- Codex: builder + player, 17 rounds, final "no other concrete issues" (`work/hdai-codex-out*.md`).
- Full build running since 18:38, log `work/hdcompare/build_all.log`. AFTER it ends: recompile (source has review fixes made
  while it ran; output unaffected), rerun the builder (writes done.txt / skips made movies), then
  `python -I work/hdcompare/scripts/verify_movies.py work/hdcompare/build3.log work/hdcompare/build_all.log`, the game run
  (`hd_run.ps1 -Watch` without K1_HD_MOVIES_PARTIAL; Fable approves), pack size vs the texts (kNeedFreeBytes, "about 10 GB",
  README, patches/ps2recomp-k1 patch refresh for MPEG.cpp), content check, Fable-approved local commit.

### Full build checked, game-run approval (2026-12-22 22:12)
- Build: 124 movies in 208 min, no failures, 11.7e9 bytes; rerun says already made; verify_movies.py: 124 checked, 0 failed
  (worst sample 39.3 dB or better in the tail shown; mark 35). Toolkit patch refreshed (applies clean on a7e07ff). Exe 22:09:46.
- Fable (user's stand-in): approves ONE launch, 185 s, `hd_run.ps1 -Watch`; stop on hang, crash or missed mark (a rerun
  needs a new approval). Its points, accepted: two things changed since the viewing run (builder files, complete-pack
  path); only the opening is exercised, report it so; earlier non-AI frames (114 unlabelled, 1 late) were not located in
  the viewing run (run 1 put them before the first and after the last picture); require proof of the complete-pack path
  (no "only a few" switch, done.txt present), compare errors with the viewing run's log, movie must end inside the run.

### Game run on the full pack (2026-12-22, one launch, 185 s, no logging)
- PASS (opening): 8784 of 8903 presented frames from the AI video (98.66%); all opening segments 9032 of 9185 (98.33%).
  host_fps median 59.7 (mark 58). No error/fail lines. Cards and settings unchanged. Complete-pack path (test switch unset,
  no refusal line). Exit 0.
- Not covered by a mark: the Koei logo (sector 643688, now in the pack) drew 286 of 368 (79 not a known picture, 3 late);
  with it, all movie presents are 97.5%. Unmatched presents show the original. Where they fall is not known (needs a logged run).
- 3 audio underruns in three separate 5 s windows (guest_vps 58.9-59.0 in two of the logged ones); viewing run: 2, early.
  Cause not shown. 123 of the 124 movies are covered by the file check only, not played in game (plus the logo above).

Fable: approves ONE local commit (no push); HD Movies row stays hidden; message must not overclaim.

## 2026-12-23: shown and on by default (user: "Make the launcher and add the setting. Turn on by default")
HD Movies row back in the launcher (after Battle Textures), default on (settings.h), manifest setting and build step
added. Ini files that already say hd_movies = off keep off. The user's own copy set to on. Replaces the 2026-12-17 hide.
Fable: approves a second local commit (no push). Before release: confirm that default-on with no movies made plays the originals (seen in code only).
