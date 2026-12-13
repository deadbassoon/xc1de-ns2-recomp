---
id: 0022
title: Distant backgrounds and grass flicker as if re-rendered constantly
type: bug
status: resolved
severity: S2
area: gfx
found_in: dev @ 9fbcffa
branch: feature/next-perf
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
Reported by the user 2026-12-11 on dev @ 9fbcffa: far-away backgrounds and grass look like they are re-rendered constantly, giving a flicker. Seen before this install ("still"), so not a regression of the 0001-0005 wave.

## Repro
Field, look at distant terrain/props and grass; most visible while still or panning slowly.

## Expected / Actual
- Expected: distant geometry is stable, like the Switch 2.
- Actual: shimmer/flicker on distant backgrounds and grass.

## Evidence
User settings at report (F:\Games\XB\nxrt.ini): 120 fps, DLSS preset K, sharpness 0.65, render_quality native, draw_distance 4, grass_distance 4, ssr console, post_aa console.
Hypotheses to separate with the dev panel A/B pin (F6), one at a time:
1. LOD swapping or dithered LOD fades at the scaled distances ([xc1de] draw_distance / lod_distance / grass_distance = 4, features/gfx_ns2.cpp section 5): try 1.
2. Temporal instability of DLSS on dithered fades / alpha-tested grass: try upscaler off (or FSR), and preset change.
3. 120 fps pacing vs the game's 30/60 Hz LOD or animation updates: try fps 60.
4. Depth precision at far range (z-fighting): check whether flicker is between two surfaces.
5. Pool mirror / texture re-upload of far LOD textures (nvn tex events): trace_tex_events in the region.

