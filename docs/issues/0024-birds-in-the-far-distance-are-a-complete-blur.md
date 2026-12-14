---
id: 0024
title: Birds in the far distance are a complete blur
type: bug
status: triaged
severity: S3
area: gfx
found_in: dev @ 9fbcffa
branch: feature/far-birds
plan:
reports: []
soak:
---

<!--
type:     bug | feature | chore
status:   new | triaged | in-progress | fix-ready | verifying | resolved | wontfix | duplicate | cant-repro | reopened
severity: S1 crash, softlock or save risk | S2 wrong in normal play | S3 minor | S4 polish
area:     gfx | fps | ui | input | audio | media | load | launcher | setup | tooling | runtime
found_in: the commit in F:\Games\XB\INSTALLED.txt when it was seen
reports:  F:\Games\XB\work\reports\<stamp> folders (evidence stays there, never committed: it is game content)
soak:     intermittent issues only: how long without a recurrence before it can be resolved ("3 sessions", "2 h")
The lifecycle and the definition of done: docs/ISSUES.md.
-->

## Summary
Reported by the user 2026-12-11: birds in the far, far distance are basically a complete blur.

## Repro
1.

## Expected / Actual
- Expected: distant birds are small but readable silhouettes, as on the Switch 2.
- Actual: smeared blur.

## Evidence
User settings at report (F:\Games\XB\nxrt.ini): 120 fps, DLSS preset K, sharpness 0.65, render_quality native, draw_distance 4, grass_distance 4, ssr console, post_aa console.
### Investigation 2026-12-14 (xc1de-investigator, feature/far-birds)
- [measured] The session the report came from: `F:\Games\XB\work\logs\play-1797029619.log` (14:53-15:40, also in report
  `work\reports\20261211-1540-cutscene-crash`). Areas: title (ma0000) idle with the title demo fly-throughs (ma0201 506 s,
  ma1001 773 s, ma0401 1040 s, ma1601 1306 s), Colony 9 (ma0101) 2023-2674 s, then ma1401 (cutscene) and the crash.
  Upscaler DLSS (Streamline) throughout; the user's dev-panel shot of 15:23 (`shots_manual\dev_0001.png`) shows DLSS
  mode DLAA (100 %), transparent effects full. So the birds were seen in Colony 9 or in a title demo, at DLAA 4K.
- [read in code + measured] The motion-vector path is right. The game evaluates DLSS on a 1280x720 colour region
  (runtime-scaled x3 to 3840x2160) with `mv_scale 640 360` (= NDC -> pixels at 1280x720; log `network 2: first
  evaluation`); `api_dlss_replay.cpp:776` divides by the region's game width (1280), so Streamline gets UV = mv / 2
  (`temporal_dlss.cpp:233`, `mvecScale 1`). Measured on a camera turn (run 2 below, evals 11550 -> 11551, 112 patches
  block-matched at 3840x2160, sub-pixel): picture motion = (1910.5, 1077.0) x mv + (-1.44, -1.67) px, rms 0.2 px, i.e.
  mv x (W/2, H/2) as the code assumes; the constant is the jitter step (0.5, 0.555 game px x 3), so the vectors are
  unjittered, as the code assumes.
- [measured] In that session the DLSS input was not fixed at 4K: `DLSS: mode Quality, 3648x2052 -> 3840x2160 (input
  range 1920x1080 .. 3840x2160)` from 6 s on (the game's dynamic-resolution ladder was live then; held at the top rung
  since issue 0035). In Colony 9 the user flipped the upscaler to bilinear and back within 3 s (2103.6 s / 2106.9 s,
  `live menu switch`): probably a look at the birds; no screenshot or report from that moment.

