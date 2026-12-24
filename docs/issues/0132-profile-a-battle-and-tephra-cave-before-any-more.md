---
id: 0132
title: Profile a battle and Tephra Cave before any more native rewrites
type: chore
status: triaged
severity: S3
area: fps
found_in: dev@7dcdf92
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
The profile of 2026-12-18 (0106) covers a town, a field and a cutscene. A battle and Tephra Cave were never profiled. Do both before choosing more functions to rewrite: on
this PC nothing measured so far justifies one.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence
- 0106 at 120 fps, 4K DLSS: about 2.5 ms spare per frame; in town no game function outside the job-wait loop costs over 0.37 ms. What is still visible comes in bursts
  (camera cuts, texture uploads, entering an area), not from single functions.
- Saves: the user makes one in Tephra Cave (0038 also needs it: its fixture loads Colony 9). The game cannot save in a battle: start one from a field save.

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
1. Tephra Cave: `fixture.ps1` from the user's save, then the 0106 method on one route.
2. Battle: a script that walks from a field fixture (`gaur-plain`, `field-0022`) into an enemy and waits for the battle by state, not by time; check with a screenshot that it started.
3. Rank by milliseconds per frame, and once more on 4 cores (process affinity set after the start, as in 0053): the weaker machines decide.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-24 10:18: new
- 2026-12-24 10:23: status new -> triaged
