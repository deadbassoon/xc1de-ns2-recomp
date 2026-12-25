---
id: 0137
title: Glowing tendrils in ma2101: check which distance setting moves the point where they appear
type: bug
status: triaged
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
- Actual: no setting moves the glowing ones. Grass distance moves the white tendrils and the red-topped stalks around them.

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

Investigation, 2026-12-24 (measurement DLL 1c77eb0 + `kGrassDenseMax` = 4). Run `F:\Games\XB\work\sandbox\dense-grass-range\runs\20261224-185121`, a live session on the fixture (its FAIL is only the
time limit: the session was not ended by a script). Settings off their defaults: `grass_distance` 4 (ini, changed live), `grass_dense_max` 4, `grass_extra_mb` 96, `grass_probe` 1, `fps` 120, the rest `tests/ini/reference.ini`.

1. [measured] The glowing stalks are not grass. Leaving out one fragment shader at a time (`[nvn] skip_fs_file`): without the grass shader (`674c2f77`) the white tendrils and the red-topped stalks turn black and the
   glowing stalks stay; without `320d79d3` the glowing heads turn black, without `abe7a2ac` their stems.
2. [measured] Grass distance does not touch them. Traced frames from one place and direction: 28 full stalks + 60 far ones at x4, and 28 + 60 at x1. The grass drawn at the save went from 20313 instances to 2369.
3. [read, map data] They are prop 19 of `/seamwork/inst/out/00001.te`: 849 of them in `/seamwork/inst/pos/00000.et`, with two models: the full stalk up to 57 units (index counts 36 + 90 + 72) and one single triangle
   up to 228 (index count 3). Nothing past 228. The traced draws have exactly these index counts (90, 72, 3).
4. [measured] At the save 20 full and 69 far ones were drawn; by plain distance to the camera the table gives 16 and 79. So the game does not measure exactly from the camera, or hides some behind walls: not looked into.
5. [measured] The white tendrils are the dense ring (group 4, layer 4: radius 50 on the console, 200 at x4); the red-topped stalks come from the grass layers too.

## Root cause
Not a defect of the grass settings. The glowing stalks are map props with their own distance table (prop 19: 57 and 228 units), the same as on the console, and the port has no setting for it. What one sees
appear while walking is most likely the change from the single far triangle to the full stalk at about 57 units [guess: from the table, not filmed].

## Fix
Needs the user's decision: leave it as on the console, or let these props follow a setting.
If wanted (xc1de-feature): the `.te` prop table comes through the same chunk reader the grass uses (hooks `main+0x982c40` / `0x982de0`); issue 0032 had `scale_prop_lods` there and removed it because it changed nothing
visible in Colony 9. Scale only small ground props (last distance up to about 300), by Grass distance, at most x4. Read first what limits the number of props drawn: the grass showed that such limits have no check.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->
If the props get a setting: a traced frame on `glowing-tendrils` at x1 and x4, counting the instances of the draws with fs `320d79d3` (index count 90 = full, 3 = far). Today 28 / 60 at both; after, more full ones at x4.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-24 18:31: new
- 2026-12-24 18:48: status new -> in-progress; branch  -> feature/dense-grass-range
- 2026-12-24 (xc1de-investigator): the glowing stalks are map props with their own fixed distances (57 / 228), not grass; no setting moves them. Waits for the user: leave or add a setting. 0056 measured in the same runs.
- 2026-12-24 (main session): cause known, set aside until 0056 is done. Proposed to the user: let these props follow Grass distance up to 4x, after reading what limits their number; not decided yet.
- 2026-12-24 19:35: status in-progress -> triaged
