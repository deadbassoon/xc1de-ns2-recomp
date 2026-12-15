---
id: 0057
title: Dense grass ring beyond 1.5x: enlarge the grass cell pool
type: feature
status: wontfix
severity: S4
area: gfx
found_in: dev@477f590
branch: feature/grass-pool
plan: docs/plans/grass-pool.md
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
User, 2026-12-14 evening: x8 grass does not reach the horizon; look into extending the dense ring past 1.5x on strong machines.
0037 finding 13: the game's grass cell pool (0x380000 bytes at X0 + 0x2000, first-fit free list at [X+0x120], nodes count*32+0x60)
is sized for the console's radius-50 ring; at radius 150 it ran dry in 39k of 75k samples and the far ring filled in only as cells
freed. The ring is therefore capped at 1.5x (radius 75).

## Repro
1.

## Expected / Actual
- Expected: a dense ring of 2x-3x (radius 100-150) that fills completely, with its frame cost measured.
- Actual: capped at 1.5x.

## Evidence
Read `docs/issues/0037-grass-distance-extends-only-the-sparse-far-tufts.md` (findings 10-13, the probe, `grass_probe`) and
`xc1de/src/features/gfx_ns2.cpp` section 3, `xc1de/src/features/fx_arena.{h,cpp}` (how 0037 enlarged the effect arena: the same
kind of reservation may work for the cell pool).