### Investigation 2026-12-13 (xc1de-investigator, feature/grass-flicker)
Method: save fixture `F:\Games\XB\work\fixtures\field-0022` (copy of the user's saves of 2026-12-13); a testtools script loads the
AutoSave (title > Load Game > UP UP > A > はい): Colony 9 exit bridge, road and grass fields to the far cliffs, party standing still.
Then frame-locked shots (`@shot` + wait 1 frame) and `fdiff.py` / `heat.py` (scratch scripts: mean |diff| per consecutive pair, per
region, and n vs n+2 to catch an A-B-A alternation; 16 px block series). Runs `F:\Games\XB\work\sandbox\grass-flicker[-up]\runs\<stamp>`.
Builds: next @ bf09733 (the installed DLL); upstream = detached worktree at pr/nvn-launch-defaults (origin/main 0.0.3 + the nvn launch
defaults), which has no map distances, fx arena or shadow_scale (so it is console values by construction) and runs at 60 fps.
- [measured] The sandbox has no Streamline unless `-Set upscale.dlss_dll=F:/Games/XB/upscalers/streamline`: runs A-C2 below used the
  built-in TAAU fallback (log: "DLSS selected but ...sl.interposer.dll is missing"), window 1920x1080.
- [measured] TAAU, 24 consecutive frames (0.2 s) at the AutoSave spot, no pulse in any configuration:
  - 20261213-094415 next, user settings (grass/draw x4, shadow 4, 120 fps): pair diff 0.11-0.20 (of 255), n+2 0.18-0.28, flat series;
  - 20261213-093841 next, console values (grass/draw x1, shadow 1): 0.14-0.47, rising slowly (party idle animation);
  - grass-flicker-up 20261213-094635 upstream (60 fps): 0.18-0.43, same shape.
  Heat map (max |diff| over the 23 pairs): sparse speckles on the far grass and tree edges only, no block that switches on/off.
- [measured] Same for the battle spot of slot 3 (A2 20261213-093622 next x4 vs C 20261213-093359 upstream): no alternation.
- [measured] TAAU periodic log of every run: "1 history resets" for the whole run (no reset pulse). In the x4 run the game's
  upscaler input was 1920x1080 at 76 s and 92 s (load / field start) and 3840x2160 otherwise; console-values run 3840x2160 throughout.
- [measured] With DLSS (Streamline) on, 48 consecutive frames + 60 frames 6 apart (3 s), same spot:
  - D 20261213-095208 next, user settings: far-region pair diff ~0.15-0.2 once settled; the first ~40 frames show a decaying
    whole-picture change (edges of the static bridge and posts too: the camera settling after the load, not grass);
  - E 20261213-095433 next, console values: 0.08-0.11; one 30-frame whole-picture change (camera nudge, same edge pattern);
  - F grass-flicker-up 20261213-095656 upstream: 0.08-0.10. No period-2/3/4 component in any far region (period.py).
  So no per-frame flicker of grass or far geometry is visible in still frames in any configuration (the user's window is also
  1920x1080: play-1797180597.log l.73, so the sandbox matches the output size).
- [measured] What does differ: a steady 2 Hz long frame. Hitch summaries in the field (10 s windows, "N over 2x the median"/worst):
  - D next, user settings + DLSS: 22/39.6, 18/34.6, 20/36.8, 20/34.9, 21/34.5 ms: ~2 frames a second take ~35 ms (4 refreshes at
    120 Hz), 1% low 29.9 fps;
  - the user's own session play-1797180597.log (next, same settings): the same signature for minutes on end in the field
    (e.g. 341-482 s: 18-23 over 2x every 10 s, worst 34.4-35.9 ms, 1% low 29.5 fps), with quieter stretches (150-231 s: 0-12);
  - E next, console values + DLSS: 13 during the area entry (60-70 s), then 0, 0, 0, 1;
  - A3 next, user settings, TAAU: 4, 1, 5, 3, 4 (irregular); B2 console values, TAAU: 2, 0, 0, 0, 1;
  - F / C2 upstream (60 fps): 0-1.
  A picture that holds for ~35 ms twice a second and then jumps is a pulse on everything that moves (grass sway, far shimmer under
  the upscaler's jitter), which fits "re-renders on a pulse" better than a per-frame flicker.
- [measured] One setting decides it (DLSS on, user settings otherwise, 30 s standing in the field):
  - G 20261213-100258 (as the user): 24, 19, 21, 20, 18, 20, 20 long frames per 10 s;
  - H 20261213-100541 shadow_scale = 1 (grass/draw x4 kept): 13 during the area entry, then 0 x6;
  - I 20261213-100825 grass/draw x1 (shadow_scale 4 kept): 26, 20, 20, 22, 21, 20, 20.
  So `[gfx] shadow_scale = 4` (GPU load), not the map distances.
- Lead from issue 0032 (grass cell pool runs empty -> group rebuilt next frame, 0x6a3538 -> 0x6a3b10) [measured, for this spot]:
  not this pulse. Runs A3 / D / G had `grass x4: 4 of 4 grid radius(es) ... raised` at the ma0101 load (log) and show no
  frame-to-frame alternation in the grass regions (period.py: no period-2/3/4 energy, pair diffs 0.1-0.25 of 255); the pulse
  goes with shadow_scale and stays with grass x1 (I). It may still happen on maps with larger radii (Gaur Plain 120/100 -> 300):
  the 0032 `grass_probe` would show it; not covered here.
- [measured] Frame CSV of G (`[nvn] frame_csv`, F:\Games\XB\work\sandbox\grass-flicker\frames_G.csv): after 75 s, 110 frames of
  ~30 ms, in pairs 7 frames (80 ms) apart, a pair every 0.83-0.99 s.
- [measured] Each long frame is a DLSS mode change. G's log, 75-135 s: 59 x `dlss: DLSS: mode DLAA, 3840x2167 -> 3840x2160` and
  59 x `dlss: DLSS: mode Performance, 1920x1080 -> 3840x2160`, alternating (75.305 DLAA, 75.386 Performance, 76.286 DLAA, 76.496
  Performance ...), the same times as the long-frame pairs. H: 8 + 8, all during the load. **The user's session
  play-1797180597.log: 383 x Performance 1920x1080 and 382 x DLAA 3840x2167.**
- [measured] P 20261213-103442 `[xc1de] dynamic_res = off` (lib_nx.ini red_Auto=off, logged as rewritten): the swing still runs
  for ~17 s after the area entry (63-80 s, 21 mode changes), then stops on `DLAA 3840x2167` (the 87.5 % rung, not the top one);
  0-2 long frames per 10 s for the rest of the run. A partial workaround, not the fix.
- [measured] Frame rate decides whether the game's dynamic resolution swings (DLSS, user settings, mode changes after 75 s /
  long frames per 10 s in the field):
  - N 20261213-102252 `[xc1de] fps = 60`: no mode change, 0 long frames;
  - L 20261213-101726 `[xc1de] fps_meter = 60` (load meter keeps the 60 fps budget): 41 + 41, 11-20 per 10 s (no help);
  - M 20261213-102009 `[upscale] pin_render_size = 1` (HANDOVER 95 experiment; logged nothing, did not engage): 44 + 44;
  - K 20261213-101443 (as the user, with `[prof] trace`): 52 + 52; the trace (65 s before its event array filled) has the same
    ~30 ms intervals about once a second already on the title screen (t 35-47 s), so it is not tied to this map.

## Root cause
At 120 fps with enough GPU load (here `[gfx] shadow_scale = 4`) the game's own dynamic resolution swings once a second between its
87.5 % rung (1120x632) and its lowest rung (960x540), and the runtime turns each swing into an upscaler input change that DLSS
answers with a mode change. Three parts:
1. [measured] The swing: 1 Hz, starts at the area entry, needs fps 120 (none at 60 with the same settings, run N), not driven by the
   load meter (`fps_meter = 60`, run L) or the nominal rate (`fps_nominal = 0`, run O 20261213-102858: 84 changes). What the game
   measures to step its ladder at 120 fps is not known [guess: GPU time against a budget that follows the frame rate].
2. [read in code] The ladder lock has a hole and an overshoot, third_party/fefw-recomp/runtime/src/gfx/nvn/nvn_gpu_texture.cpp:
   - `ladder_rung_top_width` (l.827) locks only 1216x684, 1120x632, 1024x576; 960x540 is left out because it is also the 1080p
     half-resolution path, and with `render_quality` set `compute_attachment_scale` caps it at the output scale (l.862). So the
     lowest rung is drawn at 1920x1080 instead of the top size: half the pixels for ~0.9 s of every second (soft far detail and
     grass, then sharp again) [measured: DLSS input 1920x1080 in every swing];
   - a locked rung is scaled by width (l.858: scene x 1280 / w), and 1120x632 is not 16:9: 632 x 3.4286 = 2167 rows, taller than
     the 3840x2160 output [measured: `DLAA, 3840x2167`]. Both lock paths are upstream code (origin/main has them).
3. [read in code + measured timing] third_party/fefw-recomp/runtime/src/gfx/extras/temporal_dlss.cpp:175-205 keeps a DLSS mode only
   while the input stays inside that mode's range. 1920x1080 is outside DLAA's (3840x2160 only) -> Performance; 3840x2167 is outside
   Performance's (1920x1080 .. 3840x2160) -> DLAA again. Every change calls slDLSSSetOptions: a ~30 ms frame (frame CSV: the long
   frames are exactly the mode-change times) and a new DLSS history that has to converge again.
