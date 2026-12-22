---
id: 0064
title: Grass pool: link the extra cell-pool blocks from entry hooks on X's constructor and teardown (re-lift)
type: chore
status: resolved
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
3. [measured] Order (asked by the brief): in every run the constructor hook appended the set ~100-150 ms before the area's
   ma0101 radius write (`grass_pool_check.py` "set linked vs the next ma0101 radius write: before" at both loads). Not relied on:
   the cap waits for the hook (rule 8) and is re-applied live.
4. [measured] Re-measure with the native grass draw (0060's site in the test exe), `tests/tt/pool_grass.tt`, Colony 9, 4K, settings
   below; the scene fps of the check script is skewed by a ~3.5 s stall at the start of each walk that the 1.5x run has too, so fps is
   read from the 10 s hitch windows without it:
   | dense | run | radius | fps (hitch windows, POOL) | dense draw ms/frame (level walk) | game thread ms/frame | pool least free of 10752 KiB | stream max / instances |
   |---|---|---|---|---|---|---|---|
   | 1.5 (dev DLL) | `20261215-124125` | 75 | 115.3-116.0 | - | - | (game pool only) | - |
   | 2.5 | `20261215-124510` | 125 | 115.5-116.0, 1% low 85-100 | 0.58 | 4.71 | 7645 | 1977 KiB / 36151 |
   | 3 | `20261215-125428` | 150 | 115.8-116.0, 1% low 92-103 | 0.66 | 4.78 | 7190 | 2091 KiB / 38241 |
   | 4 | `20261215-130035` | 200 | 115.6-116.0, 1% low 85-103 | 0.67 | 4.98 | 5663 | 2550 KiB / 46644 |
   (lifted draw in 0057: 4.2 ms at x2.5, ~97 fps level.) All hold the 116/s present rate; cost is no longer the limit. Two probe
   samples per run read 0 KiB / 1 node: the probe's torn read of the list (0057), never an empty pool. The `loaded` shots of 1.5 / 2.5 /
   3 / 4 differ little at that camera; x3 adds 6 % instances to x2.5 (far grass fades), x4 22 %. Cap set to 3: x3's u16 list-count
   margin is x2.5's; x4 needs a fully grassed map (Gaur Plain, no fixture) measured first.
   Settings: tests/ini/reference.ini + `-DebugMode -Set xc1de.fps=120,xc1de.grass_distance=4,xc1de.grass_probe=1,
   xc1de.grass_dense_max=N,prof.sample_hz=250` (1.5 run: without the last two), `-Exe F:\Games\XB\work\measure\grass-pool\xc1de_boot.exe`.

5. [measured, review 3.1] Whole-X clean judgement at each teardown (X0's pool node at X0+0x2000 free and 0x380000 again, and each
   set block one free node): pool_grass.tt, test exe, x2.5, run `20261215-135408`: 3 teardowns (title return, 2 area changes), all
   from main+0x67d834 (the return of `bl 0x6d9470` at 0x67d830, the owner's release f_710067d800), all "every cell back", the set
   free and reused by the next X 150 ms later. No teardown from the ctx path (0x67c798) or 0x7425a0 / 0x742a40 occurred; none judged
   unclean, so no set is lost per title return. The game's free f_71006a0970 (read in the lift) merges a freed node into its free
   physical predecessor (+0x40) and its free successor (+0x38) into it, zeroing the absorbed header: the lowest header survives, so
   X0+0x2000 of full size and free means all of X0's pool is back.

6. [read in code, the install's lift and main_ns2.bin, re-brief leg] W's storage and the GPU heap: fn 0x775bb0 (x0 = W, w1 = size)
   writes [W] = size, [W+4] = size / 2 and has fn 0x75b6f0 allocate into the buffer object at W+0x18: above 1 KiB from the game's heap
   fn 0x9bc9a0 with the heap id u32 main+0xc10130 (kind 7) for sizes under u32 main+0xbf752c (0x4000), else u32 main+0xc1012c (kind
   6); fn 0x770bd0 turns it into a GPU address as ptr - pool base + nvnMemoryPoolGetBufferAddress of the allocator object's kind-6 pool
   (+0x5c88, base +0x5ca0). That pool is made (main+0x76f270..0x76f2ac, fn 0x75ab80, flags 0x24) from fn 0x9bd130 / 0x9bd190 of the
   same heap id (its base and size), so it covers the heap whatever its size. The heaps are made once by fn 0x75b2a0 (x0 = a config
   of u32 sizes on the stack of fn 0x75f2d0, one direct call main+0x75f374): a parent of their sum + 0x20000, then each child; the
   one of u32 [x0+8] = 0x7200000 (114 MiB, the immediate `mov x9, #0x7200000` at main+0x75f358) gets its id stored at main+0xc1012c
   (main+0x75b468). [x0+12] = 0xa00000 is kind 7's. A heap's record: manager M = [[main+0xbe6af0]], record M + (id - 1) * 0x560, size
   at +0x40, base at +0xb0. W is made per ctx (fn 0x6dd980 from main+0x67c3c4) and freed with it (fn 0x6dda00 from the ctx teardown
   fn 0x67c570). The heap's peak use is not read: its allocator keeps its counts behind a vtable (record +0x30), not traced; the
   survey 0066 owns it. The extra 40 MiB keep the game's own headroom whatever its peak is.
7. [read in code, round 4, kept for a list split later] The draw's list L (x1 of fn 0x6aa520): u16 [L+0x20] is the group's instance
   count; the grid's update fn 0x69f7c0 zeroes it through fn 0x69fa40 each update, and every reader checks it first and passes over a
   group with 0: the frame builder fn 0x6a00c0 (ldrh at main+0x6a0198), the draw itself (main+0x6aa554: returns at once), both submit
   paths fn 0x6a0580 (main+0x6a065c) and fn 0x6a0720 (main+0x6a07dc). W: a frame writes at [W+0x18] + u32 [W+0x10] (its half) + u32
   [W+8] (fn 0x775c50); fn 0x75b6f0's buffer object at W+0x18 (u64 storage, u32 [W+0x20] kind 6/7, 5 = empty: fn 0x75bc60's free
   then only clears it), the GPU address at [W+0x28]. The u16 count: 0x6a88c8 / 0x6aa620.

8. [read in code, xc1de-investigator 2026-12-15, `work\fps120\main_ns2.bin` / `main_ns2_reloc.bin` with `disasm.py`, `bl.py`
   (direct B/BL callers), `ptr.py` (8-byte data pointers + ADRP refs), `xref.py`; lift `F:\Games\XB\build\lift\main`; no game runs]
   **The W bound: N = 1. At most one renderer / ctx / W is ever made in the process, not only alive at once.** The chain, top down
   (addresses are main offsets; "only caller" = the only direct B/BL in .text and no 8-byte pointer in the image unless named):
   | level | made by | held at | once because |
   |---|---|---|---|
   | root process (0x1b0, vtable sym 0xbcd3e0) | 0x9b6f00 (ctor 0x9b6bb0) | - | 0x9b6f00's only caller 0x9c6a00 in the engine run 0x9c6760 (only caller 0x9b69e0 <- game main 0x71c0 at 0x7314), before its frame loop 0x9c6a0c..0x9c6a2c; no branch returns above 0x9c6a00 |
   | parent process (0x1a8, vtable 0xbccc38) | 0x9a8d20 (ctor 0x9a8b40) | - | only caller 0x9b6e20 in the root's init handler 0x9b6da0 (vtable slot +0x70), which sets state [+0x4c] = 2 right after (0x9b6e2c) |
   | framework (0x278, vtable 0xbccad8) | 0x9a8c48 (ctor 0x9a7040) | - | only reached from the parent's init slot 0x9a8c30 (data 0xbccca8), which ends in 0x9af4b0 (state 2) |
   | app ("title", 0x680, class vtable 0xb81830; base ctor 0x4980) | creator 0x500 | registry 0xbf0010 = {"title", 0x500}, {"title_melia", 0x5d0}, {0} | creators are named only by the registry (data 0xbf0018 / 0xbf0028); 0x9a7de0 copies each into a 0x70 entry (+0x50) in [fw+0x208]; entry+0x50 is called only in the framework's init slot 0x9a76e0 (0x9a793c: entry[0] when bit 3 of [0xc25c50] is set, which 0x59a0 always does via 0x9a7630(reg, 1); 0x9a79d8: the entry named by `-app <name>`), which then tail-calls 0x9af4b0 (state 2). The process dispatcher 0x9af220 calls slot +0x70 only in state 1 (0x9af40c..0x9af418). `-app` comes from nn::os::GetHostArgc/Argv (0x7208..0x7238), which this runtime does not implement (dispatch.cpp ~463: returns 0), so no args, one app. |
   | component table [app+0x238] (vector) | 0x7bc0 from 0x4c20 | [[app+0x238] + i*8] | 0x4c20's only caller 0x55c0 = app update 0x5480 in state [app+0x200] == 0, which sets 1. States only move forward: 0 -> 1 (0x4c20) -> 2 (owner+0x38 != 0, 0x56a0) -> 3 -> 4 (0x5480), 4 -> 5 -> 6 -> 7 -> 8 -> 9 -> 10 (shutdown, 0x5180). Nothing else writes [app+0x200] (the scan's other +0x200 store, 0x3b54, is a render object from 0x652f70). 0x7bc0: table[i] = factory[i](heap 4, i) for the vector the app fills through vtable +0x90 (0x440 -> 0x46de0, 0x47be0 pushed first) |
   | H, component 0 (0x1a0, vtable 0xb83af8; ctor 0x38cf0, factory 0x47be0 sets class id u32 0xbf0078 = i; slot 10 0x39820 sets it -1) | 0x47be0 | table[0] | one factory call per table build. H's lifecycle slots, each driven by one loop over the table: +0x18 init 0x39350 (loop 0x7d20, only from 0x4c20 at 0x4f78), +0x38 0x39470 (0x7e20 from 0x4fa0), +0x40 0x39640 (0x7ea0, state 2), +0x48 0x397b0 and +0x30 release 0x39410 (0x7f20 / 0x7da0, state 7), +0x50 then delete +0x10 (0x7c80, state 9). Getter of H's owner: 0x4b20 (class check vs 0xbfc3d0, returns [H+8]) |
   | owner O (0xe50, vtable sym 0xbcc108; ctor 0x99b120, factory 0x99ce50; refcount u32 [O+0x10]; ctor stores `this` in the global 0xbfb4a0, dtor clears it) | 0x99ce50 at 0x393b8 in H init 0x39350 | [H+8] | H init runs once (above). O+0x38 = 0 at construction (0x99b168) |
   | renderer handle (0x18, vtable 0xbb9458, deleting dtor 0x653b80 -> 0x653b20) | job 0x653d50 (fn ptr only at data 0xbe3500, loaded only by 0x653d10 at 0x653d28; 0x653d10's only caller 0x393f4 in H init) | [O+0x38] (0x653da0) | the job returns at once if [O+0x38] != 0 |
   | renderer (0x3b40, vtable 0xbb9f58; ctor 0x675c50, dtor 0x6768e0, deleting 0x676e70) | 0x653ab0 (only caller 0x653d9c) | [handle+0x10] (0x653b08) | 0x675c50's only caller 0x653b04 |
   | render ctx (0x3b8; ctor 0x67c320, teardown 0x67c570) | 0x675c50 at 0x676648 (straight line, no loop) | [renderer+0x88] (0x676658) | 0x67c320's only caller 0x676648 |
   | S (0x18; maker 0x6dd980, free 0x6dda00) | 0x67c320 at 0x67c3c0 | [ctx+8] (0x67c3c8) | 0x6dd980's only caller 0x67c3c0 |
   | W (0x30; ctor 0x775b70, storage init 0x775bb0 with size u32 [0xbf60d8]) | 0x6dd980 at 0x6dd9c4 / 0x6dd9dc | [S+0x10] (0x6dd9c8) | one per S; the other 0x775bb0 / 0x775b70 callers (0x728f40, 0x7344a0, 0x741840 x2, 0x7a7f80) init their own fresh objects with other sizes |
   Teardown (only at app shutdown): app state 7 -> 0x7da0 -> H slot +0x30 0x39410: --[O+0x10], at 1 O's secondary-base deleting
   dtor ([O+8] vtable +8, 0x99b710) -> dtor 0x99b500 -> 0x99b560 queues job 0x99bac0 (fn ptr data 0xbe6760) -> deletes [O+0x38]
   through its vtable +8 and **clears [O+0x38]** (0x99bae8) -> handle dtor 0x653b20 deletes [handle+0x10] (renderer vtable +8,
   0x676e70) -> 0x6768e0 -> 0x67c570 (at 0x67693c, ctx = [renderer+0x88]) -> 0x6dda00 (at 0x67c634, S = [ctx+8]) frees W. Nothing
   re-makes the renderer afterwards: O is gone, H init does not run again, the app goes on to states 8-10.
   Unproven, small: (a) that the queued job 0x653d50 runs once per queueing (0x9b31a0 not read; a second run is a no-op through
   the guard anyway); (b) that no code reaches H's +0x18 slot except the 0x7d20 loop (a scan of `ldr x8,[x8,#0x18]; blr x8` within
   40 instructions of a `[#0x238]` load found only allocator frees in 0x4e8ac0, 0x4e9340, 0x637408, 0x641068); (c) the `-app` path
   (two apps, so two W) needs host args, which neither the console's retail boot nor this runtime gives. Consistent with
   [measured] run 20261215-182128: one distinct W over a title return and 3 area changes.

## Root cause
0057's design could see X only at the effect renderer's frame begin (the draw thunk main+0x653c10, the one hook it had), so X's
construction, rebuild and teardown were guessed from its free list and arena layout, and the dense cap was decided at the area's
radius write before any of that was known. Every review finding of 0057 (rounds 1-3) was one of those guesses: a rebuild missed or
misread, a set released by a frame count while the old grid could still hold cells in it, a refused X never retried, a ring written
before the X it meets was linked. X's constructor f_71006d8920 and teardown f_71006d9470 are function entries reached by direct calls
only (Evidence 1), so only an entry hook site in the lifted code (a re-lift) can see them.

## Fix
Done (xc1de/src/features/fx_arena.cpp rules 6-8, fx_arena_rules.h `PoolBook` / `Reserve` / `reserve_fits` / `dense_ok`; leg of the
re-brief from 080dc7a, commit dd3ada8):
- **Setting `[memory] grass_extra_mb`** (keys.tsv / key-docs.tsv; a setting, not a debug key). Default 0: nothing reserved, no hook
  registered, no log line (a default install is dev's; with `grass_dense_max` > 1.5 one I line says the ring stays at 1.5x and why).
  Above 0 it is a budget: the dense ring needs 36 MiB (`kNeed`, round 9: 2 block sets x 7 MiB + the GPU heap 22 MiB larger: kMaxStreams = 1 W x 18 MiB + 4 MiB; was 54 / 40); a smaller value,
  a kernel region that would keep < 1 GiB after the sets, a code word not as expected or a function not lifted: nothing reserved, one
  W line. Replaces the branch's `[xc1de] grass_pool` key (removed).
- **Reserved all at once as the game makes its heaps** (`heap_hook`, entry hook site `710075b2a0` on the heaps' creator fn 0x75b2a0,
  one direct caller main+0x75f374): the sets first (one `alloc_kernel` of 2 x 7 MiB), then u32 [x0+8], the GPU heap for large buffers,
  0x7200000 -> +40 MiB, then the lifted creator, then the heap's size read back from its record (fn 0x9bd190's lookup: id u32
  main+0xc1012c, manager [[main+0xbe6af0]], record + 0x40). Only with both: the sets enter `PoolBook::reserve`, kStreamSize
  (0x1800000) is written to main+0xbf60d8 for W, one I line with the total. Sets refused: heap and stream untouched. Heap not larger:
  stream untouched, the sets unused (bump allocator, no free), W line. An exe without the site reserves nothing (the ring 1.5x).
- **Stream storage: option (b), the game's heap made larger where it is created** (Evidence 6). (a) was not taken: W's storage must lie
  in an NVN memory pool (fn 0x770bd0 turns it into a GPU address from the kind-6/7 pool's base), so our own storage would need a pool
  of its own plus hooks on W's creation and teardown (W is made per ctx, 0x6dd980 / 0x6dda00). (b) is one hook at boot, and the NVN
  pool over that heap is made from the heap's own base and size (main+0x76f270..0x76f2ac), so it follows. Heap extra = 2 renderers'
  larger stream (18 MiB each) + 4 MiB: the game keeps all of its own headroom. `stream_check` keeps only the [W+4] room check.
- **Sets: 2, reserved up front** (`rules::kPoolSets`): the most X alive at once in every run was 1 (each area change tears X down
  ~150 ms before the next is constructed: runs 124510, 133817, 135408), + 1. No sets made on demand.
- **Count guard removed** (grass_draw.cpp / .h back to dev; `list_count_high`, `count_draws`, `draw_nothing`, `armed()`,
  `kListCountGuard` and their tests gone). The u16 count stays unguarded: the cap 2.5 is a debug key, "measured in Colony 9 only (36k
  of 65535 per call at x2.5)" (gfx_ns2.cpp kGrassDenseMax, key-docs); 0056's brief carries the full-grass precondition (filed on dev).
- **Kept from rounds 1-4**: the hooks and the teardown order (clean judged before `g_dtor`, released after), whole-X clean (X0's pool
  + each block, +0x40 == 0 too), kept sets never reclaimed with the one fallback W line, the cap 2.5, `bare` erase at construct. The
  hooks do nothing until everything is reserved.
- Rule 8 = `rules::dense_ok(reserved, stream ours, PoolBook)`: reserved, the constructor hook has run, every X alive holds a set.
  gfx_ns2.cpp `grass_dense_cap()` reads the key once and the answer live (no longer frozen at its first call), the watcher re-applies
  the ring on each `dense_epoch()` change.
- `xc1de/sites/sites-main.txt`: `entryhook 710075b2a0` added beside 71006d8920 / 71006d9470. Test exe `F:\Games\XB\work\measure\
  grass-pool\build.py` patches c_001d.cpp too.

Rounds 1-4 (superseded by the re-brief where they differ; the count guard and the on-demand sets are gone):
Done (xc1de/src/features/fx_arena.cpp rules 6-8, fx_arena_rules.h `PoolBook` / `dense_ok`; written from feature/grass-pool @c83c5b2,
not merged):
- `xc1de/sites/sites-main.txt`: `entryhook 71006d8920` (constructor) and `entryhook 71006d9470` (teardown).
- Constructor hook: runs the constructor, checks the fresh free list (head = tail = X0 + 0x2000, one free node of 0x380000), then
  appends a set (2 blocks of 0x380000, zeroed header, own physical chain) at the tail, as the game's free does. A free set, else a new
  one from the kernel region (made on demand, at most 4; an exe without the sites reserves nothing).
- Teardown hook: X's set is judged as the teardown begins (clean = each block a single free node of its full size; the grid freed its
  cells before releasing X, Evidence 2) and released after the lifted teardown has returned (no constructor on another thread can take
  and rewrite the set while X's list still links it). The teardown f_71006d9470 touches no node (read in the lift: it finalizes X's lock
  objects at X+0x18..0x110 through 0x76e500 / 0x76da10 / 0x76e4c0 / 0x76d9e0, frees X0 via 0x9bca60 and clears [X+0x7168], [X+0x71f0],
  [X+0x7260]). An unclean set is kept out for good, never reclaimed (review 2.1: a late free appends to [X+0x128] of the dead X, which
  an X built at the same address owns). No kRetireFrames, no frame-begin scan of free lists for the sets, no rebuild detection.
