---
id: 0056
title: Dense grass ring: its own setting, separate from grass distance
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
User, 2026-12-14 evening: give the dense grass ring its own setting, separate from grass distance (`[xc1de] grass_distance`,
which drives the sparse far tufts, layer fades and material ends), so a player can limit the dense ring (its cost) while keeping far
tufts, or push it further on a strong machine. Today the dense ring follows grass_distance as min(factor, 1.5) (0037, `gfx_ns2.cpp`
section 3, `foliage_dense` / `grass_dense_radius`).

## Repro
1.

## Expected / Actual
- Expected: a `[xc1de] grass_dense` key (console .. the pool's maximum, default = follow grass_distance as today), live like
  grass_distance, in the launcher and the F1 overlay next to it.
- Actual: one setting for both.

## Evidence
- Agreed 2026-12-23: one player setting, "Dense grass range", replaces `[xc1de] grass_dense_max` and `grass_extra_mb`, which exist only in the ini today (the user runs 2.5 and 96). The memory it needs is worked
  out from the range, not asked for.

## Root cause
Not a defect: a wish.

## Fix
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
