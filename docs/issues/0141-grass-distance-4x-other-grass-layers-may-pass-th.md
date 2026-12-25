---
id: 0141
title: Grass distance 4x: other grass layers may pass the game's 65535 count on ma2601, ma2701, ma0601 (unproven)
type: bug
status: new
severity: S3
area: gfx
found_in: dev@360ca93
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
The game counts a grass layer's instances in 16 bits. Issue 0056 fixed what follows from a wrap for the dense ring only (`0x6aa520`). The other grass draws (`0x6a87e0`, `0x6a9240`, `0x6ac5c0`) still move the stream on by that
count, so a layer of theirs past 65535 would break the picture the same way (screen-filling triangles). Nobody has seen it; whether real maps get there is open.

## Repro
1.

## Expected / Actual
- Expected: whole grass at `[xc1de] grass_distance` 4 on every map.
- Actual: not known; no fixture in the maps concerned.

## Evidence
- [computed from the map files] Instances in a quarter-turn view if the whole ground carried the grass, limited by group radius and layer fade distance. At `grass_distance` 4: ma2601 layer 4 and ma2701 layer 3 230400
  (20736 at 1), ma0601 layer 0 176400 (78400 at 1), ma0000 layer 0 129600, ma0601 layer 4 97344. The same formula gives 78400 for the dense ring at 4 on Gaur Plain, where 82749 were measured.
- It is an upper limit: five layers pass 65535 at the console's own settings (ma0401 layers 4 and 5: 152100), and the console shows no fault there, so real ground carries far less.
- Since 0056 the log says so once per layer: `grass cull: layer N has more than 65535 instances in view`. On maps with a dense ring wider than 3x that line is expected for the dense layer (layer 0 or 4), which is handled.

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
1. Look for the log line in play logs and in runs on ma0601, ma2601 and ma2701 (saves needed).
2. If a layer of the other draws gets there: hold back its further instances in the host cull (missing far grass instead of a broken picture), or advance by the bucket sum as in `grass_draw.cpp`.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-24 21:27: new
