---
id: 0031
title: next runs less steady than dev at 120 fps (116 -> 110)
type: bug
status: resolved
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
[measured: confirmed by the fixed build, see Regression check: 2 mode lines per run instead of 56-154, no 1%-low-30 windows]
Which inputs alternate [measured, user log play-1797180597]: only `DLAA 3840x2167` (382) and `Performance 1920x1080` (383), plus one
`DLAA 3840x2160` at start. The mode rule already keeps a mode while the input stays in its range, and Performance's range at a 2160p
output is 1920x1080 .. 3840x2160: once the 1120x632 rung is 3828x2160 every input the game produces (3840x2160, 3828x2160,
1920x1080) stays in it, so after the first DLAA -> Performance change there is no re-create for any rung pair.
Same root cause as issue 0022 (grass / background pulse at 120 fps + shadow_scale 4): this fix covers its re-create part.

## Fix
On feature/next-perf (upstream PR candidate: the bug is upstream 0.0.3's):
1. `compute_attachment_scale` (nvn_gpu_texture.cpp:857): `sc = scene * min(rung_top / w, rung_top * 9/16 / h)`, one uniform scale
   (keeps the rung's aspect, like before): 1120x632 -> 3828x2160 (1276x720 at scene 1, 1914x1080 at 1080p); the 16:9 rungs are
   unchanged. Commit 9c41a04.
2. `temporal_dlss.cpp`: the mode rule moved into `extras/dlss_mode.h` (`keep`, `pick`, `in_range`) as pure functions, same behaviour,
   so it is unit-tested without Streamline. No tolerance rule was added (proposed fix 2): with 1 no input passes the output.
   Commit 306b72f.
3. `tools/dev/agent-run.ps1`: hard links to the install's `upscalers\streamline\` in the sandbox, so DLSS runs in agent-run.
   Commit 0c45464. `third_party/fefw-recomp/MODIFICATIONS.md`: entry (56e980e).
Not done (issue 0022's fix 2): locking the 960x540 rung to the top size. [measured, rung texture creations in play-1797180597]
the 960x540 3D set is created by the same guest call sites as the other rungs (12 x 0x71006ee1ac, 6 x 0x71006ee0ec, 4 x 0x71006ede58,
2 x 0x71006ee60c, 2 x 0x7100716dd8, ...); three more 960x540 textures (0x7100701e78, 0x7100701ea8, 0x7100719c1c) are the 1080p
half-resolution path. Size and format alone cannot tell them apart; it needs the creating call site, game-specific and not this
issue's scope. With this fix a swing to that rung no longer re-creates DLSS or resets its history, but the input is still 1920x1080
while the game sits on it. Follow-up to file (not created here: issue ids collide across branches): "lock the 960x540 rung when it
belongs to the 3D set" (0022's fix 2), if 0022's Verify still shows a pulse.

## Regression check
- Unit (runtime, standalone build of the two groups: `nxrt_gfx_tests` crashes at start, issue 0015; script work/0031/ut.cmd in the
  worktree, links build\rt's libraries):
  - `gfx_nvn_texgpu.attachment_scale_ladder_lock`: every rung and half rung at 2160p / 1440p / 1080p native stays within the top
    rung's size on both sides; 1120x632 -> 3828x2160. Before (fix reverted): **FAIL**, 8 checks (`2167 == 2160`, `3840 == 3828`,
    halves over); `locked_scene_alignment_keeps_half_sizes_exact` FAIL (1280x722). After: **36 of 36 pass** in gfx_nvn_texgpu
    (upstream's `locked_scene_*` checks updated from 1280x722 to 1276x720 with the reason). Outputs: worktree
    work/0031/texgpu-before.txt, texgpu-after.txt.
  - `dlss_mode` (new, tests/gfx/test_dlss_mode.cpp): range, keep, pick, and a rung sequence (3840x2160 / 3828x2160 / 1920x1080 x 50)
    re-creates at most once; the old sequence (3840x2167 / 1920x1080) re-creates 99 times; the unheld memo (review 3), DLAA asked for never searches and the W line once per output (review 4). **10 of 10 pass** (first version 4 of 4: work/0031/dlss-after.txt).
- In game, DLSS on in the sandbox (Streamline linked by agent-run), 120 fps, install's nxrt.ini (render_quality native, 2160p output,
  shadow_scale 4), one run per variant; next = next @ bf09733 (the installed DLL), fixed = feature/next-perf @ 56e980e:
  - perf_rotate.tt (film-0027, Colony 9 `ma0101` loaded, presents 116/s): next `F:\Games\XB\work\sandbox\n31-base\runs\20261213-102548`:
    106 mode lines (52 x 3840x2167); the measured window 161-171 s: 113.7 fps, 1% low 81.9, worst 34.2 ms, 8 over 2x, 8 mode lines;
    warm-up window 112.9 / 62.0, 11 over. Fixed `...\n31-fixed\runs\20261213-103738`: **2 mode lines** (both at boot, DLAA ->
    Performance), measured window 116.0 fps, 1% low 95.0, worst 11.7 ms, 0 over; warm-up 115.5 / 81.8, 1 over. (Windows before the
    turns, 111-151 s: next 1% low ~30 with 14-18 mode lines each, fixed 103-107 with 0.)
  - m.tt (film-0027 stand + walk, run before the method change): next `n31-base\runs\20261213-095933` 56 mode lines, windows at
    1% low 29.5 with 22 mode lines; fixed `n31-fixed\runs\20261213-101109` 2 mode lines, worst window after the load 1% low 71.9.
  - Issue 0022's check (field-0022, its script field_0022.tt, -DebugMode): before = 0022's run G (same next DLL,
    `F:\Games\XB\work\sandbox\grass-flicker\runs\20261213-100258`, reused): 58 mode lines between the `0022: field steady` lines,
    18-24 over 2x per 10 s, 1% low ~30. Fixed `n31-fixed\runs\20261213-104121`: **0 mode lines** in the window, 0-1 over 2x per 10 s,
    116.0 fps, 1% low 105.5-107.0: **pass** by 0022's criteria.
  "Over 2x the median" (> 17.2 ms) is the hitch log's count; there is no per-window count of frames > 20 ms in the log.

## Diagnostics added
None in the game. Tooling: agent-run links Streamline into the sandbox (kept: promoted, documented in its help text).

## Verify steps
1. 120 fps, DLSS, render quality native; play 5 minutes in Colony 9 (walk, turn the camera, a fight).
2. The game holds ~116 fps without the frequent dips to ~110; the session log has only one or two `DLSS: mode` lines and no `3840x2167`.
3. Grass and distant backgrounds no longer pulse about once a second (issue 0022).

## History
- 2026-12-13 09:05: new
- 2026-12-13 09:06: status new -> triaged
- 2026-12-13 09:07: status triaged -> in-progress; branch  -> feature/next-perf
- 2026-12-13 09:35: investigated (xc1de-investigator): cause = upstream ladder lock's 1120x632 rung at 3840x2167 -> DLSS mode re-created ~2/s; fix proposed
- 2026-12-13 09:45: A/B stopped at 5 runs (run budget: 1 per variant); run counts recorded in Evidence
- 2026-12-13 10:44: status in-progress -> fix-ready
- 2026-12-13 10:50: xc1de-feature: ladder lock fix + DLSS mode rule tests + Streamline in agent-run; A/B with DLSS (perf_rotate, m.tt, field-0022): 56-154 -> 2 mode lines, 1% lows back to ~95-107; covers 0022 except the 960x540 rung lock (follow-up to file)
- 2026-12-13 11:00: xc1de-feature, review-fix leg (2 findings, `dlss_mode.h`, `temporal_dlss.cpp`, `test_dlss_mode.cpp`):
  1. `pick` returned DLAA for input within 1 % of the output, but DLAA's range is the output only, so 3828x2160 failed `in_range` every frame.
     Now DLAA only when asked for or `in_w >= out_w`; the temporal_dlss `upscale` gate is `render.width < out.width` (candidates exist for 3828).
     3828x2160 picks a mode whose range holds it (Quality here), no DLAA first. Test: `pick(... 3828 ...) == 0`; rung sequence from 3828 re-creates 0 times.
  2. L/M presets: new pure `lm_allowed(range, out_w)` (false when the mode's max width is within 1 % of the output). `options()` then leaves the
     default preset for Performance / Ultra Performance (no L/M where a native input can come without a mode change); the mode line says so once
     (`model preset default (L is not used where the mode's range reaches a native input)`). No per-frame test, so no re-create per swing.
     Test `preset_l_m_not_used_where_the_range_reaches_native_input`. Default/J/K unchanged.
  Proof: dlss_mode unit group 5 of 5 pass (work/0031 ut.cmd); check.ps1 ok; perf_rotate (film-0027, DLSS, 120 fps, install ini)
  `F:\Games\XB\work\sandbox\n31-fixed\runs\20261213-105247`: PASS, 2 mode lines (DLAA at boot -> Quality at the first 3828x2160 frame), 0 x 3840x2167,
  115.9 fps, 1% low 95.7, 0 over 2x. Previous fixed run had Performance as second mode; now Quality (nearest scale of the ranges holding 3828).
- 2026-12-13 11:30: xc1de-feature, review round 2 of 4e9de46:
  1. L/M rule kept; stated plainly: `[dlss] preset` text in config/key-docs.tsv + keys.tsv and the F1 menu hint (play_ui.cpp, zh + en) say L/M
     apply only to a mode whose input range stops short of the output (not used at 2160p output); the I-level mode line says so once per mode choice.
  2. `dlss_mode::widen(range, w, h)` (pure): when the picked range does not hold the input (DLAA's output-only range, nearest scale not holding it,
     no range known), temporal_dlss keeps the widened range, so the search (5 GetOptimalSettings + watchdog) runs once per size class, and logs
     "input ... is outside the range of mode ..." once at W (no longer hidden by same_out). Test `widen_keeps_an_input_no_range_holds`.
  Proof: dlss_mode unit group 6 of 6, build ok, check.ps1 ok. No game run: with a range that holds the input (default/K, Quality at 3828) the mode lines are unchanged.
- 2026-12-13 12:10: xc1de-feature, review round 3 of 4e9de46..c9f4987 (4 findings, all in the widening): widening removed (main session's decision).
  `dlss_mode::widen` -> one-entry `dlss_mode::Unheld` memo + `remember()`: after a search whose picked range does not hold the input and whose
  range was known (DLAA's output range, or a candidate with optimal settings: `pick >= 0`), remember {output, input, mode, real range}; the same
  exact size at the same output keeps that mode without a search (switching back to it if another search changed the mode meanwhile); any other
  size searches. No memo when no candidate was known (transient GetOptimalSettings failure: next frame searches again, as upstream). The W line
  "input ... outside the range of mode ...: kept while it repeats" is logged once per new memo entry. `range_` is always the mode's real range,
  so `lm_ok` (live preset path and mode choice) and the keep test never see a stretched range; `set_dlaa` clears the memo. Pick rule, upscale gate,
  `lm_allowed` and its doc text unchanged. Commit e6afe4a.
  Tests: `widen_keeps_an_input_no_range_holds` removed; new `unheld_input_is_memoed_for_the_same_size_only` (same size: 1 search in 20 frames, another
  size: a second search, two unheld sizes alternating: a search each, 0 re-creates, memo range is the real one), `unheld_input_not_memoed_when_no_range_is_known`
  (10 frames, 10 searches), `unheld_dlaa_input_is_memoed` (3840x2167 at 2160p: 1 search); `rung_changes_do_not_recreate` adds starts on 1920x1080 and
  the 3828x2160 / 1920x1080 alternation from either start (<= 1 re-create). Simulator `play()` follows temporal_dlss.cpp (keep / memo / pick / remember).
  Proof: dlss_mode unit group **8 of 8 pass** (work/0031/ut.cmd with tests\gfx\test_dlss_mode.cpp); build-dll ok; check.ps1 ok. perf_rotate
  (film-0027, DLSS, 120 fps) `F:\Games\XB\work\sandbox\n31-fixed\runs\20261213-110414`: PASS, errors 0, **2 mode lines** (DLAA at boot -> Quality at
  3828x2160), 0 x 3840x2167, no out-of-range W line; measured window 114.8 fps, 1% low 72.5, worst 16.6 ms, 0 over 2x. (agent-run's header says
  c9f4987: the DLL was built from the working tree just before the commit, same code as e6afe4a.)
- 2026-12-13 12:40: xc1de-feature, review round 4 of c9f4987..e6afe4a (1 finding: alternating unheld sizes searched and logged W on each change;
  realistic with DLAA asked for and the 3828/1920 swing). Commit 497f910:
  1. DLAA asked for: `dlss_mode::keep(same_out, range, w, h, dlaa)` keeps DLAA at the same output for any input: no candidate search, no
     slDLSSGetOptimalSettings, no WatchdogLongOp. `set_dlaa` toggling clears the memo and `last_out_`, so the next frame chooses afresh.
  2. The out-of-range W line: `dlss_mode::WarnOnce`, once per output size and DLAA request (was once per memo entry).
  3. The one-entry memo is unchanged for the non-DLAA case; a comment says alternating unheld sizes search on each change, as upstream, and do
     not occur at the game's rungs.
  Tests: new `dlaa_requested_never_searches` (DLAA + 3828/1920 x 50: 0 searches, 0 re-creates, 1 W line) and
  `out_of_range_line_once_per_output_and_dlaa_request`; the simulator counts only candidate searches and W lines (two unheld sizes alternating:
  1 W line). Proof: dlss_mode unit group **10 of 10 pass**; build-dll ok; check.ps1 ok. No game run (default/K path unchanged).
  Coordinator's repeat perf_rotate with the e6afe4a build: `F:\Games\XB\work\sandbox\n31-fixed\runs\20261213-110819`: PASS, 2 mode lines,
  0 x 3840x2167, measured windows 115.9 / 115.5 fps, 1% low 96.6 / 92.6, worst 12.3 / 13.3 ms, guestSvc 0.3-0.4 ms. The 72.5 1% low of
  20261213-110414 was CPU contention (guestSvc 1.2 ms there), not the code.
- 2026-12-13: user verified on the installed build next @ 70be97c (INSTALLED.txt): "Looks good" (120 fps steady, no grass/background pulse, F1 Advanced graphics). Resolved by the user.
- 2026-12-13 12:42: status fix-ready -> resolved