- Rule 7: the frame instance stream 0x600000 -> 0x1800000 (main+0xbf60d8) at install after the code / value / pointer checks (as
  0057), and only when `[xc1de] grass_dense_max` > 1.5 (`kDenseConsolePool`, fx_arena.h): a default install keeps the game's pool and
  6 MiB stream, no hooks, no sets (review 2.2; W's storage comes from the allocator object at [main+0xbe35d8] through fn 0x770bd0,
  its headroom not read). Each new W drawn is checked once (u32 [W+4]); a short one turns the dense ring off for good (E line).
- u16 count guard (review 2.3): grass_draw.cpp's entry hook on 0x6aa520 sums each call's instances over both cell lists (32-bit sum of
  the cells' u16 counts, every call, native or lifted); at >= `kListCountGuard` (60000 of 65535) `list_count_high()` logs a W line and
  turns the dense ring back to 1.5x for the session (rule 8's `count_ok`, through the dense epoch / grass watcher). Without the native
  draw armed (`native_grass_draw = 0`, no FMA) the guard does not run; the cap is a debug key until 0056.
- Review 3.1: "clean" at teardown is all of X: X0's pool back (node X0+0x2000 free, size 0x380000) as well as the set's blocks,
  judged before `g_dtor` (X0 readable). An unclean teardown keeps the set out and logs the caller (lr) and which part was in use.
- Review 3.2: a dense draw call whose two lists hold >= `kListCountGuard` instances is not drawn (`rules::count_draws`; the hook
  returns it handled, nothing written) besides turning the ring back to 1.5x; each call is judged on its own count.
- Review 4 (@ 080dc7a): (1) `dense_ok` also needs `xc1de_grass_draw::armed()` (the 0x6aa520 entry hook registered: the count guard
  lives there; native_grass_draw = 0, no FMA or another build keep the ring at 1.5x). (2) A call at the guard draws nothing:
  `rules::draw_nothing` writes u16 [L+0x20] = 0, the state the grid's update leaves for a group with nothing visible (fn 0x69f7c0 ->
  0x69fa40 zeroes it each update); the readers of L read in the lift check it first and pass over the group (builder 0x6a00c0 at
  main+0x6a0198, the draw itself at 0x6aa554, submit paths 0x6a0580 at 0x6a065c and 0x6a0720 at 0x6a07dc); W untouched. (3) The guard
  runs only when `dense_extended()` (cap > 1.5 and the stream ours): a default install's draw hook is as on dev. (4) `stream_check`
  also requires W's storage: fn 0x775bb0 writes [W] = size, [W+4] = size / 2 and has fn 0x75b6f0 allocate into the buffer object at
  W+0x18 (u64 storage from the game's heap fn 0x9bc9a0 above 1 KiB, u32 [W+0x20] kind 6/7), fn 0x770bd0 maps it ([W+0x28]); a frame
  writes at [W+0x18] + [W+0x10] + [W+8] (fn 0x775c50). So [W] >= kStreamSize, [W+0x18] != 0 and all kStreamSize bytes mapped, else
  one W line and the ring stays at 1.5x; an I line once with the storage. The heap exposes no free size read here: not logged.
  (5) `set_clean` also requires +0x40 == 0: the free fn 0x6a0970 merges into the lower node, whose +0x40 it never writes (only the
  next node's, main+0x6a099c / 0x6a09f8), and the split fn 0x6a1030 writes +0x40 only of the remainder and the node after it, so a
  block's first node keeps +0x40 = 0 for the set's life. (6) Kept sets still never reclaimed (decision); one W line once when an X
  finds no set while sets are kept (`dense ring fallback to 1.5x: no block set left ... N of 4 sets kept out for good`).
- Rule 8, `dense_ring_ok()` = extension in place and the count guard armed and the stream ours and no list near the u16 count and
  the constructor hook has run and every X alive holds a set.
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
- **Re-brief leg (@ dd3ada8; the run labels `386bf2d, dirty`: the DLL was built from that tree before the commit):**
  - Unit: `xc1de_fx_arena_rules_test` OK (0 failed): `pool_reserve_all_or_nothing` (no base -> no set, a budget short of 54 MiB /
    0 / negative / a kernel region short of the headroom -> no reservation), `pool_cap_gate` (nothing reserved, the stream not ours,
    no hook -> 1.5x), the lifecycle tests on reserved sets, `pool_kept_stays_kept` extended to every set kept -> 1.5x. Before: they
    do not compile at 080dc7a (no `PoolBook::reserve`, `Reserve`, `reserve_fits`).
  - Game, before: dev DLL run `F:\Games\XB\work\sandbox\grass-pool-hooks\runs\20261215-124125` -> check FAIL (no `reserved`
    line, no set appended, radius 75).
  - Game, after: pool_grass.tt, test exe (sites 71006aa520, 71006d8920, 71006d9470, 710075b2a0), x2.5:
    `...\runs\20261215-142552` agent-run PASS (37630 frames, 0 errors, hitch window 115.8 fps, 1% low 89.0), check PASS: `reserved 54
    MiB: 2 cell pool block sets ... and the GPU heap 114 -> 154 MiB for the 24576 KiB instance stream` at 7.5 s (before any X),
    radius 125 in all 100 judged lines, pool empty 0 samples, least free 7641 KiB of 10752, stream max 1979 KiB of 12288 (36196
    instances); both area changes: X torn down from main+0x67d834 clean, the set free and taken by the next X; no W line of the pool.
    Settings (summary.json, off their defaults; ini tests/ini/reference.ini): memory.grass_extra_mb=96, xc1de.fps=120,
    xc1de.grass_distance=4, xc1de.grass_probe=1, xc1de.grass_dense_max=2.5 (-Set), debug.enabled=1.
  - **Pending (game runs held by the main session while the user plays):** (1) no-site smoke, the install's exe, default settings:
    `agent-run.ps1 -Seconds 60` (expect PASS, no `grass pool` line, error count as dev); (2) test exe, `-DebugMode -Set
    memory.grass_extra_mb=0,xc1de.grass_distance=4,xc1de.grass_dense_max=2.5,xc1de.grass_probe=1 -Seconds 120` on film-0027 (expect
    the one I line `grass_extra_mb = 0: nothing reserved, so ... holds the dense grass ring at 1.5x`, radius 75, no hook line).
- check.ps1 ok (@ dd3ada8).
- Rounds 1-4 (earlier code, kept for the record):
- Unit: `xc1de_fx_arena_rules_test` (`cmake --build build/rt --target xc1de_fx_arena_rules_test`), eight new `pool_*` scenarios, one
  per failure case of 0057's review rounds: no hook -> no cap; a set free exactly at teardown and reused by the next X at once (no
  retire delay); two X alive; an unclean set kept for good; sets exhausted / no memory -> cap falls back while that X lives; a list not
  fresh; the constructor over a live X (never two sets); stream / extension gate. OK (0 failed). Before: they do not compile on dev
  (no PoolBook; the frame-begin inference had no testable function).
- Game: `py -3 tests/tt/grass_pool_check.py <run> 125` over `tests/tt/pool_grass.tt` with the test exe
  (`F:\Games\XB\work\measure\grass-pool\build.py`: sites 71006aa520, 71006d8920, 71006d9470 patched into the install's lift).
  - Before (dev DLL @ e487ede): `F:\Games\XB\work\sandbox\grass-pool-hooks\runs\20261215-124125` -> agent-run PASS, check FAIL
    (no extension, no set appended, dense radius 75 in all 211 probe lines).
  - After (@ 360a69e, x2.5): `...\runs\20261215-124510` -> agent-run PASS (0 errors, 38163 frames), check PASS: radius 125 in all 100
    judged lines, pool empty 0 samples, least free 7645 KiB of 10752, stream max 1977 KiB of 12288 (36151 instances); both area
    changes: X torn down, its set free again, the next X constructed with the same set 150 ms later; no set kept out, no fallback.
    Also PASS at x3 (`-125428`, radius 150) and x4 (`-130035`, radius 200).
  Settings: tests/ini/reference.ini + `-DebugMode -Set xc1de.fps=120,xc1de.grass_distance=4,xc1de.grass_probe=1[,xc1de.grass_dense_max=2.5,prof.sample_hz=250]`.
- Without the sites (the install's exe, what players get before the re-lift), @ 21f09b6: smoke `...\runs\20261215-130828`
  (`agent-run -Seconds 60 -DebugMode -Set xc1de.grass_distance=4,xc1de.grass_dense_max=3`) PASS, 0 errors (dev run 124125: 0 errors
  too); only the install line, no hook line. And pool_grass.tt on the install's exe cut at 240 s (POOL
  section only; agent-run reports FAIL for the missing testtools result of the cut script, 0 errors, no crash): `...\runs\20261215-130942`:
  `dense ring cap 1.5x (until X's constructor hook has run ...)`, radius 75 in all 136 probe lines, pool empty 0 samples, no hook line.
  Settings: reference.ini + `-DebugMode -Set xc1de.fps=120,xc1de.grass_distance=4,xc1de.grass_probe=1,xc1de.grass_dense_max=3`.
- Review round 2 (@ 2c772a9): unit test OK (0 failed; `pool_reclaim` became `pool_kept_stays_kept`, new `pool_count_guard`).
  pool_grass.tt, test exe, x2.5: `F:\Games\XB\work\sandbox\grass-pool-hooks\runs\20261215-133817` agent-run PASS (0 errors, 37899
  frames, 116 fps), check PASS: radius 125 in all 100 judged lines, pool empty 0 samples, least free 7639 KiB, stream max 1969 KiB
  (36011 instances); 3 teardowns all clean, the set reused each time; no count-guard line (Colony 9 stays far below 60000).
  Settings: reference.ini + `-DebugMode -Set xc1de.fps=120,xc1de.grass_distance=4,xc1de.grass_probe=1,xc1de.grass_dense_max=2.5`.
  No-site smoke, install exe, no cap key: `...\runs\20261215-134446` PASS, 0 errors; log `grass_dense_max = 1.5: the game's 3584 KiB
  cell pool and 6144 KiB instance stream`, no stream write, no hooks. Settings: reference.ini + `-DebugMode -Set
  xc1de.grass_distance=4,xc1de.grass_probe=1`. (agent-run labels both runs `fba39f6, dirty`: the DLL was linked from the tree that
  became 2c772a9 before it was committed.)
- Review round 3 (@ 25ee327): unit test OK (0 failed; `pool_count_guard` extended with `count_draws` at guard-1 / guard / 65535 /
  past the u16). pool_grass.tt, test exe, x2.5: `F:\Games\XB\work\sandbox\grass-pool-hooks\runs\20261215-135408` agent-run PASS
  (0 errors, 37673 frames, 116 fps), check PASS: radius 125 in all 100 judged lines, pool empty 0 samples, least free 7646 KiB, stream
  max 1968 KiB (35989 instances); 3 teardowns from main+0x67d834, all "every cell back", set reused; no guard line. No-site smoke,
  install exe: `...\runs\20261215-140035` PASS, 0 errors, `grass_dense_max = 1.5` line, no hooks. Settings: reference.ini +
  `-DebugMode -Set xc1de.fps=120,xc1de.grass_distance=4,xc1de.grass_probe=1,xc1de.grass_dense_max=2.5` (smoke: `-DebugMode -Set
  xc1de.grass_distance=4,xc1de.grass_probe=1`). (agent-run labels both `fc8a1fd`: the DLL was linked before the commit 25ee327; the
  new log lines show it is the round-3 code.) check.ps1 ok.
- check.ps1 ok.

## Diagnostics added
- `[xc1de] grass_probe` (existing, 0037): extended with the pool-block count and the instance-stream high-water (from 0057). Promoted
  as is (key-docs).
- `[xc1de] grass_dense_max` (debug key, kDebugKeys): the ring past 1.5x until 0056 makes it a setting. Documented in keys.tsv /
  key-docs.tsv; 0056 replaces it.
- Log lines of the hooks (`grass pool: X ... constructed` / `torn down`, first 40): state changes, kept (I/W level, rate-limited).
- The reservation's lines (install I line with the need, `reserved N MiB` I line, a W line for each way nothing is reserved): kept.
- Removed this leg: the count guard's W line and `[xc1de] grass_pool` (replaced by the setting `[memory] grass_extra_mb`).
- Test-only: `F:\Games\XB\work\measure\grass-pool\` (the patched exe with the four sites, not in the repo); obsolete after the re-lift.

## Verify steps
Needs a re-lift with the new sites (`xc1de/sites/sites-main.txt`: 710075b2a0, 71006d8920, 71006d9470; with 0060's 71006aa520).
Debug mode on, `[xc1de] grass_distance = 4`, `grass_dense_max = 2.5`, `[memory] grass_extra_mb = 96`:
1. Start the game: the log has `grass pool: reserved 36 MiB ... the GPU heap 114 -> 136 MiB` before the title screen.
2. Load Colony 9 outskirts: `X ... constructed: the block set ... appended` and `dense ring cap 2.5x`; the tall grass reaches
   visibly farther than with `grass_dense_max = 1.5`, without holes while walking and turning.
3. Title screen and load again: `torn down ... free again`, then `constructed` again; no `kept out for good`, no crash.
4. `grass_extra_mb = 0` (the default) with `grass_dense_max = 2.5`: one line `nothing reserved, so ... holds the dense grass ring at
   1.5x`; grass as before. Without debug mode / both keys at default: no `grass pool` line at all.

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
- 2026-12-15 (xc1de-feature): implemented from dev with pieces of feature/grass-pool @c83c5b2 (not merged): entry hook sites
  71006d8920 / 71006d9470 (confirmed function entries, direct calls only), PoolBook rules + 8 unit tests, sets made on demand and
  released at teardown when clean, stream 24 MiB, cap from the hooks. Test exe `F:\Games\XB\work\measure\grass-pool\build.py`.
  Runs: before FAIL / after PASS (x2.5, x3, x4), no-site run stays 1.5x. Re-measure with the native draw: cost no longer limits; cap
  set to 3 (x4 waits for a fully grassed map's u16 count). Not taken: free_kernel_tail (no up-front reservation any more).
- 2026-12-15 13:14: status in-progress -> fix-ready
- 2026-12-15 (main session): review round 1 (`/code-review medium dev...feature/grass-pool-hooks`): five important findings. Fix
  each or argue it away here with evidence (file:line, a run):
  1. `fx_arena_rules.h` ~501 `PoolBook::construct`: an X put in `bare` (no set free) is never taken out of it when a later
     construction at the same address gets a set (only `release()` erases from `bare`, and `pool_constructed` calls it only when
     `set_of(x) >= 0`). `dense_ok()` then stays false for the session. Fix: `bare.erase(x)` at the top of `construct()` (or always
     release before construct); add the case to `fx_arena_rules_test.cpp`.
  2. `fx_arena.cpp` ~401 `pool_torn_down`: a teardown that finds cells still in use marks the 7 MiB set kept for good; with 4 sets and
     no free in the kernel region, a few such teardowns use them all up (ring falls back to 1.5x, 28 MiB leaked). The ctx teardown
     path (0x67c794) is documented as not freeing the grid's cells first. Measure how often each caller path reaches the hook unclean
     (title return, area change, the untraced 0x7425a0 / 0x742a40); if it happens in play, defer the clean check until the cells are
     freed or reclaim a kept set once its X0 is gone, instead of keeping it forever.
  3. `fx_arena.cpp` ~404 `dtor_hook`: the set is freed in `pool_torn_down` *before* the lifted teardown runs (returns 0 after), so a
     constructor on another thread can take the set and memset its headers while the old teardown still walks that free list. Run
     the teardown first (call the original as `ctor_hook` does via `g_ctor`) and release after, or keep the set busy until it
     returns. Also note which threads the two hooks ran on in the runs.
  4. `fx_arena.cpp` ~320 `make_set`: sets come from the same no-free kernel region as the fx arena blocks; up to 28 MiB can leave
     the arena unable to grow. Check the region's budget (64 MiB reserved + arena growth + sets) and either reserve the sets at
     install beside the arena blocks or refuse a set when the arena's headroom would drop below what it needs; log the numbers.
  5. `gfx_ns2.cpp` ~1135 `kGrassDenseMax` = 3: the u16 instance count (0x6a88c8 / 0x6aa620) is unguarded at run time and Gaur Plain
     is unmeasured. Default stays 1.5 (debug key), but add a run-time guard (list count near 65535 -> ring back to 1.5 via the
     existing epoch/watcher) or keep the cap at 2.5 until a full-grass map is measured.
- 2026-12-15 13:17: status fix-ready -> in-progress
- 2026-12-15 (xc1de-feature): review round 1 fixed. (1) `PoolBook::construct` erases x from `bare` first; test `pool_bare_again`.
  (2) `PoolBook::reclaim(set_clean)` frees a kept set once all its nodes are back, called at every constructor hook; test `pool_reclaim`.
  Frequency measured: in `pool_grass.tt` (title return + 2 area changes, 4 teardowns) every teardown found its set clean; the untraced
  callers 0x7425a0 / 0x742a40 did not occur, and reclaim covers them if they do. (3) `dtor_hook` runs the lifted teardown first
  (`g_dtor`, thread_local guard as the ctor hook) and releases the set after it returns. Both hooks ran on one thread (guest-83) in the
  run, so the race was not seen, only made impossible. (4) RT `mem::kernel_free()` (MODIFICATIONS.md); `make_set` refuses when the
  region would keep < 1 GiB, and logs region left before/after (run: 4030 -> 4023 MiB; install blocks 64 MiB + 4 sets 28 MiB are 2% of 4 GiB).
  (5) Not guarded at run time (count lives in the lifted lists, no cheap hook): `kGrassDenseMax` back to 2.5 until a full-grass map is
  measured; x3/x4 numbers stay in the comment. Runs @ fixes: test exe x3 requested -> clamped 2.5, radius 125:
  `F:\Games\XB\work\sandbox\grass-pool-hooks\runs\20261215-131942` agent-run PASS (0 errors, 116 fps), check PASS (set linked, torn down
  free, reused; stream max 1966 KiB, 35950 instances). No-site smoke (install exe, `-DebugMode -Set xc1de.grass_distance=4,xc1de.grass_dense_max=3`): `...\runs\20261215-132856` PASS, 0 errors. Unit test OK, check.ps1 ok.
- 2026-12-15 13:30: status in-progress -> fix-ready
- 2026-12-15 (main session): review round 2 (`/code-review medium`, on d2f16a1): four important findings. Two rounds with real bugs:
  this leg runs on Opus. Main-session direction per finding:
  1. `fx_arena_rules.h` ~87 `PoolBook::reclaim`: a kept set can be reclaimed while its blocks sit in a live list. The game's free
     (main+0x6a0a3c..0x6a0a64) appends a late-freed node to [X+0x128] of the dead X; if X2 is built at the same address the node is
     in X2's live list, and reclaim then memsets and hands the set to X3 (two lists share a block). **Direction: drop reclaim; a
     kept set stays kept** (round 1 measured no unclean teardown in pool_grass.tt; the cost is a 7 MiB set and a 1.5x fallback, the
     safe side). Remove `pool_reclaim` test or turn it into "kept stays kept".
  2. `fx_arena.cpp` ~683 `install_pool`: the stream goes 6 -> 24 MiB on every default install (grass_pool=1) though the cap stays
     1.5x without debug mode. Find which heap W (fn 0x775bb0) comes from and its headroom; **at least write the larger size only when
     the configured dense cap is above kGrassDenseConsolePool**, so a default install keeps the console's 6 MiB.
  3. `gfx_ns2.cpp` ~1136 `kGrassDenseMax` = 2.5, u16 count unguarded (repeat of round 1 #5). The key is debug-only (default 1.5), so
     this does not reach a default install. If cheap, add a guard where the count is in hand: 0060's native draw (grass_draw.cpp,
     entry hook 0x6aa520, x4 / x5 = cell lists) sees each list's count; at >= ~60000 log once and drop the cap to 1.5 through the
     existing dense epoch/watcher. If not cheap, say why here and record "measure Gaur Plain before raising the default" as a
     requirement in 0056's brief.
  4. `fx_arena.cpp` ~437: `set_clean()` now runs after the lifted teardown, which contradicts rule 6 and may read headers the
     teardown changed. Read f_71006d9470 in the lift: if it writes node headers (u16 +2, +0x1c, +0x38) or frees X0 in a way that
     touches the set, take the clean snapshot before calling `g_dtor` and release after it returns (snapshot before, release after:
     both round-1 #3 and this hold). Make the rule 6 comment match the code.
- 2026-12-15 13:33: status fix-ready -> in-progress
- 2026-12-15 (xc1de-feature, Opus): review round 2 fixed (@ 2c772a9). (1) `PoolBook::reclaim` removed: a kept set stays kept; test
  `pool_kept_stays_kept` (an X rebuilt at the dead X's address never gets the kept set). (2) `install_pool` leaves the stream (and
  hooks, sets) as the game has them unless `[xc1de] grass_dense_max` > 1.5; W's storage traced to the allocator object at
  [main+0xbe35d8] (fn 0x6dd980 -> 0x775bb0 -> 0x770bd0), headroom not measured. (3) Guard added where the count is in hand: grass_draw.cpp
  hook sums both lists per call, >= 60000 -> `list_count_high()` -> ring 1.5x for the session (rule 8 `count_ok`); test
  `pool_count_guard`. "Measure Gaur Plain before raising kGrassDenseMax or the default" stays for 0056. (4) f_71006d9470 read in the
  lift: no node header written, no list walk; the clean snapshot is now taken before `g_dtor`, the release after it; rule 6 comment
  rewritten to match (and the wrong "the teardown walks X's free list" comment removed). Runs: x2.5 test exe 133817 PASS / check PASS,
  no-site default smoke 134446 PASS with the 6144 KiB stream. key-docs / keys.tsv updated, check.ps1 ok.
- 2026-12-15 13:46: status in-progress -> fix-ready
- 2026-12-15 (main session): review round 3 (`/code-review medium`, on b91cb48): two important findings, both edges. Direction:
  1. `fx_arena.cpp` ~301 / ~443 `pool_clean_now`: only the set's own blocks are judged. First fit takes X0's nodes first, so with X0
     cells still held (the ctx teardown 0x67c794 bypasses the refcount) the set looks clean while X's tail [X+0x128] still points
     into it; a later free into the dead X (main+0x6a0a40..0x6a0a50, `str x8, [tail+0x28]`) would then write into the set X2 now
     owns. (That later free would itself be a use-after-free of X in the game, so it may never happen; do not rely on that.)
     **Direction:** judge "clean" as every cell of X returned: X0's pool free as well as the set (still before `g_dtor`, X0 is
     readable then), or the tail [X+0x128] not inside the set. Log which caller path reached the teardown when it is not clean.
     Rerun pool_grass.tt: if the title/area teardowns are now judged unclean (cells abandoned, never freed), record that under
     Evidence with the caller, and say whether a set is lost per title return (then: release anyway only if the abandoned cells
     are provably never freed later, with the code read as evidence).
  2. `grass_draw.cpp` ~536 `list_count_high`: the guard only sets a flag; the same call still draws, and the ring shrinks frames
     later. **Direction:** when the call's count is at or over `kListCountGuard`, skip the draw for that call (return handled,
     no instances written) until the watcher has re-applied 1.5x. A few frames of missing grass in a debug-only mode is the safe
     side. Extend `pool_count_guard` or add a test for the skip.
- 2026-12-15 13:51: status fix-ready -> in-progress
- 2026-12-15 (xc1de-feature, Opus): review round 3 fixed (@ 25ee327). (1) Teardown judges all of X (X0's pool + the set) before
  `g_dtor`, logs the caller; in pool_grass.tt all 3 teardowns came from the owner's release (main+0x67d834) and were clean, so no
  set is lost per title return. (2) A draw call at/over the u16 guard is skipped (handled, nothing written); test in
  `pool_count_guard`. Runs 135408 (test exe, x2.5) PASS / check PASS, 140035 (no-site smoke) PASS.
- 2026-12-15 14:02: status in-progress -> fix-ready
- 2026-12-15 (main session): review round 4 (`/code-review medium`, on 9e81503): six findings. The count guard from rounds 2-3 drew
  three of them. Direction (keep the diff to these; nothing touches a default install except 3, which removes such a touch):
  1. `grass_draw.cpp` ~538: the guard only exists when the native draw hook is armed (native_grass_draw = 0, no FMA, hash mismatch:
     no hook), yet `dense_ok` still allows > 1.5x. Export "grass draw hook armed" from grass_draw and make `dense_ok` require it.
  2. `grass_draw.cpp` ~541: the skip returns handled with L's header/arrays and W as last frame left them, so the GPU draws last
     frame's offsets into a stream half that has been rewritten. On the skip path write an empty result (L's counts zero, as
     run_ab's compare knows L's layout; W untouched), not nothing. Unit-test what can be tested.
  3. `grass_draw.cpp` ~538: the guard (skip + W line) runs on every call, also on a default install (cap 1.5). Apply it only when
     `xc1de_fx_arena::dense_extended()` (or the dense cap > 1.5) holds, so the default path is exactly as before this branch.
  4. `fx_arena.cpp` ~512 (repeat of round 2 #2, headroom not measured): after W is created, verify its backing storage
     (W+0x10 / W+0x18, whichever is base/size; read 0x775bb0) is non-null and covers kStreamSize; if not, `dense_ok` is false and
     one W line says so. If the allocator at [main+0xbe35d8] exposes its free size, log it once.
  5. `fx_arena.cpp` ~280 `set_clean`: also require u64 +0x40 == 0 (the other physical link), matching the header
     `pool_constructed` writes; first confirm in `f_71006a0970` that a fully merged free block has +0x40 == 0 (if the game
     leaves it stale on purpose, record that and judge it the way the free does).
  6. `fx_arena.cpp` ~385, kept sets never reclaimed: **not changed, by decision.** Reclaim was removed in round 2 because it can
     hand out a set still linked into a live list (round 2 #1); the round-3 runs saw every teardown clean (all via 0x67d834). The
     fallback is 1.5x, the safe side. Only addition: one W line when `dense_ok` turns false because no set is left
     ("session fallback to 1.5x: N sets kept").
- 2026-12-15 14:05: status fix-ready -> in-progress
- 2026-12-15 (main session, user decision): **round-4 leg stopped (its code is 080dc7a); re-brief: reserve at install behind a
  memory setting, drop the count guard.** Reason: rounds 2-4 kept adding run-time checks against two unmeasured limits (the
  stream's heap room, the u16 list count) and each check drew new findings (5 of the last 7). The hook lifecycle itself converged.
  The user prefers growing memory up front, gated by a setting, over checking after the fact; a general survey of the game's
  allocator partitions is filed separately (NEW-memory-partitions) and will absorb this mechanism later.
  **This leg (from 080dc7a):**
  1. **Setting** `[memory] grass_extra_mb` (name may change if a better one fits `config/keys.tsv`; a setting, not a debug key;
     default 0 = console budgets, nothing reserved, no hooks act: a default install is exactly dev). When > 0, at install,
     reserve from the kernel region everything the bigger ring needs, up front: the pool sets (how many: the most X alive at once
     seen in the runs, +1; not made on demand any more) and the instance stream's storage. If any part cannot be reserved,
     reserve nothing, log one W line, and the ring stays 1.5x. `grass_dense_max` (debug key) can pass 1.5 only when the
     reservation succeeded; that and the hooks having run are the whole cap rule. Log the reserved total once (I line).
  2. **Stream storage, guaranteed instead of checked:** round 4 found W's storage comes from the game's heap (fn 0x9bc9a0, buffer
     object at W+0x18 via fn 0x75b6f0, mapped by 0x770bd0). Choose the smaller of: (a) give W our reserved storage (a hook at W's
     creation 0x775bb0 / the allocation for W only, if it can be told apart from other writers), or (b) raise the game heap's size
     where it is created so its headroom covers the extra 18 MiB with a margin (find that site; record the heap's size and peak
     use). Record the choice and the evidence in Fix. Then `stream_check`'s storage test can go (keep the [W+4] size check: it
     costs nothing and catches a missed write).
  3. **Remove the u16 count guard entirely:** `list_count_high`, `count_draws`, `draw_nothing`, `armed()` in dense_ok, the guard
     part of grass_draw.cpp (grass_draw.cpp back to dev except what the hooks need, if anything), their tests. Keep the round-4
     L/W layout facts in the issue (Evidence) for whoever builds a list split later.
  4. **Keep** from rounds 1-4: hooks + teardown order, whole-X clean judgement (+0x40 too), kept sets never reclaimed and the
     fallback W line, the cap 2.5, bare erase.
  5. Cap 2.5 stays a debug key, documented as "measured in Colony 9 only (36k of 65535 per call at x2.5)". Add to 0056's brief
     (main checkout, dev): measuring a full-grass map (Gaur Plain fixture) is a precondition for a user-facing setting and picks
     between a fixed cap with margin and a list split.
  Tests: unit tests for the reservation rule (all-or-nothing, cap gate), check.ps1, pool_grass.tt at x2.5 with the test exe and
  the setting on, a no-site smoke with the install's exe and default settings (nothing reserved, no new log lines beyond the
  setting dump), and one test-exe run with the setting at 0 and grass_dense_max 2.5 (ring stays 1.5x, one line says why).
- 2026-12-15 14:14: status in-progress -> in-progress
- 2026-12-15 (xc1de-feature, Opus, re-brief leg @ dd3ada8): `[memory] grass_extra_mb` (budget; 54 MiB needed) reserves at the GPU
  heaps' creation (new entry hook 710075b2a0): 2 pool sets from the kernel region, the GPU heap 114 -> 154 MiB (option b: the NVN
  pool over that heap follows its size; option a would need an NVN pool of our own), then the 24 MiB stream size; all or nothing.
  Count guard removed (grass_draw back to dev), `grass_pool` key removed, round-4 L/W facts in Evidence 7. Run 142552 PASS / check
  PASS; unit OK; check.ps1 ok. Two runs pending (held by the main session): the no-site default smoke and the setting-0 run.
- 2026-12-15 (main session): review round 5 (`/code-review medium`, on 55ab0a6, the memory-setting design): two important findings,
  both small. Direction:
  1. `fx_arena.cpp` ~395 `kHeapExtra` = 2 x 18 MiB + 4 covers two enlarged streams, but the stream size at main+0xbf60d8 is global:
     every W made afterwards is 24 MiB, also for renderers without a set (the fx arena plans for up to `rules::kPool` = 4). Size
     `kHeapExtra` for the most W that can be alive at once (`rules::kPool` x 18 MiB + margin) and update the budget the setting
     asks for (key-docs, the reservation's I line). R_b has ~217 MiB free (0066 survey), so this fits.
  2. `fx_arena.cpp` ~425 `pool_constructed`: an X constructed while `!g_pool_reserved` returns early and never enters `bare`, so
     `dense_ok` can turn true on a later X while this one has only the game's pool. Record every X the constructor hook sees;
     before the reservation it is bare. Unit test for it.
  3. Not a finding, a check to record in Evidence: the 0066 survey (feature/memory-partitions @228f800, issue 0066 Evidence, fn
     0x75b2a0) says G0 = 1318.1 MiB is the sum of its children (170/1024/114/10 MiB) and R_b (1536 MiB) has ~217 MiB free. Confirm in
     the lift that 0x75b2a0 computes G0 from the struct *after* the hook's write to [x0+8] (so G0 grows with the 114 MiB child and no
     sibling is squeezed; a full heap returns NULL silently, 0066 finding 1), and say so in the code comment.
  Runs are on hold (the user is playing): do code, build, unit tests, check.ps1; then report and wait for the go for the two
  pending runs (no-site smoke; test exe with grass_extra_mb=0) plus a pool_grass.tt at x2.5 with the new budget.
- 2026-12-15 (xc1de-feature, review round 5 fixes; no game runs, held): (1) `kHeapExtra` = `rules::kPool` (4) x 18 MiB + 4 MiB = 76 MiB
  (was 40): the stream size word is global, so every W made after it is 24 MiB. The setting's need is now 90 MiB (14 MiB sets + 76 MiB
  heap): `config/key-docs.tsv` / `keys.tsv` say 90 / 76 (a `grass_extra_mb` of 54..89 now reserves nothing; the ini default is 0).
  The GPU heap becomes 114 + 76 = 190 MiB; R_b has ~217 MiB free (0066), so it fits. (2) `pool_constructed` before the reservation
  now records the X as bare (`g_book.construct(x, false)`) and `pool_torn_down` releases it, so a later X cannot turn `dense_ok` true
  while an earlier one has only the game's pool; unit test `pool_x_before_reservation` (OK, 0 failed). (3) Evidence, read in the lift
  (F:\Games\XB\build\lift\main\c_001d.cpp `f_710075b2a0`): the function reads the config struct x0 (x19) after the hook's write: G0 is
  the sum of the words at +0,+4,+8,+12,+16,+24,+36,+44,+52 plus 0x20000 (instructions 0x75b2c8..0x75b2f0 after the call to 0x75b4f0),
  so G0 grows with the +8 child (114 MiB) and no sibling is squeezed; comment added at `kHeapExtra`. Build ok; unit OK; check.ps1 below.
  Pending runs (for the main session's go): no-site default smoke; test exe with grass_extra_mb=0; pool_grass.tt at x2.5 with
  grass_extra_mb >= 90 (the budget changed from 54).
- 2026-12-15 (main session): review round 6 (`/code-review medium`, on 5977756): two findings, for the run leg.
  1. `tests/tt/pool_grass.tt` lines 6-7 and the Verify steps still say `grass_extra_mb=64`; the need is 90 MiB, so nothing is
     reserved. Use 96 everywhere (tt header/run line, Verify steps, any doc example).
  2. `fx_arena.cpp` ~368: the stream size is global and the heap covers `rules::kPool` (4) W's; nothing counts the W's alive.
     **Direction: evidence + a cheap tripwire, no new mechanism:** count the distinct W's alive in `stream_check` (W's are already
     tracked once each); log the high-water once per area change (I line) and one W line if it ever exceeds `kPool`. Record the
     observed maximum from the runs under Evidence (the arena comment says at most 2 X alive; runs saw 1).
- 2026-12-15 (xc1de-feature, review round 6 + run leg, branch @ 2f7e390 + this commit): (1) `pool_grass.tt` header and Verify steps use
  `grass_extra_mb = 96`. (2) `stream_check` counts the distinct W's drawn (`g_w_seen`; an upper bound of those alive): an I line per new W
  ("N distinct so far, high-water M, the heap covers 4"), a W line if N > kPool. Runs (all with the branch DLL, `-Wait`):
  - pool_grass.tt x2.5, test exe, `-DebugMode`, settings memory.grass_extra_mb=96, xc1de.fps=120, xc1de.grass_distance=4,
    xc1de.grass_probe=1, xc1de.grass_dense_max=2.5 (490 s): `F:\Games\XB\work\sandbox\grass-pool-hooks\runs\20261215-182128` PASS, 0 errors,
    `grass_pool_check.py` PASS (reserved 90 MiB, GPU heap 114 -> 190 MiB; set appended by every X constructed, set free after every
    teardown across 3 area changes; probe lines 103; radius 125; pool never empty (least free 7644 KiB of 10752); stream max 1968 KiB of
    12288; hitch mean 111 fps, 1% low 78.5). **W high-water = 1** (one distinct W, the heap covers 4); X alive at once: 1.
  - test exe, grass_extra_mb=0, grass_dense_max=2.5, 90 s: `...\runs\20261215-183056` PASS, 0 errors (grass_dense_max is a debug key: the
    first run without `-DebugMode` is the plain default); with `-DebugMode`: `...\runs\20261215-183416` PASS, line "grass_extra_mb = 0:
    nothing reserved, ... holds the dense grass ring at 1.5x (it needs 90 MiB ...)", no reservation, ring none.
  - no-site smoke, install's exe, defaults, 60 s: `...\runs\20261215-183233` PASS, 0 errors, no pool lines, 116 fps.
- 2026-12-15 18:36: status in-progress -> fix-ready
- 2026-12-15 (main session): review round 7 (`/code-review medium`, on 607d067): three small findings, all fail-closed fixes.
  1. `fx_arena.cpp` ~376 `heap_hook`: a second call of 0x75b2a0 runs unhooked (g_heap_seen) while main+0xbf60d8 still says 24 MiB.
     The lift shows one direct caller at boot, but fail closed anyway: on any later call put the stream size word back to
     `kGameStreamSize` and mark the reservation unusable (`dense_ok` false, one W line) before running the creator.
  2. `fx_arena.cpp` ~347: when the distinct-W count passes `rules::kPool`, also fall back (set the stream-bad state so the ring
     drops to 1.5x) and put the stream size word back to `kGameStreamSize` for later W's, besides the W line.
  3. `fx_arena.cpp` ~339 `stream_check`: W is recorded as seen before `is_mapped`; an unmapped first sight is never rechecked. Do
     the mapped check before recording W (or undo the record on that path).
  No game runs in this leg (the user's meeting): build, unit tests, check.ps1, commit. The 60 s no-site smoke and one
  pool_grass.tt run follow after the meeting, then the final review, merge and install.
- 2026-12-15 (xc1de-feature, review round 7 fixes, no game runs): (1) `heap_hook`: a later call of 0x75b2a0 after a reservation puts the stream
  size word back to `kGameStreamSize`, sets the stream-bad state (ring 1.5x) and logs one W line, then runs the creator. (2) `stream_check`:
  the distinct-W count past `rules::kPool` (new `rules::w_over_budget`) sets stream-bad and writes `kGameStreamSize` back for later W's.
  (3) `stream_check` records W as seen only after `is_mapped` passes. Unit `w_budget` added (OK, 0 failed); build ok; check.ps1 ok.
  Status stays in-progress; the 60 s no-site smoke and a pool_grass.tt run follow after the meeting.
- 2026-12-15 18:40: status fix-ready -> in-progress
- 2026-12-15 (main session): review round 8 (`/code-review medium`, on 8d17849): two findings, both on the W-count tripwire. #1 is a
  regression from the round-7 direction (main session's): `g_w_seen` is a lifetime count of distinct W addresses, so the fallback
  added in round 7 #2 can drop the ring to 1.5x after a few title returns with one W alive. #2: a tripwire can only fire after the
  extra W is allocated, so it cannot prevent the overrun. **Decision: stop detecting, prove the bound instead** (the same lesson as
  the u16 guard):
  1. Revert round 7 #2's fallback: the W count is a diagnostic again (I line with the high-water, W line past `kPool`, no state
     change, no size write-back). Keep round 7 #1 (second creator call) and #3 (mapped check order).
  2. Establish from the lift the most render contexts (each owning one W, [[ctx+8]+0x10]) that can be alive at once: find where
     ctxs are created/held (the acquire f_710067d790, the ctx table or owner list, `rules::kPool`'s origin in the arena comment).
     If a fixed table or a provable maximum N exists, size `kHeapExtra` = N x 18 MiB + margin and say so in the comment with the
     addresses. If no bound can be proven, say so in the issue and stop: the main session decides with the user.
  No game runs (the user is in a meeting); build, unit tests, check.ps1, commit, report.
- 2026-12-15 (xc1de-feature, review round 8, no game runs): (1) The round-7 #2 fallback is reverted: the distinct-W count in `stream_check` is a
  diagnostic only (I line per new W with the lifetime count/high-water, a W line past `kPool`, no state change, no size write-back).
  Round 7 #1 (second creator call fails closed) and #3 (`is_mapped` before the W is recorded) stay. Build ok, unit OK, check.ps1 ok.
  (2) **The bound on W's alive, from the lift (F:\Games\XB\build\lift\main): not proven; what is.** Chain: W = [[ctx+8]+0x10] is made
  only by f_71006dd980 (the object at ctx+8, W via fn 0x775b70/0x775bb0 at 0x6dd9e0), whose only caller is the ctx constructor
  f_710067c320 (c_0019.cpp:58459 calls it from f_7100675c50; ctx stored at renderer+0x88 = 136), whose only caller is the renderer
  constructor f_7100675c50 (only caller f_7100653ab0, 0x3b40-byte renderer, c_0019.cpp:20931), whose only caller is f_7100653d50
  (c_0019.cpp:21163), which makes the renderer only `if ([owner+56] == 0)` and stores it there. So **one W per ctx, one ctx per
  renderer, one renderer per owner object** (guard on owner+56). f_7100653d50 is queued as a job by f_7100653d10 (c_0000.cpp:62769,
  inside f_7100039350, a module's init method reached only through a virtual call / the module table, entries 2157/2158), so the
  number of owner objects, and whether owner+56 is cleared when a renderer is torn down and made again, is not visible statically (no
  direct callers; the vtable lives in data). The count of W's alive is therefore at most the number of owner objects alive (x1 each),
  and I cannot prove that is 1 from the lift. Runtime evidence only: W high-water 1 over 3 area changes (run 20261215-182128). The
  arena comment's "at most 2" is about X (drawing + retiring), not W. `kHeapExtra` stays kPool x 18 MiB + 4 MiB. Stopped here for the
  main session and the user to decide (a vtable scan of the NSO data for the owner's class would settle the owner count).
- 2026-12-15 (xc1de-investigator, W bound, no game runs, lift + main_ns2.bin only): **proven N = 1** (Evidence 8): W <- S <- ctx <-
  renderer <- handle at [O+0x38] <- job 0x653d50 <- 0x653d10 <- H::init 0x39350 (component 0 of the app's table, built once in app
  state 0 by 0x4c20) <- app "title" (one, created by the framework's init 0x9a76e0 through the registry 0xbf0010; `-app` needs host
  args the runtime does not give) <- framework <- parent <- root, each made once in its parent's process-init slot (state 1 -> 2).
  [O+0x38] is cleared only by the owner's teardown job 0x99bac0 at app shutdown, and nothing re-makes the renderer. So one W per
  process lifetime, also across title returns (matches run 20261215-182128). Proposed for the main session: `kHeapExtra` =
  1 x 18 MiB + margin, with Evidence 8's addresses in its comment; keep the W-count I/W lines as the tripwire for the unproven bits
  (a)-(c). Regression check: one pool_grass.tt run with the new size: "W high-water 1", no W line past the budget, `grass_pool_check.py`
  PASS, the GPU heap line 114 MiB + the new extra.
- 2026-12-15 (xc1de-feature, review round 9, no game runs): `kHeapExtra` = `kMaxStreams` (1, own constant, comment cites Evidence 8: app registry
  0xbf0010, H init 0x39350 only from 0x7d20, job 0x653d50 guarded by [O+0x38], W from 0x6dd980) x 18 MiB + 4 MiB = 22 MiB. The setting's
  need is 36 MiB (14 MiB sets + 22 MiB heap): key-docs/keys.tsv updated, GPU heap 114 -> 136 MiB, Fix/Verify say 36 (the 96 in
  pool_grass.tt and Verify stays: >= the need). The W-count diagnostic's threshold is `kMaxStreams` (I line / W line text); the
  `rules::w_over_budget` helper and its unit test are removed (the constant is not in the rules header); `pool_reserve_all_or_nothing`
  now checks the real need (36 fits, 35 does not). Build ok, unit OK, check.ps1 below. No runs; the post-meeting smoke and pool_grass.tt run
  (expect `reserved 36 MiB ... 114 -> 136 MiB`) are pending.
- 2026-12-15 (main session): review round 9 (`/code-review medium`, on f862e27): two findings, no code change.
  1. u16 list count at cap 2.5 unmeasured on a full-grass map (repeat of rounds 1/2/4). **Now measurable:** the `gaur-plain`
     fixture exists (dev 4859512, chapter 4, dense grass). Settle it by measurement in the run leg: one run on gaur-plain at x2.5
     (`-Save gaur-plain`, perf_rotate.tt or a walk, grass_probe on, grass_extra_mb=96) recording the per-call instance maximum of the
     dense draw. Under ~55k: cap 2.5 holds, record it under Evidence and in the gfx_ns2.cpp comment. Over: lower the cap to the
     largest factor that stays under ~55k there, measured.
  2. The gap between `dense_ring_ok()` turning false and the watcher re-applying the radius (~100 ms + next map update): **argued
     away.** A ring larger than its pool only fills in late: 0037 ran radius 150 with the game's pool dry in 39k of 75k samples,
     far cells filled in as others freed, no crash, 115.8 fps (0057 issue lines 29, 144 on c83c5b2; gfx_ns2.cpp:1123). The pool's
     allocator returns no cell when empty; nothing writes past it. No memory at risk, a brief visual delay at most, and only in the
     already-degraded state (every set kept).
  Run leg after the user's meeting (on f862e27 or later): pool_grass.tt x2.5 with grass_extra_mb=96 (expect `reserved 36 MiB`,
  114 -> 136 MiB, W high-water 1), the gaur-plain measurement above, grass_extra_mb=0 with debug (1.5x line), 60 s no-site smoke.
- 2026-12-15 (xc1de-feature, run leg on bb69394 + a comment-only edit in gfx_ns2.cpp; all with `-Wait`, runs under
  `F:\Games\XB\work\sandbox\grass-pool-hooks\runs\`):
  1. pool_grass.tt x2.5, test exe, `-DebugMode`, memory.grass_extra_mb=96, xc1de.fps=120, xc1de.grass_distance=4, xc1de.grass_probe=1,
     xc1de.grass_dense_max=2.5 (490 s): `20261215-200055` PASS, 0 errors, `grass_pool_check.py` PASS: `reserved 36 MiB ... GPU heap 114 -> 136
     MiB for the 24576 KiB instance stream`, `instance stream ... (1 distinct so far, high-water 1, the heap covers 1)` and no W line past it;
     sets appended / freed across the area changes; pool never empty (least free 7642 of 10752 KiB); stream max 1966 KiB of 12288 (35956
     instances); hitch mean 116 fps, 1% low 101.4. **W high-water 1, X alive 1.**
  2. gaur-plain measurement (Evidence 9): fixture gaur-plain (`-Save gaur-plain`, perf_rotate.tt, 200 s), same settings (xc1de.fps=120):
     `20261215-200718` PASS, 0 errors; the area is ma0301 after the first load (log: `ma0301/bin ... dense ring: radius 125`, `dense ring
     cap 2.5x`), 99 probe lines, **frame instance maximum 43939** (probe `stream max 2402 KiB of 12288`), pool never starved, hitch mean 115.8,
     1% low 100.5. A call's list is a part of the frame's instances, so every call is under 43939 < 55k < 65535: **cap 2.5 holds on Gaur Plain,
     no change**; recorded in the gfx_ns2.cpp comment at the cap (comment only; the later runs used the rebuilt DLL).
  3. test exe, grass_extra_mb=0, grass_dense_max=2.5, `-DebugMode` (90 s): `20261215-201320` PASS, 0 errors; line `grass_extra_mb = 0: nothing
     reserved, so grass_dense_max = 2.5 holds the dense grass ring at 1.5x (it needs 36 MiB ...)`.
  4. no-site smoke, install's exe, defaults, 60 s: `20261215-201742` PASS, 0 errors, 116 fps (1% low 109.3), no `grass pool` lines.
  Regression check: before (dev / no hooks) the ring stayed at 1.5x or the game's pool ran dry (0057); after, runs 1-2 above. fix-ready.
- 2026-12-15 20:22: status in-progress -> fix-ready
- 2026-12-15 20:31: status fix-ready -> verifying
- 2026-12-21 16:28: status verifying -> resolved
- 2026-12-21 (main session): verified by the user on the installed build 3a56b98 (re-lifted 2026-12-18 22:09), sessions play-1797660752 (1.6 h) and play-1797705721 (4.3 h): no error lines, no crash or freeze, 115 fps median at 120; the user saw nothing wrong in the visual steps. `grass_extra_mb = 96`, `grass_dense_max = 2.5`: `reserved 36 MiB`, GPU heap 114 -> 136 MiB, `dense ring cap 2.5x`, 14 constructed / 12 torn down, no `kept out`. Resolved.
