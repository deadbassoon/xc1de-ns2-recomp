---
id: 0025
title: F4 opens an empty destination picker
type: chore
status: verifying
severity: S4
area: xc1de
found_in: dev @ 9fbcffa
branch: feature/f4-picker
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
1. Press F4 (or ZL+R3 on a pad) in game: an empty "destination" window opens.

## Expected / Actual
- Expected: F4 does nothing (XC1 DE has no destinations to pick).
- Actual: an empty picker window; ZL+R3 is also swallowed from the game.

## Evidence

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->
`xc1de/src/features/debug_keys.cpp:104-107` (F4) and `xc1de/src/features/input.cpp:552-565` (ZL+R3 chord) call
`nxrt::play::toggle_picker()`, carried from the fefw runtime, but nothing in `xc1de/src` calls `set_picker`, so the
runtime's picker (`overlay.cpp` `toggle_picker`) opens with no callbacks: an empty window.

## Fix
Removed both hotkeys in xc1de (no runtime change); ZL+R3 now reaches the game instead of being masked.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->
Not automatable cheaply (the picker is an overlay window; a tt key press of F4 would need an overlay-state probe).
The build proves no other caller; entry: press F4 in game, nothing opens (Verify steps).

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
1. Press F4 in game: nothing opens.
2. On a pad, ZL+R3 does what the game does with it (no window).

## History
- 2026-12-11 15:41: new
- 2026-12-14 (main session): removed the F4 and ZL+R3 picker hotkeys (fix-ready).
- 2026-12-14 (main session): smoke F:/Games/XB/work/sandbox/f4-picker/runs/20261214-020035 PASS (0 errors); review low clean; merged into dev, verifying.
- 2026-12-14 02:01: status fix-ready -> verifying
