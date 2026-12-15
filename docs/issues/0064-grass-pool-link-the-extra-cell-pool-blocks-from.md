---
id: 0064
title: Grass pool: link the extra cell-pool blocks from entry hooks on X's constructor and teardown (re-lift)
type: chore
status: new
severity: S3
area: gfx
found_in: dev@0bd998f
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
0057 (feature/grass-pool) extends the grass grid's cell pool from the runtime side only: the one hook it has is the per-frame draw
thunk (main+0x653c10, reached through a vtable), so it cannot see X being constructed, rebuilt or torn down. It infers all three at
frame begin from X's free list, and decides the dense-ring cap when the grass radius is written at area load, before it knows. Two
review rounds of 0057 (11 important findings) were all consequences of that: missed or misread rebuilds, retire delays before a
released set can be reused, refused X never retried, radius written before the first frame begin. Replace the inference with entry
hooks, now that 0060 already needs a re-lift of main.

## Repro
Not a visible defect: a design simplification. The 0057 review findings (its History) are the failure cases.

## Expected / Actual
- Expected: the extra blocks are linked when X's pool is set up and released when X dies; the 2.5x cap is known before any area load.
- Actual: frame-begin polling and guessing (xc1de/src/features/fx_arena.cpp, pool_link / pool_revalidate / pool_release / dense_ring_ok).

## Evidence

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
Proposed (main session, 2026-12-15; to be checked against the code):
- `entryhook` sites in `xc1de/sites/sites-main.txt` (as 0060's `entryhook 71006aa520`) on the function that builds X's pool (X0
  allocated at main+0x6d91d0, the free list set up at main+0x6d9224..0x6d9250) and on the teardown main+0x6d9470 (direct calls only,
  per the comment in fx_arena.cpp). Constructor hook: run it, then append our blocks to the fresh list before any cell is taken.
  Teardown hook: release the set exactly when X dies (no kRetireFrames, no keep_pointed_into for pool sets).
- The cap becomes a fixed answer: sites present and sets reserved (and the stream pointer checked at install) -> 2.5x allowed,
  otherwise 1.5x. Without the re-lift the hooks never run and the game behaves as without 0057.
- Remove the frame-begin pool inference from fx_arena.cpp (the arena-block part of fx_arena may still need the draw thunk).
Open: can a sandbox run test new entry hook sites before the user's re-lift (how did 0060 test its site?); is X always built before
the area load writes the grass radius (if not, the cap waits on a flag set by the constructor hook).

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-15 09:01: new
- 2026-12-15 (main session): filed after 0057 review round 2; user: let 0057 finish on its current design, this is the follow-up. After 0057 merges; pairs with 0060's re-lift.
- 2026-12-15 (main session): the 2.5 cap from 0057 was a cost limit of the lifted dense draw (4.2 ms at x2.5, 4.5 at x3); with 0060's native draw (~14x faster, ~0.3 ms at x2.5 derived) it no longer holds. Re-measure the range with the native draw active (after the re-lift): x2.5 / x3 / x4 with fps, pool free, stream high-water, u16 list counts, GPU time and shots; cap = the largest that holds and still looks different (stream high-water barely grew 2.5 -> 3, so the game may fade far grass anyway).
- 2026-12-15 (main session): 0057 closed unmerged; this issue now carries the whole grass-pool work. Take from feature/grass-pool
  (@c83c5b2, do not merge that branch): the set reservation and free_kernel_tail (fx_arena.cpp install_pool, RT memory.cpp), the 24 MiB
  stream with its pointer check, fx_arena_rules.h + xc1de/tests/fx_arena_rules_test.cpp (decision logic), the grass_probe extension,
  tests/tt/pool_grass.tt (with its AREA section: title and reload) + grass_pool_check.py, and the 0057 issue's findings (X0 layout,
  free list, constructor fn 0x6d8920 / 0x6d91a8..0x6d9254, teardown 0x6d9470, grid teardown 0x69ec68). Its review rounds 1-3 (0057
  History) are the failure cases the hooks must make impossible: the release must wait until the old grid's cells are gone (teardown
  hook), not a frame count. Start from dev in a new worktree. Then 0056 (the setting) after this.
