---
id: 0093
title: Replay: zero-size vertex/storage/uniform binds and 0-index draws resolve to the rest of the pool (xc2 port)
type: bug
status: triaged
severity: S3
area: gfx
found_in: dev@76f238b
branch:
plan: docs/plans/upstream-scan-2026-12-17.md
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
From the upstream scan of 2026-12-17 (docs/plans/upstream-scan-2026-12-17.md, section A4). The user asked (2026-12-17) for each to be confirmed
first and implemented only where it benefits XC1DE.

xc2 `c15c1a8` + `5eaf2f6` (PR #221): a size-0 VB/SSBO bind keeps the dummy buffer, a size-0 UBO bind resolves 64 KiB, a
0-index draw reads nothing, `index_range_bytes()` gets a unit test. Ours passes size 0 to `resolve_read`, which `plan_bind`
turns into "the rest of the pool" (RT/src/gfx/nvn/nvn_bind_plan.h:61-80): nvn_replay.cpp:3350 (UBO), :5719 (VB, no size
check), :6513 (index range, count 0 unguarded).

Next action (confirm, then fix):
1. Confirm: count size-0 binds and 0-index draws per kind over a Colony 9 walk and the Gaur Plain cutscene (a debug counter
   or a `trace_vb_clobber`-style log line). The user logs show 0 `>64 MiB` escapes, so XC1DE never hits the escape case; the
   question is whether it copies/tracks extra bytes below the cap.
2. If any occur: port the three guards and the unit test (robustness; also removes their copy/track cost). If none occur:
   port anyway only if trivial and covered by a unit test (robustness for later content), else wontfix with the counts.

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
- 2026-12-17: filed from the upstream scan, triaged (confirm before implementing)
- 2026-12-17: Issue review: upstream-scan confirm leg (0093-0098, 0100): one investigator writes an implement / wontfix verdict per item. Same subsystem as 0073.
