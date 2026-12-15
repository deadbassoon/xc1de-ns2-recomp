---
id: 0064
title: Grass pool: link the extra cell-pool blocks from entry hooks on X's constructor and teardown (re-lift)
type: chore
status: in-progress
severity: S3
area: gfx
found_in: dev@0bd998f
branch: feature/grass-pool-hooks
plan: docs/plans/grass-pool-hooks.md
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
[read in code, the install's lift `F:\Games\XB\build\lift\main` and `work\fps120\main_ns2.bin`, 2026-12-15]
1. Entries: X's constructor `f_71006d8920` (0x6d8920..0x6d946c) and teardown `f_71006d9470` (0x6d9470..0x6d94f0) are function
   entries in `c_001b.cpp` (0x6aa520 is in `c_001a.cpp`). Both are reached by direct calls only: `bl 0x6d8920` at 0x67d7e0 (the owner's
   acquire f_710067d790: new 0x7280, construct, `str x19, [x20, #0x20]`), `bl 0x6d9470` at 0x67c794 (the ctx teardown, then delete,
   `str xzr, [x19, #0x20]`) and 0x67d830 (the owner's release f_710067d800). No other code or data names either address. x0 = X at
   both entries (`mov x19, x0` at 0x6d8958 / 0x6d9480). The teardown frees X0 (`ldr x0, [x19, #0x7168]` 0x6d94a4, bl 0x9bca60, clear).
2. X is refcounted: u32 [X+8] (constructor: 1; 0x6d9ba0 ++ from the acquire when X exists; 0x6d9bb0 -- from the release, which tears X
   down and deletes it when the count was 1). The map's grass destroy f_710069e670 runs the grid teardown 0x69ee60 (it frees every
   cell into [grid+0x168] = X, merging with free physical neighbours) and then tail-calls the release 0x67d800. So when X's teardown
   runs, the grids that used it have given their cells back: each of our blocks is again one free node of 0x380000. The other grid
   teardown callers (0x7425a0, 0x742a40) were not traced; the teardown hook checks each block (rule 6 `set_clean`) and keeps a set
   with a node in use out for good, so an untraced path costs a set, never a reuse.

## Root cause
0057's design could see X only at the effect renderer's frame begin (the draw thunk main+0x653c10, the one hook it had), so X's
construction, rebuild and teardown were guessed from its free list and arena layout, and the dense cap was decided at the area's
radius write before any of that was known. Every review finding of 0057 (rounds 1-3) was one of those guesses: a rebuild missed or
misread, a set released by a frame count while the old grid could still hold cells in it, a refused X never retried, a ring written
before the X it meets was linked. X's constructor f_71006d8920 and teardown f_71006d9470 are function entries reached by direct calls
only (Evidence 1), so only an entry hook site in the lifted code (a re-lift) can see them.

## Fix
Done (xc1de/src/features/fx_arena.cpp rules 6-8, fx_arena_rules.h `PoolBook` / `dense_ok`; written from feature/grass-pool @c83c5b2,
not merged):
- `xc1de/sites/sites-main.txt`: `entryhook 71006d8920` (constructor) and `entryhook 71006d9470` (teardown).
- Constructor hook: runs the constructor, checks the fresh free list (head = tail = X0 + 0x2000, one free node of 0x380000), then
  appends a set (2 blocks of 0x380000, zeroed header, own physical chain) at the tail, as the game's free does. A free set, else a new
  one from the kernel region (made on demand, at most 4; an exe without the sites reserves nothing).
- Teardown hook (before X0 is freed): X's set is free again at once when each block is a single free node of its full size (the grid
  freed its cells before releasing X, Evidence 2); otherwise kept out for good (W line). No kRetireFrames, no frame-begin scan of
  free lists for the sets, no rebuild detection.
