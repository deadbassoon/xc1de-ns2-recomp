# grass-pool-hooks

Issue(s): docs/issues/0064-grass-pool-link-the-extra-cell-pool-blocks-from.md · Branch: `feature/grass-pool-hooks` · Worktree: `.claude/worktrees/grass-pool-hooks`

## Goal
The grass cell pool's extra blocks (issue 0057's design) are linked by an entry hook on X's constructor and released by one on its
teardown, never inferred at frame begin; the dense ring's cap is a fixed answer (hooks seen, every live X holds a set, stream ours),
re-measured with the native grass draw (0060). Without the re-lift nothing changes (cap 1.5x, the game's pool).

## Context and pointers
- [read in code] X's constructor f_71006d8920 (one caller: 0x67d7e0 in the owner's acquire f_710067d790), teardown f_71006d9470
  (callers 0x67c794 ctx teardown, 0x67d830 the owner's release f_710067d800). Both function entries, both direct calls only; both in
  the install's `build\lift\main\c_001b.cpp`. 0x6aa520 (0060) is in `c_001a.cpp`.
- [read in code] X is refcounted (u32 [X+8]: 0x6d9ba0 ++, 0x6d9bb0 --): the map's grass destroy f_710069e670 runs the grid teardown
  0x69ee60 (frees every cell into [grid+0x168] = X) and then releases X (tail call 0x67d800). So the cells are back in X's free list
  before X's teardown, which frees X0 ([X+0x7168], 0x6d94b4).
- Source of the pieces: feature/grass-pool @c83c5b2 (issue 0057): stream enlargement, kPoolWords, probe, tt + check script.
- Test exe: `F:\Games\XB\work\measure\grass-pool\build.py` (patches the three sites, relinks; run with `agent-run.ps1 -Exe`).

## Steps
1. Sites in sites-main.txt; rules (PoolBook) + unit tests; fx_arena hooks; gfx_ns2 cap / watcher / probe; keys.
2. Before run (dev DLL, test exe, pool_grass.tt) FAIL; after run PASS; smoke with the install's exe (no sites: cap 1.5).
3. Re-measure x2.5 / x3 / x4 with the native draw; set kGrassDenseMax.

## Out of scope
- The setting (0056). The arena-block inference of fx_arena (rules 1-5) stays as it is.

## Diagnostics added
See the issue.

## Status / Resume here
See the issue's History.
