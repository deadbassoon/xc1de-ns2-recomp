---
id: 0082
title: MT replay: place nvn-vk in the render thread's L3 domain (cross-CCD record traffic)
type: feature
status: in-progress
severity: S3
area: fps
found_in: dev@75edcb6
branch: feature/vk-place
plan: docs/plans/mt-replay.md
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
Found in issue 0081 (MT replay A2, `[nvn] replay_backend = thread`). The back-end thread `nvn-vk` is a plain host thread: Windows places it
anywhere. The front writes ~16k records (~1 MB) a frame into a small recycled chunk ring that the back end reads, so every cache line moves
between the two cores; across the two CCDs of the test machine (7900X3D-like: processors 0-11 and 12-23, `fff000` = one CCD) that is an
Infinity Fabric transfer per line. Evidence (0081, perf_rotate, same DLL, 138 syncs/frame then): unpinned, thread vs inline +0.06..+0.20 us/draw
(worse); with the process on one CCD (`sched.host_cpus=ff000` + process affinity) -0.44 us/draw (front 5.34 -> 4.48 ms/frame). Hypothesis: the
encode cost is dominated by cross-CCD line transfers when nvn-vk runs on the other CCD than nvn-render.
Confirmed further with 0081's final DLL (23.5 syncs/frame): unpinned -0.08 us/draw (-0.15 ms front, back end busy 2.2 ms); `fff000` -0.62
us/draw (-1.13 ms front, back end 1.5 ms); `ff000` -0.61 (-1.14 ms). Runs in 0081's Regression check items 5-7.
Proposed: `host_place.cpp`'s placer also places `nvn-vk` (key, e.g. `[sched] vk_place = auto | off | <mask>`): affinity = the L3 domain of the
render thread's core (minus the console cores' physical cores when there is room), ideal = a free core there; log it. Measure A B A B unpinned
(inline vs thread) with `[sched] place_log = 1` to confirm where nvn-vk runs before and after. Part of A5's policy (plan docs/plans/mt-replay.md).

## Pointers (triage, main session)
- Placer: `RT/src/kernel/host_place.cpp:145` `place()` (render thread only, `[sched] render_place`), `:201` `placer()`: polls the
  registry every 2 s and **exits once nvn-render is placed** (~2-4 s after the first NVN device). nvn-vk starts lazily at the first
  thread-mode `Rec::reset` (`RT/src/gfx/nvn/nvn_rec.cpp` `backend()`), so the placer can miss it: the back end placing itself from
  `Backend::run()` (it knows when it starts) against the render thread's current affinity / ideal processor is likely simpler. Pick helpers:
  `host_place_pick.h` (`pick_render_core`, L3 domains: `l3_domains()` at `host_place.cpp:60`).
- Measuring: 0081's Regression check items 5-7 (perf_rotate, `-Save film-0027`, A B A B, `nvn.replay_stats=600`: `backend thread:` rstats
  line). OBS/GameSentenceMiner may be attached: use the CPU-side numbers (us/draw, front ms/frame), not fps.
- Out of bounds: the default `[nvn] replay_backend` stays `inline`; `render_place`'s existing modes keep their behaviour; the guest
  scheduler (`sched.cpp`).

## Repro
1. perf_rotate with `nvn.replay_backend=thread, sched.place_log=1`: where nvn-vk runs vs nvn-render (CCD).

## Expected / Actual
- Expected:
- Actual:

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
- 2026-12-16 06:24: new
- 2026-12-16 07:10: triaged (main session): S3 fps, next: fix (xc1de-feature); pointers added
- 2026-12-16 06:59: status triaged -> in-progress; branch  -> feature/vk-place
