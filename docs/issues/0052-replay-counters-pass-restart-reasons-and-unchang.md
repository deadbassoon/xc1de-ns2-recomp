---
id: 0052
title: Replay counters: pass-restart reasons and unchanged-input set-cache hits (0047 diagnostics, before items 4 and 7)
type: chore
status: in-progress
severity: S3
area: fps
found_in: dev@55194a0
branch: feature/replay-counters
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
0047 "Diagnostics wanted" 1 and 3 (read `docs/issues/0047-performance-survey-ranked-speed-ups-for-weaker-h.md`): under `[nvn] replay_stats`, count render passes per frame with the
reason each one ends/restarts (target change, read-only depth, feedback loop, clear, barrier, ...), and set-cache hits whose inputs
did not change. These decide 0047 items 4 (pass restarts, up to -0.5 ms) and 7 (skip unchanged set rebuilds, ~-0.3 ms).
Part of the 4-core track (user, 2026-12-14: focus on 4-core CPUs, which also helps 120 fps; Steam Deck later, the user has one). Measure on the 4-core stand-in (4 pinned cores, also the non-V-cache CCD) as well as unpinned; 0047 "Survey findings, leg 2" has the method and scratch scripts.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence

## Root cause
Not a defect: diagnostics.

## Fix
xc1de-feature: counters only (no behaviour change), cheap enough to leave on with replay_stats; one rstats line per period.
Then a run (perf_rotate, film-0027, 120 fps) and the numbers in the issue, with a recommendation for items 4 and 7.

## Regression check
A unit test of the counting where possible; the rstats line present in a run log; perf unchanged with replay_stats off.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-14 14:38: new
- 2026-12-14 (main session): filed (4-core track); after 0049 and 0050 (same files: nvn_replay.cpp).
- 2026-12-14 14:38: status new -> triaged
- 2026-12-14 16:05: status triaged -> in-progress; branch  -> feature/replay-counters
