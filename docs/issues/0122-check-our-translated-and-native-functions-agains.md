---
id: 0122
title: Check our translated and native functions against the original ARM code in the Unicorn CPU emulator
type: feature
status: triaged
severity: S3
area: tooling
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
Most accuracy checks compare our code with our own translated code. Run the game's original ARM functions in the Unicorn CPU emulator on captured inputs and compare the results with the translated and the native version. Start with the pose blend and the grass functions, which have captured inputs already.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence
- The recompiler already checks single instructions against Unicorn (`third_party/fefw-recomp`), so the emulator is part of the toolchain.
- Inputs and memory come from the game: they stay in `work\`, never in git.
- What exists (read 2026-12-23, not run): `third_party/fefw-recomp/recomp/oracle/`: `difftest` (11,603 instruction shapes against Unicorn), `ka` (known answers), `e2e` (whole programs), `hooks`.
  None of it is in our test tiers (docs/TESTING.md).
- Checks that compare only with our own translated code: `native_blend_check`, `grass_cull_ab`, `grass_draw_ab`, `grass_place_ab`. An error of the translator itself passes all of them.

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
Design: capture (registers, touched memory) at a function's entry in a sandbox run; replay under Unicorn until the return; compare registers and written memory with both versions; report the first difference. Must fail when a native function is broken on purpose.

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
