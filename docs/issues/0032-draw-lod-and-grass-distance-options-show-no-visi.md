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

### Investigation 2026-12-13 (xc1de-investigator, next @ bf09733 DLL, fixture film-0027)
Runs (all `agent-run -Save film-0027 -DebugMode`, script = title > Load Game > UP > slot 2 (Colony 9 outskirts, chapter 3, 13:01) > shot 45 s after the load; the camera does not move, so the frames are comparable):
- x1: `F:\Games\XB\work\sandbox\map-distances-visible\runs\20261213-094117` (draw/LOD/grass 1)
- x4: `...\runs\20261213-094916` (draw 4, LOD auto, grass 4; log: ma0101 `grass x4: 4 of 4 grid radius(es), 8 of 8 fade distance(s) raised`, props 34+29+152 distances scaled)
- x2: `...\runs\20261213-103158` (draw 2, grass 2; this shot came out 3840x2160 because the install's nxrt.ini changed between runs: compared after downscaling to 1080p)
- Side by side crop of the mid field: `...\runs\20261213-094916\mid_x1_vs_x4.png` (top x1, bottom x4).

Findings:
1. [measured] Grass distance works. At x4 grass tufts are placed out to the shoreline; at x1 the far field past ~y 600 is bare ground texture. Edge density (mean |dx|, x 560-1580) per 40-px band: y 560: x1 2.37, x2 2.59, x4 4.35; y 600: x1 5.75, x2 6.75, x4 7.23. Rows below 640 (near grass) are unchanged (differences there are wind and character animation). So the change is real but confined to a band of small, sparse tufts in the middle distance; the dense near carpet does not visibly grow. At x2 (what the user had applied) the change is small: easy to miss without an x1 frame of the same spot to compare against.
2. [measured] Draw / LOD distance x4 changes nothing visible in this view: every pixel above y 520 (cliffs, the Colony 9 structure, the trees on the cliffs) is identical between x1 and x4 (only the minimap differs).
3. [measured] Why, from the data (`work/gfx/maps_survey.py` layouts over `F:\Games\XB\nup_dump\romfs\map\ma0101.wismda`): Colony 9 has 3 prop chunks; the far distance of each prop is 6060..90060 in 00000.te (15 props) and 2060..5060 in 00001.te (12 props), so they are never reached in view and scaling them changes nothing; only 00002.te (91 props, min 34, median 228, max 1560) has distances a camera meets, and those are small props (town clutter). Most of what is seen far away is the map's terrain/model (MapModel, MapLowModel, MapChildModel cull_distance), which the hook does not touch (work/gfx/FINDINGS.md "Not covered"). All maps (props with far distance <300 / 300-2000 / >=2000): ma0101 50/41/27, ma0301 (Gaur Plain) 1/28/28, ma0401 57/68/39, ma0501 14/62/19, ma0601 39/66/22, ma1001 2/15/62, ma1401 16/100/24, ma1901 0/0/38, ma2001 0/0/36, ma2501 0/0/66. So draw_distance can only show on the maps with many 300-2000 props, and then on individual props popping in, not on the skyline.
4. [read in code] The grass grid radii are read every frame straight from the decompressed chunk: fn 0x6a0a80 / 0x69e940 store `[grid+8] = T + G[4]` (a pointer into the chunk buffer, no copy), and fn 0x69fc60 reads the radius at 0x69fdf0 (`ldr s8, [rec, #8]`) for each group each frame. So rewriting the radii in that buffer later would take effect without an area load (the hook would need to keep the buffer address; a group only rebuilds its cells when the camera moves into a new cell, 0x6a30c4..0x6a30e8, or after the pool reset below).
5. [read in code] Cell memory for grass comes from a free-block pool of the grass manager (`[[grp+0x168]+0x120]`, allocator fns 0x6a0a00 / 0x6a1040). When it is empty (0x6a3538 / 0x6a3550 `cbz x1, 0x6a3b10`) the group's last camera cell is set to -10000 (0x6a3b14..0x6a3b24, 0xc61c4000) and the function returns 0: the group is rebuilt from scratch the next frame. Raising radii grows the cells needed with (r/cell)^2, so if the pool is fixed-size, larger grass_distance values could hit this every frame: grass appearing and disappearing. [guess] This is a candidate mechanism for issue 0022 (grass flicker; the user had grass_distance 4 when reporting it). Not measured: needs the probe in Fix step 3. Hand to the 0022 investigator.
6. [measured, tooling] A testtools script whose last step is `@shot` ends in a watchdog FREEZE: `tt::end_run` runs on the render thread and calls `wait_screenshot_writes()` (RT/src/gfx/vk_renderer.cpp:99, up to 15 s) for a shot that is only captured on the next presented frame, which that wait blocks (freeze report in runs 20261213-094117/094916: `wait_screenshot_writes <- tt::end_run <- present_on_render_thread`). The last shot is lost and the verdict is FAIL. Workaround: a `@sleep` after the last `@shot` (run 20261213-103158: PASS). Worth its own tooling issue.

## Root cause
Not a broken hook: the data path works, the options promise more than they can show.
- grass_distance: works [measured, finding 1], but only moves the edge of the sparse far tufts; at x2 in Colony 9 (radii 10/30/30/30 -> 20/60/60/60) the change is small. The user's x4 never took effect (no area load after the change; moving between Colony 9 districts does not reload map data), and there was no x1 frame to compare the x2 one with.
- draw_distance / lod_distance: scale only the per-prop LOD tables of `/seamwork/inst/out/*.te` (gfx_ns2.cpp:1127 `scale_prop_lods`). In Colony 9 those props either already reach 2000-90000 units or are small clutter, and the far scenery is terrain / map models the hook does not touch [measured, findings 2-3]. So on most maps the option has no visible effect.

## Fix
Proposal for xc1de-feature. DECISION (the user, 2026-12-13): options that do not visibly apply are dropped, per this
investigation: draw_distance and lod_distance are removed (code, keys, F1, launcher); grass_distance stays, applies live, and is
listed in F1 Advanced graphics only after the user has seen it work (kGfxVerified stays false until then).
1. Make grass_distance apply live: keep the foliage chunk's buffer address and grid record offsets from `chunk_hook` (gfx_ns2.cpp:1212) per loaded map, and on an F1 / config change rewrite the radii (and layer distances) from the saved console values times the new factor (same cap as `scale_foliage`). Finding 4 says the per-frame code reads them from that buffer. Check first (debug run) that a live change rebuilds the cells (the group may need its last cell reset to -10000, as 0x6a3b10 does, to rebuild at once) and that the fx_arena gate (gfx_ns2.cpp:1218) still holds.
2. draw_distance / lod_distance: DROPPED (the user's decision): remove their hooks, config keys (keys.tsv, key-docs), F1 entries and launcher fields. Extending them to terrain / MapLowModel / MapChildModel cull_distance is new reverse engineering (its own issue).
3. Probe for finding 5 (and 0022), debug key `[xc1de] grass_probe` (kDebugKeys): an entry hook on fn 0x6a2fc0 / 0x6a3ba0 / 0x6a46e0 (sites-main.txt, re-lift) that counts calls returning 0 with `[grp+0x80]` and the group's last cell = -10000 (pool exhausted), and logs once a second: per group radius, cell, returns 0 count. If x4 shows nonzero counts, size the pool or cap the radius below exhaustion.
4. Text: the F1 description should say the value applies at the next area load (or live, after 1) and what it covers.


## Regression check
Proposed: `tests/tt/field_0032.tt` (the script used here: title, Load Game, UP, A, A, `@sleep 45000`, `@shot field_45`, `@sleep 3000`) with `-Save film-0027`, run at grass 1 and 4; assert in a small py check that the 40-px band edge density at y 560-600 (x 560-1580, 1080p) is at least 1.5x higher at 4 than at 1 (measured 2.37 -> 4.35). For a live-apply fix: one run that changes `grass_distance` through `config_set` mid-run and shots before/after.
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
- 2026-12-13 10:45: investigated (xc1de-investigator): grass works but the visible change is small; draw/LOD has no visible effect in Colony 9 (data); proposal: live grass apply, drop or redescribe draw/LOD, grass pool probe (possible link to 0022)
- 2026-12-13 13:09: status in-progress -> in-progress; branch feature/map-distances-visible -> feature/map-distances-visible
