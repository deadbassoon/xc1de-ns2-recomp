---
id: 0031
title: next runs less steady than dev at 120 fps (116 -> 110)
type: bug
status: in-progress
severity: S2
area: fps
found_in: next@bf09733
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
The user (2026-12-13) on next @ bf09733 (issue 0028's integration build): at 120 fps the game is less frame-stable than on dev builds, about 116 -> 110 fps.
Detail from the user (via the coordinator): next is **not steadily slower**: it dips to ~110 fps frequently from ~116 and recovers in between.
So the comparison is hitch counts, worst frames, 1% lows (the `hitch:` summary windows) and dip frequency, not only mean fps, and the
cause is likely periodic or event-driven (remakes, pool or arena work, config reads, probes), not a constant cost.

## Repro
1. Install next, [xc1de] fps = 120, display at 120 Hz, play in Colony 9.
2. Compare with a dev build (dev @ ad36ba5) in the same place.

## Expected / Actual
- Expected: next holds ~116 like dev (leg M measured dev at 114-116 at the 120 cap).
- Actual: ~110, less steady.

## Evidence
- User session log: F:\Games\XB\work\logs\play-1797180597.log.
- **The dips are ~33 ms frames, about two a second, in some scenes** [measured, user logs]: in play-1797180597 (next) the 10 s `hitch:`
  windows at t=80-140 s and 230-270 s read `mean 109-112 fps, 1% low 29.2-30.0 fps, worst 34.6-38.8 ms, 16-25 over 2x the median
  (8.6 ms)`; the windows around them read `116.0 fps, 1% low 104-108, worst 10-13 ms, 0 over`. The lost frames (~40 per 10 s) match
  ~19 frames of ~33 ms each, so the mean drop is entirely these spikes. The dip windows are the ones with a heavier render
  (`per frame: replay 4.3-5.7 ms, present 3.4-4.4` vs `replay 1.6, present 7.0` in the steady ones).
  33.3 ms = 4 vblanks at 120 Hz, or one 30 Hz game tick [guess: either].
- **Same pattern is rare on dev** [measured, user logs, 10 s windows with mean > 100 fps that have a 1% low < 35 fps]: next
  play-1797180597 (1080p borderless): 36 of 58. dev sessions: play-1797101050 (4K) 0 of 1457 (its heavy windows: replay 5.6-6.7 ms,
  1% low 69-79, worst 15-28 ms); play-1797095495 (1080p) 2 of 286; play-1797048259 (1080p) 7 of 278; older sessions 0-2.
  The window size (`boot: window ... auto display`) varies between sessions on both branches (1080p and 4K), so it is not the
  difference by itself.
- Not B1: the install's exe is unchanged (manifest ok after the install: still dev's -O2 native link). The change is in the DLL.
- **Each dip frame is a DLSS mode switch** [measured, play-1797180597]: `dlss: DLSS: mode ...` lines per 10 s window track the
  spikes one to one: 15-24 per window in every dip window (80-150 s, 240-280 s, 330-570 s; 17-25 frames "over 2x the median"),
  0-4 in the steady windows (20-80 s, 180-230 s). The lines alternate between two inputs every ~0.5 s:
  `mode DLAA, 3840x2167 -> 3840x2160 (input range 3840x2160 .. 3840x2160)` and
  `mode Performance, 1920x1080 -> 3840x2160 (input range 1920x1080 .. 3840x2160)`, each followed by a Streamline
  `slGetData DLSSContext 'getOptimalSettings'` warning (383 in the session). The dev sessions log 2 mode lines in the whole session
  (`DLAA 3840x2160`, then `Quality 3648x2052 (input range 1920x1080 .. 3840x2160)`, which holds every later input) and no 3840x2167.
- 3840x2167 is the ladder lock's size for the 1120x632 rung [read in code + arithmetic]: `compute_attachment_scale`
  (third_party/fefw-recomp/runtime/src/gfx/nvn/nvn_gpu_texture.cpp:857 on next, upstream 0.0.3 f814202:855) sets
  `sc = scene * rung_top / w` = 3 * 1280 / 1120 = 3.4286, so 632 lines -> 2166.9 -> 2167 (1216x684 and 1024x576 are exact 16:9 and
  give 3840x2160). The bottom rung 960x540 is not locked and is capped at `out` = 2 -> 1920x1080 (nvn_gpu_texture.cpp:864).
  Upstream's own test pins both sizes (runtime/tests/gfx/test_nvn_texgpu.cpp:1571 `1120x632 * sc == 3840`, :1573 `960x540 -> 2.0`).
  The rung textures exist in the session (`nvn.ui: texture 435 (1216x684 ...)` etc.); dev has no ladder lock at all.
- Why it costs a frame [read in code]: temporal_dlss.cpp:175-208 keeps the DLSS mode while the input stays in the mode's range, else
  picks a new one and calls `slDLSSSetOptions` (feature re-created, ~25 ms here). DLSS ranges end at the output size, so 3840x2167
  is in no mode's range (2167 > 2160): DLAA is chosen with the range 3840x2160..3840x2160; the next 1920x1080 frame leaves that range
  (-> Performance), and the next 3840x2167 frame leaves Performance's range again (-> DLAA). Every rung change between 1120x632 and
  960x540 is a re-create. Without the 7 extra lines, Performance's range (1920x1080..3840x2160) holds every size and the mode stays.
