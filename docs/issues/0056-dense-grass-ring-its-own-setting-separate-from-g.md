---
id: 0056
title: Dense grass ring: its own setting, separate from grass distance
type: feature
status: verifying
severity: S4
area: gfx
found_in: dev@477f590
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
User, 2026-12-14 evening: give the dense grass ring its own setting, separate from grass distance (`[xc1de] grass_distance`,
which drives the sparse far tufts, layer fades and material ends), so a player can limit the dense ring (its cost) while keeping far
tufts, or push it further on a strong machine. Today the dense ring follows grass_distance as min(factor, 1.5) (0037, `gfx_ns2.cpp`
section 3, `foliage_dense` / `grass_dense_radius`).

## Repro
1.

## Expected / Actual
- Expected: a `[xc1de] grass_dense` key (console .. the pool's maximum, default = follow grass_distance as today), live like
  grass_distance, in the launcher and the F1 overlay next to it.
- Actual: one setting for both. F1 and the launcher list only Grass distance; the ring past 1.5x needs two keys in the ini (`grass_dense_max`, `grass_extra_mb`).
- The user, 2026-12-24: put it in F1, the debug menu and the launcher, with the same steps as Grass distance as far as the memory work allows.

## Evidence
- Agreed 2026-12-23: one player setting, "Dense grass range", replaces `[xc1de] grass_dense_max` and `grass_extra_mb`, which exist only in the ini today (the user runs 2.5 and 96). The memory it needs is worked
  out from the range, not asked for.
- How far it can match Grass distance (from 0064's runs, 2026-12-24 main session):
  - 4x is the target. The sparse grass stops at x4 too; 6x and 8x of Grass distance only move the material fade ends.
  - Memory is not what holds the ring at 2.5 (`kGrassDenseMax`, `gfx_ns2.cpp:1189`): at x4 in Colony 9 the least free was 5663 of 10752 KiB of the cell pool, and the instance stream reached 2550 KiB of 12288.
  - Frame time was not either: 0.67 ms a frame for the dense draw at x4, 0.58 at x2.5.
  - The limit is the game's 16-bit count of instances in one draw list (65535, no check in the game). A frame had 36151 in Colony 9 at x2.5 and 46644 at x4; Gaur Plain had 43939 at x2.5 and was not
    measured above that. If it grows as Colony 9 did, x4 is about 57000 there: under the limit, but too close to ship on an estimate.
  - ma2101 (fixture `glowing-tendrils`) has a floor full of dense grass and was never measured.

### Measured 2026-12-24 (xc1de-investigator): 4x is not safe, on Gaur Plain it breaks the picture
Runs `F:\Games\XB\work\sandbox\dense-grass-range\runs\20261224-185121` (ma2101) and `20261224-191311` (Gaur Plain, ma0301), live sessions without a window, DLL 1c77eb0 + `kGrassDenseMax` = 4. Off their
defaults: `grass_distance` 4 (ini), `grass_dense_max` 4, `grass_extra_mb` 96, `grass_probe` 1, `fps` 120, the rest `tests/ini/reference.ini`. The smaller rings were set by writing the group's radius, as the port
does live. Counts are read from the list itself (the 16-bit count and the per-bucket counts behind it). Scripts: `F:\Games\XB\work\measure\dense-0056`. Frame rates were not measured (no window).

| ring | Gaur Plain: most in the dense list | Gaur Plain: least free of the 10752 KiB cell pool, once settled | ma2101: most in the dense list | a full flat floor, one view (computed) |
|---|---|---|---|---|
| 2.5x (125) | 36511 | 3530 KiB | 6152 (save only) | 33908 |
| 3x (150) | 52371 | 128 KiB | 14900 (save only) | 49588 |
| 3.5x (175) | 59036, held down by the pool | 0, empty in 99 % of the samples | - | - |
| 4x (200) | **82749** | 0, empty | 40472 (a dozen places) | 82124 |

1. [measured] At 4x the count passes 65535 right after loading `gaur-plain`: it read 8115 with 56270 instances drawn, and adding up the placed cells in view gives 73651 = 65536 + 8115.
2. [measured] The picture is then garbage (screen-filling triangles, white areas): shots `gaur_x4`, `wrap_1`, `wrap_2`. Same session and settings, turned to a direction under the limit (33180 and 10947): correct (`nowrap_1`, `nowrap_2`).
3. [read] Why: the count is used for two things only, "is it zero" and how far the stream position moves on after the list (`0x6aa754`; `grass_draw.cpp:461` in the host version). The draws use the per-bucket counts.
   After a wrap the position is 65536 records short, so the next lists overwrite this list's records.
4. [measured] Memory is a limit too, against the first bullet above (Colony 9 only): on Gaur Plain the cell pool is empty at 3.5x and 4x and all but full at 3x. An empty pool also keeps the list small, so a 4x run can
   look fine by luck (58648 after stepping the ring up from 3.5x).
5. [measured] The instance stream has room: about 94500 instances (5 of 12 MiB) at 4x. The probe's `stream max` follows the wrapped count, so it reads too low past 65535 (69759 here).
6. [measured] ma2101 is fine at 4x: at most 42286 instances in a frame, 6421 KiB of the pool free.

Recommendation: 2.5x is safe on both maps. 3x stays under the count (20 % margin) but needs a larger pool. 4x needs both of these first:
- The count. A list split is not needed: (a) the host draw moves the stream position on by the 32-bit sum of the bucket counts it already adds up; (b) the host cull (`grass_cull.cpp:235`) stops at 65535 instead of
  wrapping, because a count of exactly 65536 reads as "empty" and drops the grass for a frame. (b) needs `native_grass_cull`, off by default today. With either host version off, keep the ring at 2.5x.
- The pool. A full floor at 4x takes about 16.1 MiB (329476 instances, 51.2 bytes each) plus about 1.5 MiB for the other groups; there are 10.5 MiB. Five extra 3.5 MiB blocks a set instead of two give 21 MiB
  (35 MiB reserved for both sets instead of 14; the kernel region has 4016 MiB left).
- First step: have `grass_probe` log the largest 32-bit sum of a list's bucket counts, taken in the `0x6aa520` hook. Then `gaur-plain` at 4x is the regression check: garbage before, correct after with a sum above 65535
  and the pool never empty. Frame time at 4x on Gaur Plain is still to be measured, with a window.

## Root cause
Not a defect: a wish. Its limit was a defect of the game that only a wider ring reaches: the layer record's u16 instance count (`[Q+32]`) wraps at 65536, and the dense draw moves the stream position on by it, so a list past 65535 instances made the next lists overwrite it (docs/re/grass.md, "The 16-bit instance count").

## Fix
Done on `feature/dense-grass-range` (a9140a9 and later). The order agreed 2026-12-24 was kept.
1. `grass_probe` logs `largest list N instances` per second: the largest 32-bit sum of a list's bucket counts, taken in the `0x6aa520` entry hook (`grass_draw.cpp` `take_max_list_sum`). `stream max` follows the stream position, which is right now that the draw moves it by the real count.
2. The count: `grass_cull.cpp` `sat16` holds the layer count at 65535 (both writers, 235 and 345 of the old file); `grass_draw.cpp` moves the stream on by the 32-bit sum of the bucket counts when it passes 65535 (below it, by the u16 count as before, so A/B is unchanged). No list split.
3. The pool: `fx_arena_rules.h` `pool_extra_blocks(range)` (extra 3.5 MiB blocks a set: 1 at 2x, 2 at 2.5x, 3 at 3x, 4 at 3.5x, 5 at 4x = 21 MiB a pool, 35 MiB for both sets) and `stream_bytes(range)` (24 MiB at every range up to 4x: half = 224694 records, 93695 seen at 4x on Gaur Plain); `fx_arena.cpp` `install_pool` works the need out from `[xc1de] grass_dense` at start, all or nothing as before.
4. The setting `[xc1de] grass_dense`, "Dense grass range": `auto` (default: follows Grass distance up to 1.5x, nothing reserved), 1, 1.5, 2, 2.5, 3, 4, independent of Grass distance. `kGfxOptions` (F1 and the debug menu), launcher `settings.js` + `en.js` + `template.json`, `config/keys.tsv` / `key-docs.tsv`. `grass_dense_max` and `[memory] grass_extra_mb` are removed (also from `kDebugKeys`). The reservation is made at start from the value then; a larger one set later is capped at the reserved range until a restart (option text says so and what it costs); a smaller one applies live. `grass_dense_goal` / `grass_dense` in `gfx_ns2.cpp` section 3 keep 0037's rules (conversion when the factor applies, radius always written, 1 while a held load waits for the arena, re-level on bias change).
5. Above 2.5x the host draw and cull must both have run (`xc1de_grass_draw::active()`, `xc1de_grass_cull::active()`); a range above 2.5 turns `native_grass_cull` on unless the ini sets it. Else the ring stays at 2.5x (log: `dense ring cap`); the grass watcher re-applies when they come up.
- 4x is offered: it holds on both fixtures (Regression check). Frame time at 4x on Gaur Plain is the cost, see below.
- Frame time, gaur-plain (DISTURBED, see Review 1 point 7: the 4x run ran while the main session built; the main session measures 2.5x, 3x, 4x again),  `perf_rotate.tt` with a window (virtual 3840x2160 @ 120 Hz, DLSS, OBS and GameSentenceMiner running: not clean), settings: `xc1de.fps` 120, `xc1de.grass_distance` 4, `xc1de.grass_dense` N, the rest `tests/ini/reference.ini`; hitch windows inside PERF_MEASURE (mean fps, 1% low): 2.5x 96.5-105 / 60-67 (run 20261224-201940); 3x 99-100 / 62-65 (20261224-202252); 4x 62-63.5 / 22-39 (20261224-202912; the 200 s ended before PERF_END: no result.json, FAIL by script). Render thread per frame: replay 4.5 / 4.2 / 5.8 ms, idle 5.5 / 5.4 / 9.6: 4x costs about 4-5 ms on the game thread on Gaur Plain. The option text says so. Not split further (profile) here.
- A/B: `grass_draw_ab` + `grass_cull_ab` on Gaur Plain at 2.5x (run 20261224-201425): 265 draw calls and 10476 / 13905 cull calls compared, 0 differ. The run ended at its time limit (A/B is slow), verdict FAIL by script only.

### Review 1 (2026-12-24, main session: all four checked in the source; to fix on this branch)
1. `gfx_ns2.cpp:1555` (`foliage_write`): the ring's radius follows `grass_dense`, the materials' fade ends only the `grass_distance` factor. At `grass_distance` 1 with `grass_dense` 4 the grass is placed to 200 units
   and faded out at the console's 20 to 80: full cost, almost nothing to see. Scale the ends by the larger of the two factors, live changes too. Prove it with two runs on `gaur-plain`: `grass_distance` 1 with
   `grass_dense` 1 and 4, same view, far grass visible in the second. Every run so far had `grass_distance` 4.
2. `grass_draw.cpp:690-697` (`hook`): when `run_native` returns false (list 1 not empty, split flag clear, `fits` false: lines 376, 381, 426) or the table is not filled yet, the game's own code draws the list and moves the
   stream on by the u16 count: the garbage again, past 65535. In that case call the lifted function from the hook and correct `[W+8]` by the 32-bit bucket sum. Say in the issue whether the sibling draws
   (`0x6a8900`, `0x6a8dc4`, `0x6a9588`) can get such a list.
3. `gfx_ns2.cpp:1389` (`grass_dense_goal`): an explicit range is not limited by the effect arena's size, as `grass_setting()` is through `grass_arena_max()` (`:1228`, `:1247`). Clamp it the same way (log line), or show in
   the code that the dense group's lists never use that arena.
4. `gfx_ns2.cpp:1393` (`grass_dense`): returns 1 whenever `grass_arena_ready()` is false, so a ring already raised collapses to 50 and grows back during play. Hold back a raise only; a raised ring stays
   (the rule in `grass_apply` and `fx_arena.cpp` rule 5).
5. `sites-main.txt`: only a comment changed. If that makes `install.ps1` or Set up ask for a re-lift, put the file back as it was and note the stale comment in the issue.
6. Not run yet: `field_0037_boot`, `field_0032`, `ring_grass.tt`, `pool_grass.tt`. Run them. `dense_range_check.py` says INCONCLUSIVE for ma2101 (largest list 37166), not PASS: correct the text here.
7. The frame times above are not valid: the 4x run (20:32 to 20:35) ran while the main session built and ran the graphics unit tests. The main session measures 2.5x, 3x and 4x again when nothing builds: do not repeat them,
   mark the table as disturbed. The game lock is taken for a while by the 0136 runs: `-Wait 3600`.

### Review 1 fixes (xc1de-feature, 2026-12-24, commit after f13d0cd)
1. `foliage_write`: the materials' fade ends are scaled by `max(f, grass_dense(f))` (also under a held ring: same `cap` rule). Proof on `gaur-plain`, `dense_range.tt`, `grass_distance` 1: `grass_dense` 1 run `...\runs\20261224-204544`, `grass_dense` 4 run `...\runs\20261224-205525` (check PASS, largest list 86062, ring 200, group radii [30,100,120,200]). Same view only roughly (party members move): `dr_3.png` of the second shows grass texture out to the slope far behind, the first fades to flat meadow by mid distance; an edge-density band measure was not decisive (6.4 vs 6.6), judged by eye.
2. `grass_draw.cpp` `hook`: when `run_native` says no, or the table is not filled, the hook calls the lifted function itself and then moves `[W+8]` on by `(bucket sum - u16 count) * 0x38` when the sum passes 65535 (only for a split list, count not 0). Not provoked in a run: the native draw took every list of the 4x run (a list with instances in list 1, the flag clear or a non-fitting call did not occur). Sibling draws (`0x6a8900`, `0x6a8dc4`, `0x6a9588`): they are the other group kinds (sparse groups at most x4 radius, 1/49 of the dense density per grass.md); I did not probe their counts, so "cannot pass 65535" is an estimate (the dense list is 49x denser per area), not a measurement. They keep the game's u16 advance.
3. `grass_dense_cap`: the explicit range is limited by `grass_arena_max()` (same arena as the grass, f^2 x 128 KiB); one log line `grass_dense = N needs a K KiB effect arena`. Default arena 8 MiB: x8, so no change there.
4. `grass_dense`: only a raise waits for the arena (`g_dense_up`, the last factor written while the arena was ready); a ring already raised stays.
5. `xc1de/sites/sites-main.txt`: only a comment changed; `install.ps1` compares entry lines only (comments ignored, line 49-58) and `play.rs:230` filters `#` lines, so no re-lift is asked. File kept; the comment now names `grass_dense`, which is correct.
6. Guards rerun with this build (settings off default: `xc1de.fps` 120, plus the run's own): `field_0037_boot` run `...\runs\20261224-210532` (`grass_distance` 4, `grass_probe` 1, `grass_hold_s` 120, debug): PASS; `field_0032` run `...\runs\20261224-210835` (`fps` 120, grass_distance unset): PASS; `ring_grass.tt` run `...\runs\20261224-211150` (`grass_distance` 4, window): agent-run PASS, shots only; `pool_grass.tt` run `...\runs\20261224-211532` (test exe, `grass_distance` 4, `grass_dense` 2.5, `grass_probe` 1, debug): `grass_pool_check` PASS (ring 125, pool never empty, least free 2712 of 10752 KiB, stream max 1987 KiB, largest list 29084). Gaur Plain runs also carry `grass_probe` 1 and debug 1; ini `tests/ini/reference.ini`. All ran with OBS / GameSentenceMiner capturing (agent-run warned): no timing taken from them.
7. Frame-time table marked disturbed (above); not measured again here. Last build 20:43, unit tests (171 pass) ended 20:45 on 2026-12-24; no build after, so the main session's clean runs may start.

## Regression check
`tests/tt/dense_range.tt` + `tests/tt/dense_range_check.py` (Gaur Plain at 4x, camera turned in six steps, shots `dr_*`): fails when a list passes 65535 and the stream did not advance by it, when the pool ran empty, or the ring never reached range x 50.
- Before (the two count fixes reverted, the rest in: `sat16` wrapping, the draw's position by the u16 count): run `F:\Games\XB\work\sandbox\dense-grass-range\runs\20261224-195959`: check FAIL ("stream advanced by 69959 instances, less than the largest list (85982)"), the shots are garbage (screen-filling triangles, white).
- After (a9140a9): run `...\runs\20261224-195146`: check PASS (largest list 86267, pool never empty, least free 4708 of 21504 KiB, stream max 5123 KiB of 12288 / 93695 records, ring radius 200), shots correct.
- Glowing tendrils (ma2101, fixture `glowing-tendrils`, `... any`): run `...\runs\20261224-201126`: the check says INCONCLUSIVE (no list passed 65535 there: largest 37166), not PASS; it shows only that the pool and stream hold with the fix in, pool 18358 of 21504 KiB free at the least, shots correct.
- Settings of those runs (off their defaults): `xc1de.fps` 120, `xc1de.grass_distance` 4, `xc1de.grass_dense` 4, `xc1de.grass_probe` 1, `debug.enabled` 1; the ini `tests/ini/reference.ini`.
- Unit: `fx_arena_rules_test` (`dense_range_sizing`: parse, blocks, stream), all 171 pass; `check.ps1` ok. The guards `field_0037_boot`, `field_0032`, `ring_grass.tt`, `pool_grass.tt` were not rerun (game-run budget): their `-Set`s changed (`grass_dense_max` -> `grass_dense`, `grass_extra_mb` gone) and `grass_pool_check.py` reads the new probe line.

## Diagnostics added
- `grass_probe` (existing debug key) now also logs `largest list N instances`. Kept: it is what the regression check reads. No other probe or key added; `grass_dense_max` and `[memory] grass_extra_mb` removed.

## Verify steps
1. F1, "Dense grass range" next to Grass distance: pick 3x (or 4x) and restart. The old keys `grass_dense_max` and `grass_extra_mb` in `nxrt.ini` do nothing any more; until a range is picked the dense grass reaches 1.5x at most.
2. On Gaur Plain the tall grass covers slopes that were bare before; turning in a full circle shows no broken triangles or white areas.
3. A smaller range in F1 takes effect as you walk on; one above that of the start waits for a restart.
4. Frame rate at 4x in open grass: about 15 fps less than at 2.5x or 3x was measured at 4K.

## History
- 2026-12-14 21:59: new
- 2026-12-14 (main session): filed from the user's wish; waits on 0057 for the range.
- 2026-12-14 22:00: status new -> triaged
- 2026-12-15 (main session): the 2.5 cap from 0057 was a cost limit of the lifted dense draw (4.2 ms at x2.5, 4.5 at x3); with 0060's native draw (~14x faster, ~0.3 ms at x2.5 derived) it no longer holds. Re-measure the range with the native draw active (after the re-lift): x2.5 / x3 / x4 with fps, pool free, stream high-water, u16 list counts, GPU time and shots; cap = the largest that holds and still looks different (stream high-water barely grew 2.5 -> 3, so the game may fade far grass anyway).
- 2026-12-15 (main session): precondition from 0064: before the dense ring becomes a user-facing setting past 1.5x, measure a
  full-grass map (needs a Gaur Plain fixture) at x2.5 / x3 / x4: per-call instance count of the dense draw (the game's list counts
  in a u16: Colony 9 reaches 36k of 65535 at x2.5) and stream high-water. That picks between a fixed cap with margin and a list
  split (hook on the list build). The memory for it comes from 0064's install-time reservation (and later 0066's mechanism).
- 2026-12-17: Issue review: depends on 0064 (verifying) and 0066 (heap mechanism); blocked until the user wants it.
- 2026-12-24 (main session): the user wants it now: no longer waiting. Limits re-read from 0064's runs, order of work under Fix. Nothing built or run (the user was playing).
- 2026-12-24 18:48: status triaged -> in-progress; branch  -> feature/dense-grass-range
- 2026-12-24 (xc1de-investigator): measured on Gaur Plain and ma2101. 4x passes the 16-bit count on Gaur Plain (82749) and breaks the picture, and the cell pool runs empty there from 3.5x; 2.5x is safe. Recommendation under Evidence.
- 2026-12-24 (main session): the user agreed: the two fixes, then the option. Order and limits under Fix. Next: xc1de-feature.
- 2026-12-24 (xc1de-feature): the two fixes, the pool sizing and the option done and proven on gaur-plain and glowing-tendrils; commit a9140a9 and the issue notes. Not done here: the guards listed under Regression check were not rerun; the 4x frame-time cost is only measured at game-thread level; the user ini keys of the old design are not migrated.
- 2026-12-24 20:38: status in-progress -> fix-ready
- 2026-12-24 (main session): review 1: four findings and three gaps, listed under Fix. Next: a fresh xc1de-feature leg.
- 2026-12-24 20:42: status fix-ready -> in-progress
- 2026-12-24 (xc1de-feature): review 1 points 1-7 done, see Review 1 fixes; fix-ready.
- 2026-12-24 21:23: status in-progress -> fix-ready
- 2026-12-24 (main session): review 2 of the fixes for review 1, changed on this branch:
  1. Point 4's fix kept the raised ring in one global (`g_dense_up`): an area loaded while the effect arena is late would have started at the full ring, which rule 5 of `fx_arena.cpp` forbids. The hold is now per loaded
     area (`grass_dense_radius(f, cur)`): a raised ring stays, a new area starts at 50.
  2. Point 1's fade ends follow the ring in effect of that area, not the setting: maps without a converted ring keep the ends of `grass_distance`.
  3. `sat16` logs once per layer when a count passes 65535.
  4. "The other draws cannot pass 65535" was an estimate and does not hold: by the map files some layers could at `grass_distance` 4, with or without this option. Own issue on dev.
  5. New test `tests/tt/dense_live.tt` with `dense_live_check.py`: one camera, `grass_distance` 1, the ring held, 4x, 1x, 4x. The two runs of review 1 (1x and 4x) have different views, so they do not show the difference.
- 2026-12-24 (main session): final checks, dev merged into the branch, DLL 0da3c05.
  1. Frame rate, gaur-plain, `perf_rotate.tt`, virtual 3840x2160 @ 120 Hz, DLSS, `grass_distance` 4, OBS and GameSentenceMiner running, nothing building; mean / 1% low of the last 10 s: 2.5x 112.4 / 81.8 (20261224-213205), 4x 96.8 / 68.3
     (-213535), 3x 112.8 / 83.0 (-213907) and 111.6 / 79.5 (-214821; a stream client connected during that run). 4x and 2.5x were not repeated: another virtual display (Apollo) was in use. This replaces the disturbed table under Fix.
  2. `dense_live.tt` with `grass_distance` 1: PASS (20261224-220535): 50 -> 200 -> 50 -> 200, largest list 7073 / 74836 / 7138 / 74749; the slope behind the ridge is bare at 50 and grass at 200. Point 1 of review 1 is proven.
     The first versions of this test compared shots without a camera move and showed nothing: cells are placed and dropped only when the camera enters another one. The texts now say "as you move".
  3. Unit tests 172 of 172 (a734318; after it only texts and the test changed), `check.ps1` ok.
  4. Open: the lifted fallback (review 1, point 2) has never been taken in a run; the other draws and the 16-bit count: 0141. The launcher shows the option only after it is rebuilt.
- 2026-12-24 22:09: status fix-ready -> fix-ready
- 2026-12-24 22:50: status fix-ready -> verifying
- 2026-12-25 (main session): frame rate measured again with dev b47119f, nothing else running but OBS and GameSentenceMiner; gaur-plain, `perf_rotate.tt`, virtual 3840x2160 @ 120 Hz, `grass_distance` 4, mean / 1% low of the last 10 s: 2.5x 115.5 / 100.2
  and 115.2 / 101.9, 3x 114.9 / 96.5, 4x 102.6 / 81.7 and 101.7 / 82.9 (runs 20261225-002018, -003343, -002651, -002323, -003015 in `F:\Games\XB\work\sandbox\night\runs`). So 3x costs nothing measurable, 4x about 13 fps in open grass.
- 2026-12-25 (main session): the user's `nxrt.ini` still has the old `grass_dense_max = 2.5` and `[memory] grass_extra_mb` (ignored since a9140a9) and no `grass_dense`, so the installed game runs `auto` (1.5x) until Dense grass range is set. The user was told to set it before verifying.
