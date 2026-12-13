---
id: 0032
title: Draw, LOD and grass distance options show no visible change
type: bug
status: in-progress
severity: S2
area: gfx
found_in: next@bf09733
branch: feature/map-distances-visible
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
The user (2026-12-13) on next @ bf09733: changing draw distance or grass distance shows no visible difference; reloading between areas in Colony 9 did not change the grass render distance.

## Repro
1. F1 Graphics (or nxrt.ini [xc1de] grass_distance / draw_distance), set 4.
2. Travel or load a save so the area loads again; compare grass and object range with 1.

## Expected / Actual
- Expected: grass and map objects drawn visibly further at x4.
- Actual: no difference seen.

## Evidence
- F:\Games\XB\work\logs\play-1797180597.log: the hooks are active and scale the data: l.3469-3488 chunk hook active, ma0000 `grass x2: 2 of 2 grid radius(es), 5 of 5 fade distance(s) raised`; l.4063-4066 at 81 s ma0101 props `draw x2, LOD x2`, grass x2. l.6982 at 548 s `grass_distance = 4: applies the next time an area loads`, and no area load follows before the exit at 595 s, so x4 was never applied in that session (the user's reload did not reload map data).
- So x2 was applied and still looked the same. Open: does raising the map data's grid radius / fade distances change what is drawn, or does another limit cap it (shader fade, a per-frame grass instance budget, LOD tables, the camera far plane)? Was it ever confirmed visually on dev (issues 0012 / 0026 checked crashes, not the look)?
- Code: xc1de/src/features/gfx_ns2.cpp (map distances, entry hooks main+0x982c40 / 0x982de0), fx_arena.cpp (grass arena gate).

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
next: investigate. Method: agent-run -Shots at a fixed spot with long sight lines (a fixture), grass/draw x1 vs x4 with a forced area load, image diff; if nothing changes, find what limits the drawn range (RenderDoc-free: log the values the renderer reads, the grass instance counts per frame). Report root cause with file:line, or that the data path cannot work, with a proposal (fix or drop the options).

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-13 09:05: new
- 2026-12-13 09:06: status new -> triaged
- 2026-12-13 09:07: status triaged -> in-progress; branch  -> feature/map-distances-visible
