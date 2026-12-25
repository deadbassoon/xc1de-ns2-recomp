---
id: 0137
title: Glowing tendrils in ma2101: check which distance setting moves the point where they appear
type: bug
status: verifying
severity: S4
area: gfx
found_in: dev@7dcdf92
branch: feature/prop-distance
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

There are two distances, not one [read, measured]: the table in `inst/out/00001.te`, and a culling tree in `inst/pos/00000.et` whose nodes the game skips beyond (radius + farthest table distance). Raising one alone changes
nothing (nodes at 4x with the table at 1x: still 20 / 69 stalks, run 20261224-230553). That is probably also why 0032's scaler of the tables had no visible effect [guess].

## Fix
Needs the user's decision: leave it as on the console, or let these props follow a setting.
If wanted (xc1de-feature): the `.te` prop table comes through the same chunk reader the grass uses (hooks `main+0x982c40` / `0x982de0`); issue 0032 had `scale_prop_lods` there and removed it because it changed nothing
visible in Colony 9. Scale only small ground props (last distance up to about 300), by Grass distance, at most x4. Read first what limits the number of props drawn: the grass showed that such limits have no check.

**Decided by the user, 2026-12-24: the glowing stalks follow Grass distance.** Scope (main session):
1. Which props: an explicit list, not a rule by distance. A scan of all maps (`F:\Games\XB\work\props_scan_0137.py`, reads the game's files) finds 853 props with a last distance up to 300 in 30 maps, many of them single objects in towns: these
   stay as they are. The list starts with `ma2101`, `/seamwork/inst/out/00001.te`, prop 19 (distances 57 and 228, 849 placed). Look at `ma2501` `00002.te` prop 19 (57 / 114 / 171, 484 placed): add it only if it is the same plant
   (same model or textures). Report other candidates, do not add them.
2. Factor: `grass_distance`, 1 to 4 (as `kGrassSparseMax`); both distances scaled (57 -> 228, 228 -> 912 at 4x). An entry is written only when the table has the expected distances; else left alone with one log line.
3. How: the same chunk hooks as the grass (`gfx_ns2.cpp:1178`, header comment from `:1154`). The table's layout and a checked scaler are in the code removed by 08b1816 (`git show 08b1816 -- xc1de/src`, `scale_prop_lods`): u32 at 24 = table;
   there +4 / +8 = prop count / offset (8 bytes: first entry & 0xfffffff, count), +12 / +16 = distance count / offset (12 bytes each, f32 distance at +4). Entries can be shared by several props: if prop 19's are, say so and stop.
4. Live change if the table is read every frame from this buffer and its owner is known to be alive (the grass checks this with `foliage_owned`); else at the next area load. The F1 and launcher text of Grass distance must say what is true.
5. Read first what limits the number of props drawn and of model instances a frame (lists, arenas, 16-bit counts) and write it to `docs/re/`. The grass had three such limits without a check. At 4x up to 849 full stalks (3 draws each)
   can be in range against about 28 now. If a limit can be reached, lower the factor and say so.
6. Proof: the traced frame under Regression check at 1x and 4x; pictures at the save from one camera, 1x and 4x, each loaded with its value (cells and lists may only change when the camera moves: 0056's first live test was fooled by that);
   frame rate there at 1x and 4x with `perf_rotate.tt` or a short script (OBS is normally running: compare, do not quote alone). A virtual display that is not ours may be active (Apollo): then agent-run refuses a window; use
   `-DisplayMode 3840x2160@120` when it is free, else report the frame rate as not measured.
7. Out of bounds: other props, terrain and far scenery, `grass_dense`, the menu's list of values.

## Regression check
**What was built** (points 1 to 7 above): `xc1de/src/features/prop_distance.cpp` + `prop_distance_rules.h`, called from the chunk hook and the map's own update in `gfx_ns2.cpp`.
- One prop listed: ma2101 `00001.te` prop 19. Its two distance entries are used by no other prop. The Switch 2 add-on has its own copy of the map file and the game reads that one: the table chunk is 782336 bytes there and
  839680 in the base game; both are listed, with the same distances.
- ma2501 `00002.te` prop 19 is another object (radius 0.31, 0.56 high, 1 mesh; the stalk: 0.64, 1.34 high, 3 meshes): not added.
- Both the table and the 191 culling nodes that hold a stalk are written, at load and live. After a live change the stalks' "cross-fading" flags are cleared: without that 10 stalks too many stayed at 4x -> 1x while the camera
  stood still (runs 20261224-231014 and -231313: 30 / 79 instead of 20 / 69).
- Limits: `docs/re/props.md`. None is reached at 4x with all 849 in range, so the factor stays at 4.
- Candidates found by the scan of all maps, not added (many placed, last distance up to 300): ma0601 `00002.te` #53 (2745), #67 (1311), #56 (697); ma2501 `00002.te` #149 to #152 (584 to 677 each); ma0101 #85 (576);
  ma1101 #78, ma2601 #70, ma2701 #67 (456 each); ma0701 #110 (430), #69 (345), #44 (310). Not looked at in game: which of them are plants is open.

1. `tests/tt/prop_distance_0137.tt` + `prop_distance_0137_check.py`: stalks drawn (full / far) in traced frames at the save, one camera, loaded with a value and then changed live.

   | DLL | loaded with | loaded | live 4x | live 1x | check |
   |---|---|---|---|---|---|
   | dev 5831169 (before), run 20261224-232452 | 4x | 20 / 69 | 20 / 69 | 20 / 69 | FAIL |
   | this branch 8953391, run 20261224-231835 | 1x | 20 / 69 | 99 / 209 | 20 / 69 | PASS |
   | this branch 8953391, run 20261224-232133 | 4x | 99 / 209 | 99 / 209 | 20 / 69 | (both runs together) |

   Runs in `F:\Games\XB\work\sandbox\prop-distance\runs`. Settings off `reference.ini`: `grass_distance` 1 or 4 (saved, `-SetIni`), `fps` 120, `grass_probe` 1, `watchdog_seconds` 90, `trace_targets` 1; no window.
2. `xc1de/tests/prop_distance_rules_test.cpp` (ctest `xc1de_prop_distance_rules`): the table and node arithmetic, and every refusal (other distances, shared entries, other layout), on made-up chunks. Passes.

3. Pictures, 1x and 4x each loaded with its value (judged by eye, by the agent). **At the save the two look alike**, also when turning the camera (runs 20261224-231835 / -232133 `pd_loaded`, 20261224-233056 / -233406 `dr_*`): walls hide
   the extra stalks. Walking into the green passage (`tests/tt/prop_walk_0137.tt`, runs 20261224-233739 at 1x, -234034 at 4x) shows them: `pw_1` two more at the far tree, `pw_6` two more on the slope of the next hall, where 1x has at
   most a green dot.
4. Smoke, 60 s: PASS (run 20261224-232953, aed6a72; 1 error line, the Streamline one that dev's run has too). `tools\ci\check.ps1`: ok.

**Frame rate: not measured.** The runs with a window (`perf_rotate.tt`, 1x, 4x, and dev at 4x) were refused: a virtual display that is not ours was active (runs 20261224-232811, -232838, -232843 have no game). Only an indication, without
a window and standing still at the save, OBS running: 115 to 116 fps (the cap) at 1x, at 4x and with dev at 4x, about 7 ms of replay a frame in all three. To do when the display is free:
`agent-run.ps1 -Save glowing-tendrils -Script tests\tt\perf_rotate.tt -Seconds 240 -DisplayMode 3840x2160@120 -SetIni xc1de.grass_distance=4`, the same with 1, and with `-Build` of dev at 4.

## Diagnostics added
- `[xc1de] grass_probe` (existing debug key) also prints `model constants <blocks> of 768 blocks, <KiB> of 512`: kept, in the key docs.
- A log line for every prop chunk in the chunk hook (never committed): removed.

## Verify steps
1. Load the save in Kyoshin tainai (slot 3 of 2026-12-24) with Grass distance 4x and walk into the green passage ahead, to the hall behind it: the glowing stalks stand far away as whole stalks and no longer pop up some 50 units ahead.
   At the save itself nothing looks different (walls).
2. In the hall, switch Grass distance to 1x and back to 4x in F1 while standing still: the far stalks go and come back at once.
3. The launcher's text of Grass distance names the stalks only after a launcher rebuild (the F1 text comes with the DLL).

## History
- 2026-12-24 18:31: new
- 2026-12-24 18:48: status new -> in-progress; branch  -> feature/dense-grass-range
- 2026-12-24 (xc1de-investigator): the glowing stalks are map props with their own fixed distances (57 / 228), not grass; no setting moves them. Waits for the user: leave or add a setting. 0056 measured in the same runs.
- 2026-12-24 (main session): cause known, set aside until 0056 is done. Proposed to the user: let these props follow Grass distance up to 4x, after reading what limits their number; not decided yet.
- 2026-12-24 19:35: status in-progress -> triaged
- 2026-12-24 (main session): the user decided: they follow Grass distance. Scope under Fix. Next: xc1de-feature.
- 2026-12-24 22:51: status triaged -> in-progress; branch feature/dense-grass-range -> feature/prop-distance
- 2026-12-24 (xc1de-feature): implemented; check fails on dev and passes on the branch. Found on the way: the game reads the add-on's map files, not the base game's (first version did not recognise the table chunk), and the culling
  nodes limit the props besides the table. Frame rate with a window not measured (a foreign virtual display was active).
- 2026-12-24 23:44: status in-progress -> fix-ready
- 2026-12-24 (main session): reviewed; two findings, fixed in 9159d9d. (1) A record was dropped after 1200 updates without an owner, of whatever map: a live change could then stop reaching the stalks until the next area load. (2) Records of an
  unloaded area stayed and made the next change search every prop list for 1200 updates. Now a record is bound to its map object (searched for every 17th update while unbound), written by that map's updates only and dropped at its teardown; 8 at
  most. Test repeated with that DLL: PASS, 20 / 69 at 1x and 99 / 209 at 4x, loaded and live (runs 20261224-234849, -235149); bound within 0.2 s of the load. Not run: a teardown with records (no script leaves the area).
  Pictures of the hall behind the passage (-233739 at 1x, -234034 at 4x, `pw_6`): one patch of the far side has 4 stalks at 1x and 9 at 4x. Ready to merge; the frame rate with a window is still to be measured.
- 2026-12-24 23:58: status fix-ready -> verifying
- 2026-12-25 (main session): frame rate with a window measured: `glowing-tendrils`, `perf_rotate.tt`, virtual 3840x2160 @ 120 Hz, `grass_distance` 4, `grass_dense` 3, mean / 1% low of the last 10 s: with the change (dev b47119f) 108.9 / 77.1 and 108.4 / 77.7,
  without it (0da3c05) 108.9 / 78.6 and 108.9 / 78.1 (runs 20261225-003707, -004359, -004033, -004725 in `F:\Games\XB\work\sandbox\night\runs`): no cost measurable.