Result, twice a second: a ~30 ms hold, a history reset and a resolution step of the whole 3D picture, most visible on the finest
detail (far terrain, grass): the "re-render on a pulse". The user's session shows it the whole time (383 + 382 mode changes).

Is it ours: the trigger is (fps 120 [ours] + shadow_scale 4 [ours, pr/gfx-shadow-scale]); upstream (pr/nvn-launch-defaults, 60 fps,
no shadow_scale) never swings in these runs, and neither does next at 60 fps or at 120 fps with console values on this spot (E: one
burst during the area entry only). The hole and the overshoot that make a swing visible are in the upstream runtime and would show
for any game state that makes the ladder move with DLSS on.

## Fix
Next action: xc1de-feature (runtime, small). Proposed, in this order:
1. `compute_attachment_scale`: a locked rung must never come out larger than the top rung: scale it to exactly the top size
   (1280x720 x scene, i.e. per axis: sx = scene x 1280 / w, sy = scene x 720 / h) instead of by width alone, so 1120x632 gives
   3840x2160, not 3840x2167. Unit test beside the existing ladder tests (all three rungs and their half-size companions -> exactly
   the top size at scene 2 and 3).
2. Lock the 960x540 rung when it is the 3D set: when the ladder lock is on and render_quality locks the 3D size, a 960x540 colour
   or depth target that belongs to the 3D set (it is the DRS rung 0.75 x 1280x720; the half-res companions are 480x270) should be
   drawn at the top size like the other rungs. The open question for the implementer is how to tell it from the 1080p half-res
   post path (l.825-826 comment): measure first, e.g. with the frame trace (F9) of a frame at the 960x540 rung (which targets of
   that size exist, which one the NVN DLSS evaluation reads as colour). If the two cannot be told apart, keep 1. and 3. only.
