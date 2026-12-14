---
id: 0049
title: Render thread: small replay fixes and push_uniforms / ubo_only_rebind by default (0047 items 2, 3)
type: feature
status: in-progress
severity: S3
area: fps
found_in: dev@55194a0
branch: feature/replay-small-fixes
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
From the 0047 survey (ranked list, items 2 and 3; read `docs/issues/0047-performance-survey-ranked-speed-ups-for-weaker-h.md` sections "Survey findings, leg 2", "Ranked list" and
"Diagnostics wanted"): cut the render thread's replay time, the chain that holds the frame at 120 fps and on weaker CPUs.

## Repro
1. `perf_rotate.tt`, fixture film-0027, reference ini, `xc1de.fps=120`, `nvn.replay_stats=600`: rstats `pass` ~0.50, `dyn` ~0.24,
   `sets` ~0.85 us/draw (0047 R2 / leg 2 numbers).

## Expected / Actual
- Expected: render thread -0.75 to -0.85 ms per frame in total.
- Actual: the costs in 0047.

## Evidence
0047 item 2: pass checkpoint tag built with snprintf/string/map per pass (`nvn_replay.cpp:1427`, `vk_device.cpp:1518`, 0.21 ms);
`fs_list_matches` memo of 8 colliding slots (`nvn_replay.cpp:4191`, 0.22 ms); a new/free in `run_list` (:7733, 0.13 ms).
Item 3: `[nvn] push_uniforms` + `ubo_only_rebind` exist (`nvn_pipeline.cpp:768-785`, `nvn_replay.cpp:5172`), -0.25 to -0.35 ms in 2 runs,
picture not compared yet.

## Root cause
Not a defect: measured overheads (0047).

## Fix
xc1de-feature: (a) the three item-2 fixes; (b) turn item 3's keys on by default for XC1DE NS2 only after a picture comparison:
`@shot` pairs on/off at fixed frames in several scenes (title, Colony 9 day field, a cutscene/film, a battle if a fixture has one)
are equal, and a Vulkan validation-layer run is clean; if any scene differs, leave the default off and report.
Guards (0047 table): rstats pass ~0.38 and dyn ~0.12 us/draw, sets <= 0.72; a unit test that the new `fs_list_matches` equals
the old over all list keys x shader hashes; a device-lost report still carries pass tags. Keep shots out of measured windows.

## Regression check
The unit test above (before: fails to build / differs; after: equal) plus the rstats numbers before/after in one table.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-14 14:18: new
- 2026-12-14 (main session): filed from 0047 at the user's request (items 2 + 3); next: fix (xc1de-feature, Sonnet).
- 2026-12-14 14:18: status new -> triaged
- 2026-12-14 14:19: status triaged -> in-progress; branch  -> feature/replay-small-fixes
