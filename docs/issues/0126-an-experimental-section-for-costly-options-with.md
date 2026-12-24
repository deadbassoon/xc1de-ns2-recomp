---
id: 0126
title: An Experimental section for costly options, with a guard after a crash
type: feature
status: triaged
severity: S4
area: launcher
found_in: dev@3a56b98
branch:
plan: docs/plans/program-2026-12.md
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
Costly or risky options (grass at 6x and 8x, the threaded renderer, later ray tracing) go into one Experimental section of the F1 menu and the launcher: off by default, each with its cost. After a crash the next start turns the option changed last off and says so.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence
- 6x / 8x grass is in the normal list today (0039).
- Speed-ups that change nothing visible do not belong here: on by default with an off switch for one release (0113).
- Agreed 2026-12-23: 6x / 8x grass, the threaded renderer, later ray tracing; each shows what it costs. The option changed last is the one a crash switches off, and the start says so.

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
- 2026-12-23 12:30: new
- 2026-12-23 12:31: status new -> triaged
