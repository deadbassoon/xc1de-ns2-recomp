---
id: 0089
title: Vertex explosions at the Colony 9 Armu save after installing dev 16d31b8 (0073 merge), default settings
type: bug
status: in-progress
severity: S2
area: gfx
found_in: dev@16d31b8
branch: feature/regress-0089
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
User, 2026-12-16 ~21:05-21:09, right after installing dev @ 16d31b8 (the 0073 merge 16d31b8, RT diff vs the morning's
480e7f8: nvn_gpu_pool.cpp +353, nvn_replay.cpp, nvn_gpu.cpp, nvn_gpu_internal.h, nvn_snap_rules.h): at the 0087 save (fixture
`shadow-armu-c9`, Colony 9, Armu on the right) with default settings (log play-1797483951: mirror_capture on (auto), present_ahead 1,
shadow maps 4x then 1x via the debug menu) "I was getting vertex explosions here too... If I walked to the armu's side, it would
continuously glitch out." The same save on dev 480e7f8 this morning showed only the 0087 shadow problems, no explosions: a
suspected regression from the 0073 merge (its hardening commits 457843f / 517e266 / 006c03d touch code active with capture on:
compute_out_guard dirty bits, record_copies gpu_wr stamping, rebinds after a GPU write over a served snapshot).
Also the same evening (16d31b8): mirror_capture 0 + present_ahead 0 + mirror_gfx_storage_writeback 1 -> grass flickering black
already at the title screen and many artifacts in the Gaur Plain cutscene (play-1797483826, ma1401 title map).

## Repro
1. `agent-run.ps1 -Save shadow-armu-c9 -UserIni -Set hdr.mode=off ...` walking toward the Armu (the 0087 investigator's walk
   script, runs in work\sandbox\shadow-alias\runs\20261216-14*), installed DLL 16d31b8 vs a 480e7f8 build; shots every ~10 frames.

## Expected / Actual
- Expected: as on 480e7f8: no exploding vertices near the Armu.
- Actual: continuous vertex explosions when walking to the Armu's side.

## Evidence

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-16 21:16: new
- 2026-12-16 21:20: filed by the main session from the user's checklist report (step 3)
- 2026-12-16 21:17: status new -> in-progress; branch  -> feature/regress-0089
