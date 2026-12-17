---
id: 0065
title: NEW-spin-then-sleep: poll ~100 us before sleeping in the job wait (4-core hand-over loss of issue 0053)
type: feature
status: triaged
severity: S4
area: fps
found_in: dev@c814db6
branch:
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
Issue 0053's job wait (`[xc1de] job_wait`) sleeps in the game's job polling until an event. On a 4-core stand-in (`ff000`) it lowers fps by 1.5 and the 1% low by 10-14 (two pairs of runs, 0053 Evidence leg 3): the hand-over from a sleeping main to the thread that posts the job costs latency the polling did not have. Try keeping the poll for the first ~100 us of a quiet stretch (spin-then-sleep) before `WaitOnAddress`, in `xc1de/src/features/main_spin.cpp` `wrap_yield`, and compare on `ff000` with `tests/tt/perf_rotate.tt`; if the loss goes the keys could become default-on for the 4-core track, otherwise they stay an opt-in CPU saver. Spawned from 0053 review round 1; branch feature/main-spin has the base.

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
- 2026-12-15 10:55: new
- 2026-12-15 23:42: status new -> triaged
- 2026-12-17: Issue review: decided together with 0053's trial; wontfix if job_wait holds on ff000. Needs a clean (OBS-off) run.