Runs (`agent-run.ps1 -Build <main checkout>\build\rt` (dev 330f2b5: dev minus only the 0020 input.cpp cleanup, graphics
identical) `-Save field-0022 -DebugMode -UserIni -Wait 1800`; scripts in the session scratchpad, not committed). summary.json
`settings` off their defaults: from the install's ini `am.resolution / gfx.window 3840x2160`, `dlss.upscaler dlss`, `preset K`,
`sharpness 0.65`, `upscale.render_quality native`, `lock_render_size 1`, `auto_mip_bias 0`, `gfx.shadow_scale 4`,
`xc1de.ui_lerp 1`, `grass_distance 4`, `transparency_res full`, effects `console`, `nvn.mirror_capture / present_ahead /
snapshot_instances auto`, `early_fragment_tests early`; from agent-run `xc1de.fps 120`, `nvn.present_interval_hz 120`,
`system.language Japanese`, `debug.enabled 1`; launch.env as always; `-Set dlss.hot_file=<sandbox>\hot.txt` (switched by a
watcher on the script's `@log` lines), `dlss.dump_max`, `diag.watchdog_seconds=60` (runs 2-3). Place: the field-0022
AutoSave (Colony 9 exit bridge, game clock 12:47-13:53), camera pitched up to the sky (right stick y +1 for 150 frames)
and turned in 12 steps. OBS attached: pictures only, no timing.
- Run 1 `F:\Games\XB\work\sandbox\far-birds\runs\20261214-013134` FAIL (freeze): a DLSS dump pair at 3840x2160 encodes
  three PNGs on the render thread (`maybe_dump` -> `save_png_rgba`, `api_dlss_replay.cpp:575`), > 10 s, and the watchdog
  called it a freeze. Tooling note: dumps at 4K need `-Set diag.watchdog_seconds=60`.
- Run 2 `...\runs\20261214-013810` PASS. Birds (two hawk-like birds circling over the canyon, about 0.3 px/frame at
  1080p) in the still-camera DLSS shots d00-d17 (crop: x 230-530, y 150-330 of the 1920x1080 shots) and in the DLSS dump
  pair 14350/14351 (`dumps\`, birds at 4K about (848, 479) and (680, 518)).
- Run 3 `...\runs\20261214-014911` PASS: same place, phases dlss / bilinear / taau / dlss each switched before its shots
  (log `upscaler -> ... (hot)`); the birds had flown elsewhere, only one in shot e00 (DLSS, (1530, 419)). No A/B pair of
  the same bird across upscalers.
- [measured] The birds write no motion of their own: in dump 14351 (camera still) the motion vectors on the bird pixels
  are exactly 0, the same as the sky around them, while the birds move and flap between evaluations (bird 1 is a
  15-level dip in 14350, 27 in 14351). With a turning camera (pair 11550/11551, no bird in view) the sky has the camera's
  motion, so a bird drawn over it inherits the camera motion, not its own flight.
- [measured] DLSS (DLAA, preset K, still camera) keeps the birds as the game draws them: per bird box, input vs DLSS output
  (exposure-mapped dump PNGs): darkest dip 15/15, 14/15, 27/24, 15/13 levels; pixels > 8 levels darker 68/68, 51/45, 199/154,
  71/36. At native render the bilinear picture is the input itself, so here DLSS is at most slightly softer than
  bilinear, not a smear. The birds are faint in the game's own render: a thin sprite whose wings are 1-2 px wide at 4K
  and only 14-27 of 255 darker than the sky (soft edges already in `_in.png`).
- [guess] So the upscaler does not blur near/mid-distance birds at a still camera. Not measured: (a) birds far enough to
  be sub-pixel, where zero motion vectors plus flapping make DLSS average the poses into a smudge; (b) a moving camera
  (bird drawn over sky that carries camera motion: right for far birds); (c) the input below 4K, as in the report session
  (ladder live, input down to 1920x1080 = DLSS Performance), which halves an already 1-2 px wide wing; (d) the game's
  own depth of field / haze on far objects (same on the console).

Hypotheses (triage): 1) DLSS (temporal) with missing or wrong motion vectors for small fast objects (birds may be particles/instanced billboards without velocity) -> ghosting; try upscaler off / FSR via F6. 2) Drawn into a reduced-resolution transparency buffer (transparency_res); try full. 3) Game-side LOD/impostor at distance (compare with console footage, polish tier 4b).

## Root cause
Not found; narrowed (2026-12-14):
- Ruled out [measured]: wrong motion-vector scale or sign (camera motion matches the vectors to 0.2 px); DLSS smearing
  near/mid-distance birds at a still camera at DLAA (output keeps the input's bird contrast); transparency_res (the
  user had `full`, as the runs).
- Known [measured]: the birds have no motion vectors of their own (0 on a still camera). That is the game's (the same
  vectors go to the console's DLSS), so any temporal upscaler can only see them as noise to be averaged or rejected.
- Open: (a) sub-pixel far birds, (c) the input size the report session ran at (dynamic ladder live, before issue 0035),
  (d) the game's own far blur. Which one needs the scene the user saw.

## Fix
None proposed yet. **Needs info from the user** (one in-game check on current dev, which holds the top resolution rung
since issue 0035, so hypothesis (c) is already gone if it no longer happens):
1. Where were the birds: area (Colony 9 fields? a title-screen fly-through?), roughly where on screen, how far.
2. Go there, camera still, birds in view: F12 (DLSS), then F1 > Upscaler > Bilinear, F12 again within a second or two,
   back to DLSS; also one F12 while turning the camera slowly. Then dev panel > Report (gives the log with the switches).
3. Say whether it still looks like a blur on current dev and whether bilinear looks better.
If bilinear is clearly sharper on far birds: next step is a dump of that frame (debug mode, `[dlss] dump_every` from the
dev panel, `diag.watchdog_seconds 60`) and DLSS-side mitigations to try (preset, a reactive/transparency mask for the
bird pass, which the game does not supply: `mask none` in the first-evaluation log). If bilinear looks the same: the
game's own rendering (depth of field / haze / sprite), compare with Switch 2 footage (polish).

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
1. Distant birds visible as small silhouettes, no smear.

## History
- 2026-12-11 15:41: new
- 2026-12-14 01:27: status triaged -> in-progress; branch  -> feature/far-birds
- 2026-12-14 02:10: xc1de-investigator: 3 runs (field-0022, sky, dlss/bilinear/taau, DLSS dumps): motion vectors correct, birds have none of their own, DLSS keeps mid-distance birds as rendered; cause not found, needs the user's scene (Fix)
- 2026-12-14 01:57: status in-progress -> triaged
- 2026-12-14 (main session): findings merged into dev. Next: needs-info: the user's in-game check in the Fix section (where the birds were; F12 with DLSS, with Bilinear, while turning; a dev-panel Report).
