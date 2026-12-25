---
id: 0056
title: Dense grass ring: its own setting, separate from grass distance
type: feature
status: in-progress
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
Not a defect: a wish.

## Fix
Agreed with the user, 2026-12-24: first the two fixes, then the option. Facts and numbers: Evidence, "Measured 2026-12-24". A list split is not needed.
1. `grass_probe` logs the largest 32-bit sum of a list's bucket counts (hook on `0x6aa520`), and `stream max` no longer follows the wrapped count.
2. The count: the host draw moves the stream position on by the 32-bit sum (`grass_draw.cpp:461`); the host cull stops at 65535 instead of wrapping (`grass_cull.cpp:235`). The A/B debug modes (`grass_draw_ab`,
   `grass_cull_ab`) must still agree with the lifted code below the limit.
3. The pool: enough blocks a set for the chosen range (5 extra for 4x: 21 MiB a pool, 35 MiB for both sets), reserved up front, all or nothing as today (`fx_arena.cpp` rule 7). Work the need out from the range.
4. The setting `[xc1de] grass_dense` ("Dense grass range"), its own option next to Grass distance and independent of it: as today (follows Grass distance up to 1.5x; the default), 1, 1.5, 2, 2.5, 3, 4.
   In `kGfxOptions` (F1 and the debug menu; `gfx_ns2.cpp:1036`), the launcher (`launcher/src/pages/settings.js:99`, all locales), `config/keys.tsv` and `key-docs.tsv`. It replaces `grass_dense_max` and
   `[memory] grass_extra_mb`: remove both. The reservation is made at boot, so a range above what was reserved takes effect after a restart: the option's text says so, and says what it costs.
5. Above 2.5x both host versions must run: a range above 2.5x switches the host cull on, unless the ini says `native_grass_cull = 0`. With either one off or its hook sites missing, the ring stays at 2.5x, one log line.
- 4x is offered only if it holds on `gaur-plain` and `glowing-tendrils`: picture correct with a sum above 65535, pool never empty. Otherwise the list ends at the largest range that holds; say why.
- Measure frame time at 2.5x, 3x and 4x on `gaur-plain` (`perf_rotate.tt`, with a window, runs together at the end). Another agent builds and runs in the `hdr-banding` worktree: use `-Wait`, and repeat a run that a build
  may have disturbed.
- No new hook sites (no re-lift). If one turns out to be needed, stop and report.
- The uncommitted `kGrassDenseMax = 4` in this worktree was for the measurements: take it over or drop it. The glowing stalks (0137) are not part of this.
- Keep 0037's rules (convert only when the factor applies, radius always written, held loads, re-level on bias change). Guards: field_0037_boot, field_0032, ring_grass.tt, pool_grass.tt.

## Regression check
field_0037_boot_check / field_0032_check with grass_dense set apart from grass_distance (e.g. distance x4, dense console; distance
console, dense x1.5).

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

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
