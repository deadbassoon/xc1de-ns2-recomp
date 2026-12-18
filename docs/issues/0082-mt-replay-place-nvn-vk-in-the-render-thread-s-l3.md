---
id: 0082
title: MT replay: place nvn-vk in the render thread's L3 domain (cross-CCD record traffic)
type: feature
status: verifying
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
`nvn-vk` was an unplaced host thread; Windows put it on any core, in the test machine's case often the other CCD than `nvn-render`, so the
~1 MB/frame record ring crossed the Infinity Fabric. `host_place.cpp`'s placer only handled `nvn-render` and returned once that was placed.

## Fix
`[sched] vk_place = auto | off | <hex mask>` (default auto; effective only with `[nvn] replay_backend = thread`). `host_place.cpp` placer
now also waits (up to 30 min, nvn-vk starts at the first thread-mode submission) for `nvn-vk` and calls `place_vk()`: `pick_vk_place()`
(`host_place_pick.h`, pure, unit-tested) = affinity the render thread's L3 domain (its current ideal processor, after `render_place`
ran) within the process affinity, not the render thread's own physical core, not an efficiency core; a core no console core uses when
there is one, else the processors of console cores' cores that console cores do not use (SMT siblings). Ideal processor = lowest of those. Logged
(`sched: vk_place = ...`). Key doc: `config/key-docs.tsv`, `keys.tsv`. `render_place` modes and the default `replay_backend` unchanged.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->
Unit: `vk_place_follows_the_render_thread_domain` in `third_party/fefw-recomp/runtime/tests/test_kernel_render_place.cpp` (7900X3D layout: render on
core 0 -> affinity 0xffc / ideal 3; render on CCD 1 -> inside 0xfff000 and off its own core; single core shares; nothing allowed -> 0). Before: the
function did not exist (nothing placed nvn-vk; the A/B below, run C, is the "before" measurement). After: `tools\ci\unit-tests.ps1`: 170/170 pass.
Run (A B A B + C; `-Save film-0027 -Script perf_rotate.tt -Seconds 230 -DebugMode`, reference ini, settings off default
`xc1de.fps=120` (-Set), `nvn.replay_stats=600`, `sched.place_log=1`, plus `nvn.replay_backend=thread` on B and C and `sched.vk_place=off` on C; no compiler
running at each start (clangd only); place checked: `ma0101` load at ~101 s, PERF_END reached; OBS may be attached: CPU side only), us/draw = front
replay ms/frame / draws/frame over the rstats windows inside PERF_MEASURE..PERF_END (4 windows each):
| run | variant | front ms/frame | us/draw | back end busy |
|---|---|---|---|---|
| `...072518` | A inline | 3.915 | 2.140 | |
| `...072837` | B thread, vk_place=auto | 2.878 | 1.576 | 1.24 ms |
| `...073200` | A inline | 3.869 | 2.225 | |
| `...073524` | B thread, vk_place=auto | 2.912 | 1.598 | 1.23 ms |
| `...073846` | C thread, vk_place=off | 3.840 | 2.092 | 2.26 ms |
A mean 2.18, B mean 1.59: **-0.59 us/draw, -1.0 ms front** (0081 had -0.08 unplaced; C here -0.09 vs A, i.e. no gain unplaced). Log of B: `sched: vk_place = auto:
nvn-vk (tid ..) ideal processor 14 -> 3, affinity ffc; render thread on processor 0 (L3 domain fff ...)`. All runs PASS, 0 errors.
Machine: the same 7900X3D-like. Runs under `F:\Games\XB\work\sandbox\vk-place\runs\2026121` (run folders `20261216-HHMMSS` as in the table).

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->
None new: `[sched] vk_place` is a user-facing setting (documented in key-docs); `sched.place_log` existing key used.

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1. Set `[nvn] replay_backend = thread` (default is inline) and `[sched] place_log = 1`, play 1-2 minutes: nxrt.log has `sched: vk_place = auto: nvn-vk ... affinity ...` in the render thread\'s L3 domain.
2. Compare front time (`replay_stats=600`, `backend thread:` line) against `sched.vk_place=off`: about 1 ms/frame lower with auto in the combat scene on a dual-CCD CPU.

## History
- 2026-12-16 06:24: new
- 2026-12-16 07:10: triaged (main session): S3 fps, next: fix (xc1de-feature); pointers added
- 2026-12-16 06:59: status triaged -> in-progress; branch  -> feature/vk-place
- 2026-12-16 07:45: fix-ready (xc1de-feature): vk_place implemented, unit test, A B A B + C runs in Regression check
- 2026-12-16 07:43: status in-progress -> fix-ready
- 2026-12-16 07:52: review (`/code-review medium`, main session): four findings, fixed in the commit after 553de71. (1) auto pinned nvn-vk on
  every machine: now only with more than one L3 domain and the render thread confined to one (single L3 such as the 4-core track: left
  to Windows); (2) `replay_backend = Thread` ran nvn-vk unplaced (case-sensitive compare): lowercased as rec_mode() does; (3) the
  fallback could use another nxrt process's reserved processors: excluded; (4) with the render thread left to Windows
  (`render_place = off`, or auto finding no core) nvn-vk was pinned to its ideal processor's CCD and could not follow it: now
  pick_vk_place takes the affinity place() applied and leaves nvn-vk to Windows when it is not confined. Unit test
  `kernel_render_place` 8/8 (cases added). Run `20261216-074740` (`nvn.replay_backend=Thread`, place_log): PASS, 0 errors; nvn-vk
  affinity ffc beside the render core (affinity 3), back end busy 1.29 ms/frame (the agent's B runs 1.23).
- 2026-12-17 15:07: status fix-ready -> verifying
- 2026-12-18 00:15 (main session): **thread mode through the cutscene, on dev @ 3fb1287 with the 0089 explosion fixes**
  (`-Save cutscene-glitch -Script cutscene_glitch_0073.tt -Seconds 190 -DebugMode -UserIni`; the user's ini, which since tonight has
  `native_blend`, `ww_hot_cold`, `vamm_run_reserve` on). A = inline (run dev 20261218-001533), B = `replay_backend=thread, rec_hash=600`
  (20261218-001804): both PASS, 0 errors; B's loopback compare **15753 submissions, 0 mismatches, 0 unsynced**; B's 73 shots (contact
  sheet) show the cutscene whole, no vertex explosions. Perf not comparable: B overlapped a cold DLL build and OBS/GSM were attached
  (B 1% low 34.1 vs A 71.7). The perf call for the default stays with the 4K A/B.
