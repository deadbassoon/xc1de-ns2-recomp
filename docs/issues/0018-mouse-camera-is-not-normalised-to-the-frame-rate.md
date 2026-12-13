---
id: 0018
title: Mouse camera is not normalised to the frame rate: the play frame clock never ticks
type: bug
status: new
severity: S3
area: input
found_in: dev@8f64d6b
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
Found while removing the XC2 leftovers (issue 0001), from the code, not yet felt in game. `LiveInput::live` scales the
mouse camera's stick by the measured frame period (issue #69: "above 30 fps the view turns faster"), taken from
`nxrt::play::frame_clock()`. That clock only moves on `frame_boundary_tick()`, which the XC2 port's `arm_frame_boundary`
(a hook on XC2's main, `StartOptions::external_frame_boundary`) called. It never ran on XC1 DE NS2, so the clock stays 0
and the scale falls back to 1.0 at every frame rate.

## Repro
1. Any run: the log never has the `input: frame clock: ...` lines that `LiveInput::live` writes 2 s and 10 s in
   (agent-run of dev@8f64d6b at 120 fps: 0 of them).
2. In game (to confirm): the same mouse movement at 30 / 60 / 120 fps turns the view by different amounts.

## Expected / Actual
- Expected: the mouse turns the view by the same amount at any frame rate.
- Actual (by the code): the normalisation is inactive; whether the game's own camera already compensates is not checked.

## Evidence
- `xc1de/src/xc1de_boot.cpp` `LiveInput::live`: `frame_clock()` and `frame_scale`.
- `RT/src/gfx/play/play.cpp` `frame_boundary_tick()`: no caller for this game.
- Fix direction: tick the frame clock from something XC1 DE NS2 has (the present path, or the frame-rate hook's period
  virtual `main+0x98ba00`), then check the turn rate at 30/60/120.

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
- 2026-12-11 11:19: new