### Investigation 2026-12-14 night (xc1de-investigator; static: `work/fps120` disasm.py / bl.py on main_ns2.bin; measured: the
sampler profiles of 0037's walk_grass.tt runs in `F:\Games\XB\work\sandbox\grass-ring-2\runs\`. No new game run: the slot was shared
and every open question below needs the pool block or a probe first.)
Settings of the runs quoted (from 0037's Fix table): tests/ini/reference.ini (4K, DLSS K at native, lock_render_size 1) +
`-DebugMode -Set xc1de.fps=120,xc1de.grass_distance=N,xc1de.grass_probe=1,prof.sample_hz=250,gfx.shadow_scale=4`, fixture
film-0027 slot 2 (Colony 9), game thread guest-83, label `walk` (~42 s).

1. [read in code] X0 layout (X's constructor fn 0x6d8920, 0x6d91a8..0x6d9254): one allocation of 0x3a5a20 bytes; +0 bitmap
   (0x2000), +0x2000 cell pool (0x380000, [X+0x130]), +0x382000 effect arena (0x20000, [X+0x7150]), +0x3a2000 float buffers
   ([X+0x7158]), +0x3a3e00 a 0x384 x 8 byte Halton table ([X+0x7178]), end. Nothing spare inside X0; the pool cannot grow in place.
   The pool is set up once, in the constructor only: [X+0x120] = [X+0x128] = X0+0x2000, header zeroed (0x58 bytes), u32 [+0x1c] =
   0x380000. Nobody else resets it: the grid teardown (fn 0x69ec68 / entry 0x69ee60, from 0x69e670, 0x7425a0, 0x742a40) frees
   every cell back node by node. [X+0x130] (pool base) is written once and never read in 0x69e000..0x6aa000.
2. [read in code] The pool is a pointer-linked heap, with no address arithmetic against the pool's base or end anywhere:
   - free list: head [X+0x120], tail [X+0x128], next +0x28, prev +0x30. Allocation walks from the head (first fit on u32 [+0x1c]:
     0x6a2e9c.., 0x6a352c, 0x6a3900, 0x6a39f0, 0x6a43f4, 0x6a444c, 0x6a456c, 0x6a6204, 0x6a628c, 0x6a6570; needs count*32+0x60, or
     0x60 for an empty cell: every placed cell takes at least a header node). [X+0x138] is scratch of that walk.
   - split (fn 0x6a1030): when size >= count*32 + 0x1c0 the rest becomes a new free node right behind (node + count*32 + 0x60), linked
     into the physical chain (+0x38 next, +0x40 prev) and takes the node's place in the free list; else the whole node is used.
     A used node gets u16 [+2] = 2 and moves to its group's cell list ([grid+0x158][g] head, [grid+0x160][g] tail, same +0x28/+0x30).
   - free (fn 0x6a0970, and inline in 0x6a0cc0, 0x69ec68, 0x6a46e0): merges with the physical prev (+0x40) and next (+0x38) when
     their [+2] bit 1 is clear, by pointer only, then appends at the tail (0x6a0a3c..0x6a0a64: `[n+0x30] = tail; [tail+0x28] = n;
     [n+0x28] = 0; [X+0x128] = n`, or head = tail = n when the list is empty).
   So a second block is safe by construction: one node B with a zeroed 0x60-byte header, u32 [B+0x1c] = its size, [+0x38] = [+0x40] = 0
   (its own physical chain: it never merges with X0's nodes, and its splits chain only inside B), appended at the tail exactly as
   the game's free does. Cells are reached only through pointers (group lists, the per-frame lists in the effect arena).
   One caution: u16 [+0x1a] of a fresh node is count + (rest >> 5) truncated to 16 bits (0x6a2f30/0x6a2f58 and the other sites); with
   the console's single 0x380000 node that already truncates (0x1c000). To stay inside values the game produces itself, add blocks
   of at most 0x380000 bytes each, several of them, not one large node.
3. [read in code] A second, harder limit nobody had seen: the per-frame instance stream. The grass draw functions (fn 0x6aa520,
   0x6a87e0, 0x6a9240, 0x6ac5c0, called per group from fn 0x6a00c0) write 0x38 bytes per visible instance into a frame writer
   W = [[[renderer+0x88]+8]+0x10] (fn 0x775c50: pointer = [W+0x18] + [W+0x10] + [W+8]; they add count*0x38 to [W+8] with no check
   against the size). W is made by fn 0x6dd980 (from 0x67c3c0) with fn 0x775bb0(W, size): [W+0] = size, [W+4] = size / 2 (the two
   frames alternate halves, fn 0x775c10). size = u32 at **main+0xbf60d8 = 0x600000** (read once, 0x6dd9cc..0x6dd9d8, through the
   pointer at main+0xbe3c30; no other code reads either). So a frame has **3 MiB = 56173 instances** for everything that writes
   there (other users: 0x6e5790, 0x727530, 0x728c60, 0x735260, 0x7a3f40). Running over writes into the other frame's half or past
   the 6 MiB buffer. Also: the per-list instance total is stored as u16 (`strh` at 0x6a88c8 / 0x6aa620): more than 65535 visible
   instances in one group's list wraps the count.
   Console ring: pool use ~0.75 MiB = ~24k instances: 1.3 MiB of stream even if all were visible. Today's cap (radius 75): ~1.6 MiB of
   pool in use (0037) = <= 50k instances = <= 2.7 MiB: fits even with nothing culled. Radius 100: 2.5 MiB of pool = up to 78k instances
   = up to 4.2 MiB if all were drawn: fits only as far as the frustum cull (per cell, in fn 0x6a79a0) removes a third. Not measured.
4. [read in code] Fill rate: a walk of fn 0x6a3ba0 places at most 26 cells (counter w22, 0x6a45c8 / 0x6a4628 `cmp w22, #0x19`) unless
   the first-frame flag [grid+0x78] is set, and one group is walked per frame (0037 finding 10). A radius-150 ring is 31 x 31 = 961
   cells: ~37 walks x 4 groups = ~150 frames to fill from empty (1.3 s at 120 fps); the leading edge while walking is 31 cells per
   crossed cell line, so it keeps up.
5. [measured, existing runs] The dense ring's frame cost is **fn 0x6aa520** (the dense group's draw: per visible instance sinf / cosf
   / sqrt on the game thread and 0x38 bytes written, every frame). 0037 did not count it (its "grass functions" were 0x69e000..0x6a8800).
   Inclusive samples of 0x6aa520 / all busy samples of guest-83, fps of the measured windows:
   | run | dense radius | 0x6aa520 incl. | busy | fps | ms per frame in 0x6aa520 |
   |---|---|---|---|---|---|
   | x1 `20261214-121652` | 50 | 1221 | 4744 | 114-115 | 1.0 |
   | x4 before `-122602` | 50 | 1207 | 5433 | 114.6 | 1.0 |
   | x8 before `-124220` | 50 | 1262 | 5813 | 115.3 | 1.0 |
   | x4 d=1.5 `-123326` | 75 | 2813 | 7370 | 111-114 | 2.4 |
   | x8 d=1.5 `-124757` | 75 | 2770 | 6776 | 116 | 2.3 |
   | x4 d=2 `-120912` (pool dry at moments) | 100 | 4334 | 9358 | 97-99 | 4.2 |
   | x8 d=2 `-121254` (pool never empty, min free 1077 KiB) | 100 | 4731 | 10303 | 85-98 | 5.0 |
   (ms per frame = samples x 4 ms / (42 s x fps).) It grows with the ring's area or a little faster: ~1.0 ms x (R/50)^2..2.3. The whole
   difference in busy time between the factors is this function and what it calls (host sinf / cosf: `host_import` 801 -> 941 -> 1759).
   The d=2 drop to 85-98 fps is this cost, not pool starvation (the x8 d=2 run never ran dry). Extrapolated [guess]: radius 125
   ~7-8 ms, radius 150 ~10-12 ms a frame on this machine: with ~3.5 ms of other game-thread work that is ~85-98 fps at 100 (measured),
   ~65-75 fps at 125, ~55-65 fps at 150.
   Open: 0037's poke run (radius 150, pool dry, turning in place) held 115.8 fps; its profile is gone. Either the starved ring
   placed mostly cells outside the view or the cost follows visible instances more than placed ones. The probe below settles it.
6. [measured, existing runs] Pool need: console ring ~0.75 MiB (x1: 970 KiB used with the sparse groups), radius 75 ~1.6 MiB, radius
   100 2.5 MiB (x8 d=2) to all 3.5 MiB (x4 d=2, dry for 2 s of 48): about 6.5 KiB per 10-unit cell (196 samples x 32 bytes + up to 5
   headers) x (2R/10 + 1)^2 cells where grass grows everywhere, plus the sparse groups (0.2-0.9 MiB) and the cells still fading out
   behind the camera. Radius 125: ~4-5.5 MiB, radius 150: ~6.5-8 MiB [derived]. Gaur Plain not measured (no fixture).

## Root cause
Three console sizes limit the dense ring, in this order:
1. Game-thread time: fn 0x6aa520 recomputes every visible dense instance each frame (finding 5): 1 ms a frame at radius 50, 5 ms at
   100. This, not the pool, is what cost 14-30 fps at d = 2 in 0037. [measured]
2. The cell pool, 0x380000 bytes in X0 (0037 finding 13; finding 6): full from about radius 100. It can be extended safely by
   appending free nodes (finding 2). [read in code]
3. The per-frame instance stream, 3 MiB = 56173 instances (main+0xbf60d8, finding 3), unchecked, and the u16 list count (65535).
   Provably enough up to radius 75; at 100 and beyond it depends on the frustum cull and must be measured or enlarged before the cap
   is raised. [read in code; use not measured]

## Fix
Done (rule numbers are fx_arena.cpp's): (6) per X, reserved blocks of 0x380000 appended to the game's free list at the tail when X is first
seen or made anew (3 nodes = 10752 KiB with X0's 3584); (7) the frame instance stream enlarged 0x600000 -> 0x1800000 (12 MiB per frame
half) at install; the dense cap `kGrassDenseMax` = 2.5 (radius 125) in gfx_ns2.cpp; `[xc1de] grass_dense_max` (debug key, default 1.5 =
today's behaviour, up to 2.5) raises the ring until 0056 gives it a real setting. Probe: `grass_probe` now counts the blocks and prints
the stream high-water.

Decision: 2.5 is the fixed limit for 0056 (range 1..2.5, default 1.5), not a debug-key-only value: memory is not the limit, cost is.
Measured Colony 9, walking, 4K (dense ring x2 / x2.5 / x3, same script): pool in use ~3 MiB of 10.5 at x2.5 (min free 7.2 MiB even at x3),
stream high-water 1.7 / 2.0 / 2.1 MiB of a 12 MiB half (38k instances of 65535 at x3). Game-thread ms a frame in the dense draw while
walking level: 3.6 (x2), 4.2 (x2.5), 4.5 (x3). fps: 114 / 97.5 / 100 (x3 and x2.5 differ by run noise; ~3 ms of grass headroom is
gone at x2.5). x3 fits memory but costs the same as x2.5 with no use of the 120 fps target: left out. The real lever is a faster
fn 0x6aa520 (0060, native draw). Until then 0056 should print "x2.5 ~ 97 fps level, 4K, this machine".

Review round 2 design (fx_arena.cpp rules 6-8, decisions in fx_arena_rules.h `pool_step` / `dense_ok`): the cap no longer trusts what
was known when the radius was written; it fails closed and is re-applied when the answer changes.
- Rule 8, `dense_ring_ok()` = install extension in place and every X drawn within kStaleFrames frame begins has its pool set linked and
  our instance stream; false before the first frame begin. Computed at each frame begin (atomic); each change bumps `dense_epoch()`.
  gfx_ns2.cpp's grass watcher posts on an epoch change and `grass_apply` rewrites any converted dense group whose radius is not the one
  the current cap gives (`grass_dense_due`), live, as a setting change does. So a ring written at 2.5x before a rebuilt X is linked
  drops to 1.5x, and one written at 1.5x while waiting rises to 2.5x once linked. Between X's construction and its first frame begin a
  2.5x ring meets the game's pool only (cells fill in late, as 0037's radius 150 did; no memory at risk).
- Rule 6, per X arena entry `pool`: a set is linked only while X draws on one of our arena blocks, at every frame begin where it is not
  (a refusal, e.g. no set ready during the kRetireFrames delay, is retried; no global refused list). A rebuild is the game's arena layout
  over our block (only the constructor writes it, the same constructor resets the free list), independent of the list's state: the set
  is released (ready after kRetireFrames) and another linked. An X on the game's arena (base 0) never gets a set (its rebuilds cannot be
  seen). pool_revalidate is gone. A set is handed out only when no X seen (X itself included) has a free-list node in it.
- Rule 7: the stream is judged on W itself at every frame begin: u32 [W+4] (a frame's room) >= our half; else the X does not count as
  ready (E line once). The install checks (code words, size word, the pointer, accepted relocated or not) all come before the sets are
  reserved, so no failed check leaves 28 MiB reserved; a short reservation is still given back (free_kernel_tail).

## Regression check
`py -3 tests/tt/grass_pool_check.py <run> 125` over `tests/tt/pool_grass.tt` (command in the script): pool never empty, stream under half
of a frame half and under 65535 instances, radius 125 in every probe line, blocks reserved and linked.
- Before (no blocks: the cap clamps the ring to radius 75): `F:\Games\XB\work\sandbox\grass-pool\runs\20261215-041038` -> FAIL
  (dense radius 75, want 125). 0037's un-extended d=2: pool empty 2 s of 48 (`20261214-120912`).
- After, this branch @ aee5da6 + `xc1de.grass_dense_max=2.5`: `...\runs\20261215-075042` -> PASS (agent-run PASS, 0 errors, 22085 frames;
  radius 125, pool empty 0 samples, stream max 1952 KiB of 12288, 35705 instances). One sample of 619 at one second read a torn free
  list (1 node, 0 KiB; neighbours 7.7 MiB free): the probe races the game thread, not an empty pool. Earlier PASS at x2 (`...-024230`)
  and x3 (`...-024637`).
Settings of 075042: tests/ini/reference.ini + xc1de.fps=120, xc1de.grass_distance=4, xc1de.grass_probe=1, xc1de.grass_dense_max=2.5,
prof.sample_hz=250 (-DebugMode). Unit tests not run: no runtime code besides a kDebugKeys entry changed; check.ps1 ok.

Review round 2 (code @ 1f5e5ae; the DLL of the runs below is stamped 33b6f1e, built from that working tree; later commits change only
tests/tt and docs):
- Unit test `xc1de_fx_arena_rules_test` (`cmake --build build/rt --target xc1de_fx_arena_rules_test`): five new scenarios, one per
  finding: fails closed before the first frame begin and with the stream not ours (2.2, 2.6), a refusal retried until a set is ready
  (2.1), a refused X that stops drawing goes stale (2.1), a rebuild seen by the layout whatever the free list holds (2.5), an X on the
  game's arena never linked (2.4). OK (0 failed). Before: these are races and edge paths of 2e5aa30 not reproducible on demand; the
  old logic answered each scenario wrongly by reading (findings above), it had no function to test.
- Game: `tests/tt/pool_grass.tt` now ends with two area changes (system menu > title screen, then the same save again; AREA section
  judged by grass_pool_check.py: X replaced, a set linked, the reloaded ring at radius 125). Run
  `F:\Games\XB\work\sandbox\grass-pool\runs\20261215-092052` -> agent-run PASS (0 errors, 34727 frames), check PASS: radius 125
  in all 110 judged lines (POOL and after the reload), pool empty 0 samples, min free 7732 KiB of 10752, stream max 1954 KiB of 12288
  (35739 instances); X replaced at both area changes and linked in the same frame begin (sets alternate, the released one reused only
  after its delay); dense cap 2.5 from the first radius write, never fell back; no refusals. Hitch median 8.6 ms (not display-capped).
  Earlier tries of the AREA section (`-085233`, `-090123`) FAILed the check honestly: no area change (the script lost a press right
  after a 4K shot; then the confirm dialog starts on "no"); both fixed in the script.
  Settings: tests/ini/reference.ini + xc1de.fps=120, xc1de.grass_distance=4, xc1de.grass_probe=1, xc1de.grass_dense_max=2.5,
  prof.sample_hz=250 (-DebugMode).
- Not exercised in a run: the cap falling back and the live re-cap (`dense_epoch` -> watcher -> grass_apply): in every run the new X
  was linked ~100 ms before the area's radius write. The live write is the path a live setting change takes (0032).

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->
- `[xc1de] grass_probe` (existing, 0037): extended with the pool-block count and the instance-stream high-water. Promoted as is (documented in key-docs).
- `[xc1de] grass_dense_max` (debug key, kDebugKeys): interim switch for the 1.5..2.5 ring; 0056 replaces it with the setting. Documented in keys.tsv / key-docs.tsv.

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
With the debug panel on, set `[xc1de] grass_dense_max = 2.5` and `grass_distance = 4` (needs [debug] enabled = 1), load Colony 9 outskirts:
1. The dense grass reaches visibly farther than at 1.5, the ring has no holes while walking and turning.
2. Looking level costs fps (~97 vs ~116 on the dev machine), tilted down it does not. Nothing crashes at area changes.

## History
- 2026-12-14 21:59: new
- 2026-12-14 (main session): filed from the user's wish; next: investigate (xc1de-investigator on Fable, tonight's grant).
- 2026-12-14 22:00: status new -> triaged
- 2026-12-14 22:00: status triaged -> in-progress; branch  -> feature/grass-pool
- 2026-12-14 night (xc1de-investigator): static + existing profiles, no game run. The pool is a pointer-only heap set up once in X's constructor: free blocks of 0x380000 can be appended at the tail safely. Two more limits found: fn 0x6aa520 costs ~1 ms x (R/50)^2 of game thread per frame (5 ms at radius 100: the fps drop 0037 put on the pool), and the per-frame instance stream is 3 MiB (main+0xbf60d8 = 0x600000, unchecked; u16 list counts). Range for 0056: 1..2.5, default 1.5. Next: xc1de-feature, Fix step 0 (probe) first.
- 2026-12-15 (xc1de-feature, resumed): verified on aee5da6 (merge of dev): build ok, check.ps1 ok, smoke/pool run PASS at 2.5 (run 075042). Cap decision: fixed limit 2.5 for 0056. fix-ready.
- 2026-12-15 08:03: status in-progress -> fix-ready
- 2026-12-15 (xc1de-feature, review round 1, five fixes; all in fx_arena.cpp unless noted):
  1. Pool sets get rule 4's guard: `pool_release` sets `ready = frame + kRetireFrames`; `pool_link` takes only free sets that are ready and
     that no X seen points into (head, tail and a bounded walk of its free list), else the set is kept out for good (kKept, one W line).
  2. Dense cap tied to the X in use: `dense_ring_ok()` (new, fx_arena.h) = dense_extended and no X refused by pool_link and last_x()'s set
     linked; `grass_dense_cap()` (gfx_ns2.cpp) is evaluated each call and falls back to 1.5 with one W line. Before the first X is seen
     the answer is yes (its set is linked at its first frame begin, before any grass of that frame).
  3. A base-0 X tracked on the game's arena cannot be told rebuilt by its layout (it always has it), so `pool_revalidate` checks the list: if it is exactly
     X0's fresh node and a set is marked linked, the set is relinked when all its blocks look free, else marked unlinked (pool_bytes and
     the cap then say the game's pool) without writing into blocks that may hold cells. Not reproduced in a run (needs an X without an
     arena block); argued from the code path above.
  4. Short pool reservation: the partial sets are given back with the new `nxrt::mem::free_kernel_tail` (runtime, MODIFICATIONS.md; the
     bump allocator can only give back its end, which they are, last first). Not reproduced (the kernel region has room); code path only.
  5. The stream size: the pointer at main+0xbe3c30 is read at install; it holds the unrelocated offset 0xbf60d8 then (seen in run 080947, which
     therefore refused the whole extension and FAILed the check: the first regression result for this item), so both forms are accepted and
     `check_stream_ptr()` re-reads the pointer at the first frame begin and turns dense_extended() off (E line) if it does not equal the
     word written. Run 082917: no such line, the relocated pointer matched.
  Regression check (grass_pool_check.py extended): fails on any of the log lines of the five paths (pointer mismatch, a set short, a set kept
  out, an X keeping the game's pool, a block set (partial)), plus the existing pool-total-above-3584 check (stale `linked`). Before: run
  `20261215-080947` (stream pointer check refused the extension) -> FAIL (radius 75, 'no reserved line', pool total 3584). After: run
  `F:\\Games\\XB\\work\\sandbox\\grass-pool\\runs\\20261215-082917` @ 98b385e + working tree -> agent-run PASS (0 errors), check PASS: radius 125,
  pool empty 0 samples, min free 7733 KiB of 10752, stream max 1953 KiB of 12288 (35717 instances). Settings as run 075042. fps of that
  run not used (shared machine, a 4 s load hitch); the 080947 run was display-capped at 60 Hz.
  Note for 0056: the x2.5 cost (4.2 ms dense draw, ~97 fps level) was measured with the lifted draw; 0060's native draw (about 12x faster, active
  after a re-lift) changes it, so 0056's range and fps text must be re-measured once 0060 is active.
- 2026-12-15 08:36: status fix-ready -> fix-ready
- 2026-12-15 (review round 2, main session; recorded by xc1de-feature on Opus): six findings, all in fx_arena.cpp. Common cause: the
  cap is decided when the grass radius is written (area load), but linkage and the stream check are learned later, per frame.
  1. :352 an X refused by pool_link (g_pool_refused) keeps 1.5x for life: never retried (next frame takes the `ours` path); common
     trigger the round-1 `ready` delay; a refused X whose ctx is never drawn again is never erased, so dense_ring_ok() stays false globally.
  2. :544 dense_ring_ok() is true before any frame begin and while g_last_x is the old linked X during an area load; the radius is
     written at load, so the ring reaches 2.5x before the new X is linked or the stream is checked, and the check is never re-applied.
  3. :607 a failed stream-pointer check returns with all kPool sets (4 x 7 MiB) reserved; pool_block_has() still reports them.
  4. :392 pool_revalidate marks a base-0 X rebuilt as unlinked for good when a block's in-use bit is set (normally set: the old
     incarnation's cells are never freed), then refuses it; never rechecked.
  5. :390 rebuild detection only when the free list is exactly X0's fresh node at frame begin: missed if the game took cells first.
  6. :410 check_stream_ptr runs once at the first frame begin, after dense_extended is already true: earlier radius writes unprotected.
- 2026-12-15 (xc1de-feature on Opus, review round 2 fixed): one design instead of patches (Fix, "Review round 2 design"): the dense
  cap fails closed (rule 8: every X drawn has its set linked and our stream, false before the first frame begin) and is re-applied live
  on each change (dense_epoch, watcher, grass_apply's grass_dense_due); a set is linked while X draws on our arena block, retried every
  frame begin, released on a rebuild (seen by the layout, not the free list); no global refused list, no pool_revalidate, no
  check_stream_ptr (W's room read each frame begin); install checks before reserving. Unit tests (5 scenarios) OK; build, check.ps1 ok;
  pool_grass.tt with two area changes PASS (run 20261215-092052). fix-ready.
- 2026-12-15 09:35: status fix-ready -> fix-ready
- 2026-12-15 10:00: status fix-ready -> wontfix
- 2026-12-15 (main session): review round 3 found four more important issues (sets held by dead X entries until all four are gone;
  a released set reused while the old grid still has used cells in it, possible heap corruption; sets kept for good on a stale
  free-list read; the ring written at 2.5x during a load before the rebuild is seen). Three rounds, one cause: without a hook on X's
  constructor and teardown the runtime infers them at frame begin. With the user: not merged (grass_pool is default on, so the
  corruption risk would reach every player). Superseded by 0064 (entry hooks, re-lift). Branch feature/grass-pool @c83c5b2 is its source.
