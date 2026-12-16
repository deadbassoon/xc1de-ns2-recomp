---
id: 0074
title: sched_apply: skip the four system calls when mask, ideal processor and priority are unchanged (0054 item 3)
type: feature
status: in-progress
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
- 2026-12-15 23:42: new
- 2026-12-15 23:42: status new -> triaged
- 2026-12-16 00:33: status triaged -> in-progress; branch  -> feature/sched-apply
