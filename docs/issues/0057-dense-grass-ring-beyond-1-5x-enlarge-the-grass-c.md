---
id: 0057
title: Dense grass ring beyond 1.5x: enlarge the grass cell pool
type: feature
status: triaged
severity: S4
area: gfx
found_in: dev@477f590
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
User, 2026-12-14 evening: x8 grass does not reach the horizon; look into extending the dense ring past 1.5x on strong machines.
0037 finding 13: the game's grass cell pool (0x380000 bytes at X0 + 0x2000, first-fit free list at [X+0x120], nodes count*32+0x60)
is sized for the console's radius-50 ring; at radius 150 it ran dry in 39k of 75k samples and the far ring filled in only as cells
freed. The ring is therefore capped at 1.5x (radius 75).

## Repro
1.

## Expected / Actual
- Expected: a dense ring of 2x-3x (radius 100-150) that fills completely, with its frame cost measured.
- Actual: capped at 1.5x.

## Evidence
Read `docs/issues/0037-grass-distance-extends-only-the-sparse-far-tufts.md` (findings 10-13, the probe, `grass_probe`) and
`xc1de/src/features/gfx_ns2.cpp` section 3, `xc1de/src/features/fx_arena.{h,cpp}` (how 0037 enlarged the effect arena: the same
kind of reservation may work for the cell pool).

## Root cause
Console pool size (0037 finding 13).

## Fix
xc1de-investigator (Fable) first: where the pool is allocated and sized (who reads 0x380000 / the X0 layout), whether it can be
enlarged or chained a second block safely (the free list is doubly linked; nodes are referenced how?), what else lives in X0 after
it, GPU-side limits (instance buffers sized for the console ring?), and the frame cost per radius (CPU walk, GPU draws). Proposed
fix with file:line and a radius limit for 0056's key. Then xc1de-feature.

## Regression check
grass_probe: pool never empty at the new maximum over a walk + turn in Colony 9 and Gaur Plain; field_0037_boot / field_0032 pass.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-14 21:59: new
- 2026-12-14 (main session): filed from the user's wish; next: investigate (xc1de-investigator on Fable, tonight's grant).
- 2026-12-14 22:00: status new -> triaged
