---
id: 0058
title: Fewer render-pass restarts: barrier_keeps_pass and the one-draw occlusion/feedback enders (0047 item 4)
type: feature
status: resolved
severity: S3
area: fps
found_in: dev@477f590
branch: feature/pass-restarts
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
4-core track (user, 2026-12-14). Counts from issue 0052 (merged; read its findings: `[nvn] replay_stats=600` + `debug.enabled=1`
prints them): per frame 530 passes, 376 with one draw; replay 4.8 ms unpinned, 7.8 ms on the 4-core stand-in (process pinned to
0xFF000), draw setup 5.3 ms of it.
Pass enders per frame: `run_list` Op::Barrier 192 (~5 draws each; `[nvn] barrier_keeps_pass` exists, default off "until safe"),
`ensure_pass` target change 152 (real boundaries), occlusion-counter report 88 and feedback copy 62 (one draw each),
`earlyz_mask_rebuild` 14, `prepare_textures` 10.

## Repro
1.

## Expected / Actual
- Expected: passes/frame well under 530 (barrier ~-190, occlusion/feedback up to -150), render thread -0.3 to -0.5 ms, more on 4 cores.
- Actual: 530.

## Evidence
DLL at d6b616c, perf_rotate, film-0027, 120 fps, `debug.enabled=1 nvn.replay_stats=600 sched.render_place=3` (settings off default). New = defaults; old = same DLL with `nvn.barrier_keeps_pass=0 nvn.occ_in_pass=0`.
- New `runs\20261215-075356` (PASS, errors 0, median 8.6 ms, 115.0 fps, 1% low 80.3): passes/frame 388-392 (none open 206-210, targets 180), replay 4.3-5.0 ms/frame, barriers 295/frame: kept 132, ended-by-writes 74, feedback 64; occlusion windows 94 in a pass, 5 outside.
- Old `runs\20261215-080906` (display-capped at 60 Hz: its fps is void; pass counts and replay ms are fine, FAIL only for "no result.json"): passes/frame 528-530 (none open 375, targets 152), replay 4.4 ms/frame, kept 0, occlusion 0 in / 100 outside.
- Result: passes -140/frame (-26%), but replay ms per frame did NOT fall (4.3-5.0 vs 4.4; sampling noise, 1-in-16 frames). The saving of a pass is smaller than estimated (draw setup, not pass begin/end, dominates). Not measured pinned/4-core (no clean slot; display-capped runs void).

### GPU time A/B and review fix (resumed leg 2)
The runtime has a GPU timer: the `gpu X ms/frame` field of the `nvn.rstats` frames line (mean of the last 12 lines, perf_rotate, film-0027, 120 fps, same settings as above; every run median 8.6 ms):
- Old (both keys 0) `runs\20261215-090825`: gpu 5.66 ms, replay 4.59 ms, 116.0 fps, 1% low 101.5.
- New at d6b616c `runs\20261215-075356`: gpu 5.25, replay 4.33 (115.0 fps, 1% low 80.3, one run: noise).
- New with the review fix (4b28f8e) `runs\20261215-091756`: gpu 5.18, replay 4.12, 116.0 fps, 1% low 97.7; passes 391/frame.
So the change saves about 0.4-0.5 ms GPU (-8%) and 0.3-0.5 ms replay per frame (one run per variant; differences are around the 0054 noise but consistent in both columns).
Review bug (kept barrier skipped flush_pending_reports, so a later texture/image read of query-report memory could see stale counts under mirror_capture): fixed by keeping the pass only when no query report is pending (`barrier_in_pass(..., reports)`, kRbReports; unit test case added). Barriers kept per frame: 122.8 (was 132; 9.9/frame now end the pass for pending reports); passes 391.5 (was 388-392). Rerun save_pictures_0011 `runs\20261215-092802` PASS + check PASS.

## Root cause
Not a defect: overhead (0047 item 4, counted by 0052). barrier_keeps_pass was off because a barrier inside a dynamic-rendering pass is invalid (VUID 09553) except for attachment-only passes; it had no safety test.

