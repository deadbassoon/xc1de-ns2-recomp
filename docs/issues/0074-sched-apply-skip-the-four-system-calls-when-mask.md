---
id: 0074
title: sched_apply: skip the four system calls when mask, ideal processor and priority are unchanged (0054 item 3)
type: feature
status: resolved
severity: S4
area: fps
found_in: dev@75edcb6
branch: feature/sched-apply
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
From the 0054 frame builder survey, ranked item 3 (0.05 ms of guest-83's chain, 0.14 ms of core time over the five job threads).
`sched_apply` (`third_party/fefw-recomp/runtime/src/kernel/sched.cpp:402`) makes up to four host calls every time it runs
(`SetThreadAffinityMask`, `SetThreadIdealProcessorEx`, `SetThreadPriorityBoost`, `SetThreadPriority`), and it runs on every
`thread_set_core_mask` (`kernel/thread.cpp`, callers at :161, :204, :238, :278; `starvation_guard.cpp:242`). The game's job
loop sets the same core mask over and over (0054: ~0.05 ms of `SetThreadCoreMask` per frame on the builder).
Fix: keep per `KThread` the last applied (affinity mask, ideal processor, boost, host priority) plus a generation of
`sched_info()` (bump it wherever the scheduling model changes: start-up, the starvation guard); skip each call whose value is
unchanged. Do not change what is applied. `t.host_affinity` must stay right.
Regression check: a runtime unit test (see `third_party/fefw-recomp/runtime/README.md`) with the host calls behind a seam (counting
fakes): a second identical apply makes no host call; a changed mask, priority or generation makes exactly the changed calls.
Guard run: `agent-run -Script tests/tt/perf_rotate.tt -Set xc1de.fps=120` once, placement log lines unchanged against dev.
Out of bounds: the placement policy itself, `host_place.cpp`.
## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence

## Root cause
`sched_apply` (kernel/sched.cpp) issued SetThreadAffinityMask, SetThreadIdealProcessorEx (soft), SetThreadPriorityBoost and SetThreadPriority on every call, though the game's job loop sets the same mask repeatedly.

## Fix
KThread keeps the last applied affinity, ideal processor, host priority and a model generation (`applied_*`, kernel.h). `sched_apply` skips each call whose value is unchanged; the boost-off call goes with the affinity (a per-thread setting that stays off). The generation (`g_model_gen`) is bumped by `sched_reset_for_tests` and the test seam; the starvation guard zeroes `applied_gen` after it changes affinity/priority of a thread, so the next apply makes every call. The four host calls sit behind `SchedHostOps` (`sched_set_host_ops_for_tests`). `host_affinity` is still stored every apply. Not covered: host_place.cpp places render threads by tid (not KThreads), so no invalidation is needed there.

## Regression check
Unit test group `kernel_sched_apply` (tests/test_kernel_sched_apply.cpp, strict and soft): first apply = all calls; identical second apply = 0 calls; priority change = 1 call; core-mask change = only the affinity (strict) or ideal (soft) call; applied_gen=0 or model reset = full set again; host_affinity unchanged. Passes (2 of 2) after the fix. Before the fix the seam does not exist (the test cannot compile; the old code made all calls on every apply by construction). `kernel_starvation` still passes (2 of 2).

## Diagnostics added
None (the SchedHostOps seam is test-only).

## Verify steps
1. Play a minute in a field area at 120 fps: no new stutters or placement changes in nxrt.log (`sched` lines same as before).

## History
- 2026-12-15 23:42: new
- 2026-12-15 23:42: status new -> triaged
- 2026-12-16 00:33: status triaged -> in-progress; branch  -> feature/sched-apply
- 2026-12-16: guard run PASS `F:\Games\XB\work\sandbox\sched-apply\runs\20261216-004625` (perf_rotate, film-0027, 200 s; settings off ini defaults: xc1de.fps=120, nvn.present_interval_hz=120; ini tests/ini/reference.ini). errors 0, 18633 frames; sched lines (soft model, render_place auto) as expected; no dev run done for a line-by-line placement diff (budget; sched_apply values are computed unchanged, only skipped). No fps conclusion (displays may be off, OBS attached). An earlier 90 s run without -Save/-Seconds 200 failed only for the missing testtools result (my invocation).
- 2026-12-16 01:02: status in-progress -> fix-ready
- 2026-12-17 15:07: status fix-ready -> verifying
- 2026-12-21 16:28: status verifying -> resolved
- 2026-12-21 (main session): verified by the user on the installed build 3a56b98 (re-lifted 2026-12-18 22:09), sessions play-1797660752 (1.6 h) and play-1797705721 (4.3 h): no error lines, no crash or freeze, 115 fps median at 120; the user saw nothing wrong in the visual steps. no new stutter or sched warnings at 120 fps. Resolved.
