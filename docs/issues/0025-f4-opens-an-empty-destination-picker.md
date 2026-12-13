---
id: 0025
title: F4 opens an empty destination picker
type: chore
status: triaged
severity: S4
area: xc1de
found_in: dev @ 9fbcffa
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
F4 (and ZL+R3) toggles the runtime's destination picker, but XC1 DE never registers picker callbacks (no set_picker call in xc1de/src), so it opens an empty window: a leftover from the fefw runtime. The user did not know what F4 does (2026-12-11).

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
Either remove the F4 / ZL+R3 binding in xc1de (features/debug_keys.cpp:106, features/input.cpp:576) or give it destinations (e.g. landmarks for testing, which would suit save-fixture setup in 0007). Ask the user; default proposal: remove.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
1. F4 does nothing (or opens a useful list, if that option is chosen).

## History
- 2026-12-11 15:41: new
