---
id: 0123
title: Translator prototype: keep ARM registers in local variables and use faster vector code
type: feature
status: triaged
severity: S3
area: fps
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
Our lift keeps every ARM register in a memory structure. Longshot reports 56.5 to 61 fps in its heaviest scene from local register variables and faster vector code (their numbers, their game). Prototype it on a few hot functions, prove equality with 0122, measure, then decide.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence
- `-O3` and profile-guided builds gave nothing reliable (0079 and sibling projects), so the shape of the generated code is what is left.
- Speeds up every function on every device; matters most on 4 cores and the Steam Deck.
- Their sources: Longshot #1576 `deb08f36` (guest registers as local variables in the 77,725 functions a play session ran, plus vector rewrites: 56.5 -> 61.1 fps in its market, game work per
  frame 16.6 -> 14.3 ms, Ryzen 9 9900X) and #38 `02608169` (faster float code). HeyListen judged the translator to be the larger part of Longshot's gain in game code; that split is an inference.
- Longshot is GPL-3.0 like this project: ported code needs credit in the commit and in `MODIFICATIONS.md`.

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
