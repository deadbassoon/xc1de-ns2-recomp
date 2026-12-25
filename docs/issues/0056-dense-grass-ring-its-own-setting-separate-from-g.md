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

## Root cause
Not a defect: a wish.

## Fix
Order (2026-12-24): (1) measure instances per list at x3 and x4 on `gaur-plain` and `glowing-tendrils`; (2) if x4 can pass 65535, split the list (0064 evidence 7) rather than cap or guard it at run time;
(3) the setting "Dense grass range" in `kGfxOptions` (F1) and `launcher/src/pages/settings.js`, the reservation derived from it, both ini keys retired. The reservation is made at boot, so going past
1.5x takes effect after a restart; the option has to say so.

xc1de-feature, after 0057 says how far the ring can go (its range is the new key's range). Keep 0037's rules (convert only when the
factor applies, radius always written, held loads, re-level on bias change). Guards: field_0037_boot, field_0032, ring_grass.tt.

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
