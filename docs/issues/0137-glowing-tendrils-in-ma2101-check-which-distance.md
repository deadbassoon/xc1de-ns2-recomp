---
id: 0137
title: Glowing tendrils in ma2101: check which distance setting moves the point where they appear
type: bug
status: in-progress
severity: S4
area: gfx
found_in: dev@7dcdf92
branch: feature/dense-grass-range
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
In Kyoshin tainai (`ma2101`) the small glowing tendrils on the ground appear at a distance, like grass. The user (2026-12-24) is not sure whether they follow the grass settings or a path of their own.

## Repro
1. Load the fixture `glowing-tendrils` (the user's save slot 3 of 2026-12-24 18:25).
2. Walk forward and watch where the tendrils appear; repeat with Grass distance at 1x and at 4x. Not 4x against 8x: see Evidence.

## Expected / Actual
- Expected: Grass distance moves the point where they appear, as it does for grass.
- Actual: not known yet which setting moves it, if any.

## Evidence
From the log and the map's files; no run (the user was playing).

- The user's log (play-1798135677, l.89692): in ma2101 at x4 the port raised everything the map's grass data has: 5 of 5 grid radii, 7 of 7 fade distances, 5 of 5 material fade ends, and the dense ring to radius 125.
- At 29809 s the user went from 4x to 8x there. That changed 4 material fade ends and nothing else (l.90304): radii and fade distances stop at x4 by design (0037, 0039). So 4x against 8x shows
  no change in where anything appears, whichever path the tendrils use.
- ma2101's grass data (`romfs/map/ma2101.wismda`, foliage chunk): groups of radius 60, 60, 80, 80 and one dense group (the hard-coded 50), for layers 0 to 4; layers 5 and 6 have no group.
- Its 5 texture sets: white tendrils with a fuzzy head, a stalk with a red top, ferns, flowers, grass blades. None is green or glowing. So the white tendrils and the red-topped stalks are in the grass data;
  the green glowing stalks in the save's picture were not found there and may be drawn another way.
- The map's props (`/seamwork/inst/out/*.te`: 1 + 32 models) have farthest distances of 142 to 2060, further than the grass radii above.

Runs: this worktree's `build\rt` holds a measurement DLL: dev's code with `kGrassDenseMax` = 4 instead of 2.5, not committed (the main session builds it; wait for `build\rt\xc1de_rt.dll`). Also measure for 0056
with it, in the same runs where possible: the most instances in a frame and in one dense list, stream and pool use, at `grass_dense_max` 2.5, 3 and 4 with `grass_distance = 4`, `[memory] grass_extra_mb = 96`,
`grass_probe = 1`, on `glowing-tendrils` and `gaur-plain` (0064's table and commands). The numbers go into 0056's Evidence. Nothing guards the 16-bit count: a run that comes near 65535 is itself the answer.
Another investigation (0136) shares the game lock: use `-Wait`.

To find out: with the fixture, the same camera at `grass_distance` 1 and 4. What changes is grass; if the glowing ones do not change, find their draw in a frame trace.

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
- 2026-12-24 18:31: new
- 2026-12-24 18:48: status new -> in-progress; branch  -> feature/dense-grass-range