- Not reproducible with agent-run [measured]: the sandbox has no Streamline DLLs (`dlss: DLSS selected but ...\sandbox\n31-next\
  sl.interposer.dll is missing`), so no DLSS runs at all. A/B (film-0027 slot 3, m.tt stand + walk, 120 fps, presents reach
  116/s, display at 120 Hz): next `n31-next\runs\20261213-091152` stand / walk 116.0 / 116.0 fps, 1% low 99.3 / 97.3, worst 13.0 /
  11.7 ms; dev `n31-dev\runs\20261213-091523` 116.0 / 116.0, 1% low 100.1 / 96.0, worst 17.1 / 11.8 ms: equal.
  Repeats (started before the user's one-run budget, then stopped): next `091856` 116.0 / 116.0, 1% low 101.0 / 98.0, worst 15.7 / 13.0;
  next `092602` 116.0 / 116.0, 101.2 / 99.1, 13.6 / 12.9; dev `092229` 115.9 / 116.0, 96.0 / 93.1, 17.9 / 12.8. No run had a frame
  over 20 ms in the stand / walk phases. **Runs used: 5** (next 3, dev 2), 230 s each (45 s load + 30 s stand + 30 s walk); no
  bisect was needed (the cause shows in the user's log and the code). Script: scratchpad m.tt (leg M's), fixture film-0027. So the rest of
  next (D2/D3 config reads, fx arena, E5 rule 4, carried probes) costs nothing measurable here; the dips need DLSS.
- Candidates at filing [guess, superseded by the above]: E5 rule 4 (render_scale() stays 1.0001 once a shadow factor > 1 was seen: the support-buffer scale path stays on); the fx_arena fixed pool; D2/D3 config reads on hot paths (config_get_* with a lock where dev read a cached getenv); upstream 0.0.3's own runtime changes (ladder lock etc.); carried probes; E1 bind remap.
- Note: overnight agent-runs presented only 60/s (display), so no agent-run of next measured presented fps; check the display is at 120 Hz first.

## Root cause
Upstream 0.0.3's dynamic-resolution ladder lock scales the 1120x632 rung by width only
(`third_party/fefw-recomp/runtime/src/gfx/nvn/nvn_gpu_texture.cpp:857`: `sc = scene * rung_top / w`), so at render_quality native
on a 2160p output its targets are 3840x2167, 7 lines taller than the output. That input is outside every DLSS mode's range, so each
time the game's dynamic resolution moves between the 1120x632 rung and the 960x540 rung (1920x1080 input) the DLSS replay
(`runtime/src/gfx/extras/temporal_dlss.cpp:175-208`) re-creates the feature with another mode: one ~34 ms frame each, ~2 a second
in busy scenes (Colony 9), which takes 116 fps to ~111 with a 1% low of ~30 fps. dev has no ladder lock, so it never sees 2167.
[measured: log correlation; read in code: the size and the mode choice; not yet confirmed by a fixed build]


## Fix
Proposed (for xc1de-feature, on next; touches upstream code, so also an upstream PR candidate):
1. `compute_attachment_scale` (nvn_gpu_texture.cpp:857): lock a rung so neither side passes the top rung's scaled size:
   `sc = scene * std::min(float(rung_top) / w, (rung_top * 9.0f / 16.0f) / h)` (top 1280x720 / 640x360). 1120x632 -> 3828x2160;
   1216x684 and 1024x576 unchanged (3840x2160). Update upstream's test line (test_nvn_texgpu.cpp:1571) to `* 632 <= 2160` and
   `* 1120 >= 3820`, and add the half rung (560x316 -> <= 1080 lines).
2. Defensive, temporal_dlss.cpp:175: an input a few lines over the output (<= 1 %) counts as in range of the current mode (or is
   cropped to the output), so a rounding difference can never re-create DLSS per rung change. Optional if 1 is taken.

Original method (kept for reference): agent-run A/B at 120 fps (film-0027 slot 3 fixture, stand + walk script as leg M in docs/plans/upstream-realign.md), dev DLL vs next DLL, 3 runs each; if next is slower, bisect next's first-parent merges (705875b..1d26897, then the carry 8981421) with DLLs built at each, then within the culprit. Report the cause with file:line and a proposed fix.

## Regression check
- Unit (automatable, fails today): runtime test `attachment_scale_ladder_lock`: for every locked rung and its half at scene 3 /
  out 2 / 2160p, `round(h * sc) <= 2160` (`<= 1080` for halves) and `round(w * sc) <= 3840`. Today 1120x632 gives 2167.
- In game (manual; agent-run has no Streamline DLLs in the sandbox, a tooling follow-up could link `upscalers\streamline` into it):
  120 fps, DLSS, render_quality native, 2160p output, Colony 9 for 5 min: `dlss: DLSS: mode` at most a handful of lines, no
  `3840x2167`, and `hitch:` windows without the `1% low ~30 fps, ~20 over 2x the median` pattern. Today: 383 mode switches, 36 of 58
  windows at 1% low < 35.


## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1. 120 fps, DLSS, render quality native; play 5 minutes in Colony 9 (walk, a fight).
2. The game holds ~116 fps without the frequent dips to ~110; the session log has only a few `DLSS: mode` lines and no `3840x2167`.

## History
- 2026-12-13 09:05: new
- 2026-12-13 09:06: status new -> triaged
- 2026-12-13 09:07: status triaged -> in-progress; branch  -> feature/next-perf
- 2026-12-13 09:35: investigated (xc1de-investigator): cause = upstream ladder lock's 1120x632 rung at 3840x2167 -> DLSS mode re-created ~2/s; fix proposed
- 2026-12-13 09:45: A/B stopped at 5 runs (run budget: 1 per variant); run counts recorded in Evidence