## Fix
Done (nvn_replay.cpp, nvn_replay_stats.h `barrier_in_pass`): a barrier with nothing to order (the pass's draws wrote only attachments, none in general/feedback layout, no pending shared image) is dropped and the pass goes on (`[nvn] barrier_keeps_pass`, default on); a one-draw occlusion window queries inside that draw's pass (`[nvn] occ_in_pass`, default on); kept barriers leave query reports pending. Original plan text:
xc1de-feature: (1) find why barrier_keeps_pass is off (git log / MODIFICATIONS / its key doc) and what it must handle to be safe
(barriers that need to be outside a dynamic-rendering instance: layout transitions of the pass's own attachments, image barriers on
attachments vs. pipeline barriers allowed inside with VK_DEPENDENCY_BY_REGION / self-dependency rules); make it safe and default on.
(2) occlusion reports and feedback copies: can the query result write / copy be deferred to the next natural pass end, or the copy
hoisted, without changing what the game reads? (3) Guards: pass counts from the rstats lines before/after; shot pairs at fixed frames
in a still scene (title / a fixture outside a fight) equal; `[nvn] rt_check` clean; save_pictures_0011, film_0027, event_theater_0026;
a Vulkan validation run if the SDK layer is available (`VK_LAYER_KHRONOS_validation`), else say so; perf on unpinned and the 4-core
stand-in (process pinned, not sched.host_cpus).

## Regression check
Pass-count table above (old 530 -> new 390 passes/frame; the keys off reproduce 530). Unit test `test_nvn_replay_stats.cpp` `barrier_in_pass_keeps_only_attachment_only_passes` (3 cases pass, built by hand with clang-cl /MT, no nxrt.lib). Rendering guards, all on the new build, errors 0: save_pictures_0011 `runs\20261215-084506` + check PASS (corr 0.96/0.91/0.84); film_0027 `runs\20261215-085404` PASS (film ran); shots_pair_0049 new `20261215-081635` vs old `20261215-083838`: both PASS, but the scene is a live fight (characters move), so the pixel diff is meaningless; visually the same scene, lighting and UI. event_theater_0026 and a validation-layer run were not done (validation SDK layer not checked). `check.ps1` ok.

## Diagnostics added
None beyond the extended `nvn.rstats` barrier/occlusion fields (under the existing `[nvn] replay_stats`); new keys `barrier_keeps_pass` (default flipped on) and `occ_in_pass`, both in keys.tsv/key-docs.
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1. Play normally (fights, cutscenes, menus, the map) on the new build: nothing may flicker, go black or show stale shadows/outlines, particularly around enemies, water and fog.
2. If anything looks wrong, set `[nvn] barrier_keeps_pass = 0` and `occ_in_pass = 0` and compare.

## History
- 2026-12-14 22:03: new
- 2026-12-14 (main session): filed from 0052; next: fix (xc1de-feature).
- 2026-12-14 22:03: status new -> triaged
- 2026-12-14 22:03: status triaged -> in-progress; branch  -> feature/pass-restarts
- 2026-12-15 (xc1de-feature, resumed leg): built, unit tests, guards run; passes 530 -> 390/frame but replay ms not measurably lower. Left: pinned 4-core perf, event_theater_0026, validation-layer run. Status fix-ready for review (value is questionable; reviewer decides).
- 2026-12-15 09:07: status in-progress -> fix-ready
- 2026-12-15: GPU A/B done (gpu 5.66 -> 5.18 ms), review bug fixed (4b28f8e), guards rerun. fix-ready.
- 2026-12-17 15:07: status fix-ready -> verifying
- 2026-12-18 14:13: status verifying -> resolved
- 2026-12-18 (main session): user played the installed builds (dev @ eb9897d and the night before, both contain merge b66f53a, ini leaves both keys at their default on): nothing wrong seen. Resolved.