- Rule 7: the frame instance stream 0x600000 -> 0x1800000 (main+0xbf60d8) at install after the code / value / pointer checks (as
  0057); each new W drawn is checked once (u32 [W+4]); a short one turns the dense ring off for good (E line).
- Rule 8, `dense_ring_ok()` = extension in place and the stream ours and the constructor hook has run and every X alive holds a set.
  Without the sites it never holds: the ring stays at 1.5x (the pre-0057 behaviour). Each change bumps `dense_epoch()`; gfx_ns2.cpp's
  grass watcher re-applies the radius live (`grass_dense_due`), so the order of X's construction and the radius write does not matter.
- gfx_ns2.cpp: `grass_dense_cap()` (debug key `[xc1de] grass_dense_max`, default 1.5, up to `kGrassDenseMax`), the probe extension
  (pool blocks counted, stream high-water), the watcher epoch. Keys: `[xc1de] grass_pool` (default 1), `grass_dense_max` (debug).
- Not taken from 0057: `free_kernel_tail` (the sets are made one at a time as X's are constructed, so a short kernel region gives
  fewer sets, never a reservation to give back; an X without a set holds the cap at 1.5x while it lives).

The brief (kept):
Proposed (main session, 2026-12-15; to be checked against the code):
- `entryhook` sites in `xc1de/sites/sites-main.txt` (as 0060's `entryhook 71006aa520`) on the function that builds X's pool (X0
  allocated at main+0x6d91d0, the free list set up at main+0x6d9224..0x6d9250) and on the teardown main+0x6d9470 (direct calls only,
  per the comment in fx_arena.cpp). Constructor hook: run it, then append our blocks to the fresh list before any cell is taken.
  Teardown hook: release the set exactly when X dies (no kRetireFrames, no keep_pointed_into for pool sets).
- The cap becomes a fixed answer: constructor hook seen (see the second answer below) and sets reserved (and the stream pointer
  checked at install) -> 2.5x allowed (or the re-measured cap), otherwise 1.5x. Without the re-lift the hooks never run and the game behaves as without 0057.
- Remove the frame-begin pool inference from fx_arena.cpp (the arena-block part of fx_arena may still need the draw thunk).
Open questions, answered in the main session (2026-12-15):
- **Testing new sites before the user's re-lift: yes.** 0060 did it with a patched test exe:
  `F:\Games\XB\work\measure\grass-draw\build.py` takes the install's lifted `build\lift\main\c_001a.cpp`, inserts
  `if (nx_hook_entry(c, 0x71006aa520ULL)) return;` after the function's `c->fn = ...;` line, recompiles that one object with the
  install's zig, relinks with the rest of `build\obj-zig\objects.rsp`, and the run uses it through
  `agent-run.ps1 -Exe <that exe>` (the install's exe is not replaced). Copy that script to `work\measure\grass-pool\`, find the
  `c_*.cpp` that holds each new function (rg `void f_71006d8920(`, `f_71006d9470(`), patch each one (keep 0x6aa520's line too, or
  the native grass draw is off in the runs) and link once. The install's exe (2026-12-10) has no site yet: the user has not
  re-lifted. Add the sites to `xc1de/sites/sites-main.txt` as well; the user's re-lift picks them up.
- **Is X built before the area load writes the grass radius: not known from the code read so far, so do not depend on it.**
  The runtime cannot ask the exe which sites it has, so "sites present" can only be learned when a hook first runs. Make the
  cap wait for a flag the constructor hook sets (the existing `dense_epoch()` + gfx_ns2.cpp watcher re-applies the radius when the
  answer changes, as 0057 rule 8 did). Then the order does not matter. Log the order once in the test exe (constructor hook
  vs. the radius write in `grass_apply`) and record it under Evidence. With no hook the flag never sets and the cap stays at
  1.5x, which is the pre-0057 behaviour.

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
- 2026-12-15 12:03: status new -> triaged
- 2026-12-15 12:33: status triaged -> in-progress; branch  -> feature/grass-pool-hooks