3. temporal_dlss.cpp: when the output is unchanged and the new input fits a mode already chosen before (or the widest range,
   Performance 1920x1080 .. 3840x2160 for this output), do not flip back to DLAA for a one-off input outside DLAA's single-size
   range: with 1. in place the 3840x2160 input fits Performance's range, so the mode stays and no slDLSSSetOptions / history
   reset happens per swing.
Workaround until then (user): `[gfx] shadow_scale = 2` or 1, or `[xc1de] dynamic_res = off` (partial: stops after ~17 s, on the
87.5 % rung). Not a fix: other heavy scenes at 120 fps can start the swing at any shadow scale.

Fixed on feature/next-perf with issue 0031 (same root cause, found on feature/grass-flicker 04f5b8c): the ladder lock no longer
makes 1120x632 3840x2167, so the rung swing at 120 fps + shadow_scale 4 no longer re-creates DLSS (no ~30 ms frame, no history
reset). Measured with this issue's check (field-0022): 58 -> 0 mode changes in the steady window, 18-24 -> 0-1 long frames per 10 s
(0031's Regression check). Not done: locking the 960x540 rung (fix 2): it is told apart from the 1080p half-res targets only by the
creating call site (0031 Fix); the input is still 1920x1080 while the game sits on that rung. Verify decides if that still shows.

## Regression check
- Unit test for fix 1 (rung sizes -> exactly the top size).
- agent-run (fixture `field-0022` = a copy of the user's saves of 2026-12-13 in F:\Games\XB\work\fixtures, never committed), script
  to add as tests/tt/field_0022.tt (the text used here; the AutoSave is the top entry of the load list):
  `@timeout 0`, `@sleep 40000`, `press A for 12` (title), `@sleep 6000`, `press A for 12` (Load Game), `@sleep 5000`,
  `press UP for 12`, `@sleep 800`, `press UP for 12`, `@sleep 800`, `press A for 12`, `@sleep 3000`, `press A for 12` (はい),
  `@sleep 45000`, `@shot field`, `@log 0022: field steady start`, `@sleep 30000`, `@log 0022: field steady end`, `@shot field_end`,
  `@sleep 2000`, `@pass` (issue 0034: never end on a shot).
  Run: `agent-run.ps1 -Save field-0022 -Script tests\tt\field_0022.tt -Seconds 200 -DebugMode -Set upscale.dlss_dll=F:/Games/XB/upscalers/streamline`
  (the install's nxrt.ini: fps 120, shadow_scale 4, DLSS K, render_quality native).
  Pass: no `dlss: DLSS: mode` line between the two `0022: field steady` lines, and the hitch summaries in that window have at most
  2 frames over 2x the median per 10 s. Before (next @ bf09733, run G 20261213-100258): 59 + 59 mode lines, 18-24 per 10 s.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->
None: no code changed. Existing keys used: `[nvn] frame_csv`, `[prof] trace` / `gpu_passes`, testtools `@shot`; frame diffs with
scratch scripts (not kept).

## Verify steps
1. Same spot as reported: distant backgrounds and grass are stable while standing still and panning.

## History
- 2026-12-11 15:41: new
- 2026-12-13: the user, on next @ bf09733: still present; must be understood before the upstream PRs are offered.
- 2026-12-13 09:07: status triaged -> in-progress; branch  -> feature/grass-flicker
- 2026-12-13 10:40: xc1de-investigator: root cause found (measured): at 120 fps + shadow_scale 4 the game's dynamic resolution swings
  1 Hz between the 87.5 % and 75 % rungs; the ladder lock leaves 960x540 unlocked and overshoots 1120x632 to 3840x2167, so DLSS
  flips Performance <-> DLAA each time (~30 ms frame + history reset + half-res picture). Not upstream at 60 fps; not the grass
  pool or map distances. Next: xc1de-feature, fix 1-3 above.
- 2026-12-13 10:44: status triaged -> fix-ready; branch  -> feature/next-perf
- 2026-12-13: user verified on the installed build next @ 70be97c (INSTALLED.txt): "Looks good" (120 fps steady, no grass/background pulse, F1 Advanced graphics). Resolved by the user.
- 2026-12-13 12:42: status fix-ready -> resolved
