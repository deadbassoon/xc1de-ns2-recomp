---
id: 0037
title: Grass distance extends only the sparse far tufts, not the dense grass ring
type: feature
status: resolved
severity: S4
area: gfx
found_in: dev@3f9ad4b
branch: feature/grass-ring-2
plan: docs/plans/grass-ring-2.md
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
User, 2026-12-13, on dev @ 3f9ad4b (issue 0032 live grass): Console vs x1.5..x4 are visibly different and apply live, but
the extra distance is only the distinct far tufts. The dense ring of grass that unfurls around the player as they walk keeps its
console radius. The user expected the option to widen that ring.

## Repro
1. Daytime Colony 9 / Gaur Plain, grass_distance x1 then x4 (dev panel, unverified options): far tufts reach further; the
   dense ring that grows in as you walk starts at the same distance.
1.

## Expected / Actual
- Expected: at x2..x4 the dense grass around the player reaches proportionally further.
- Actual: only the sparse far tufts reach further; the dense ring keeps its console size (the materials' fade end, see Root cause).

## Evidence
- What 0032 scales (gfx_ns2.cpp section 3, log `grass: ... x4: N grid radius(es), M fade distance(s) raised`): per area 2-5
  grid radii and 5-12 fade distances of the foliage chunk (ma0000: 2/5, ma0101: 4/8, ma0201: 5/12). These drive the sparse tufts.
- 0032 Investigation: some groups switch cell routine when their radius crosses 40 (held at the line on a live change); level
  bias 0 in Colony 9. grass_probe: the grass cell pool's free list had 2 free nodes at x1 and 8..66 after x4 live: the pool
  is sized close to the console ring, which may be what caps the dense ring (unconfirmed).
- User log work/logs/play-1797224786.log: live x1 -> x1.5 -> x2 -> x3 -> x4 on ma0101, warps ma0101 <-> ma0201 at x4, no errors.

### Investigation 2026-12-13 (xc1de-investigator; static: work/fps120 disasm.py / bl.py / ptr.py on main_ns2.bin, chunk dumps from
F:\Games\XB\nup_dump\romfs\map with a scratch copy of work/gfx/maps_survey.py's reader)
1. [read in code] The foliage chunk has a third table 0032 never touched: the grass **materials**. Header of the chunk buffer:
   +0 / +4 / +0xc / +0x10 = offsets of four sub-tables (ma0101: 0x40, 0x490, 0x7c0 is +8 = T, ...). The load callback 0x6d0e50
   passes them to fn 0x69e080 (0x6d0e88..0x6d0ea0: x1 = buf + [buf+4]), which allocates [M+0x38] and stores x1 at [[M+0x38]+0x10]
   (0x69e154, 0x69e194). That object is F's [F+0x70] (0x742660 stores x1 there; 0x6ced60 copies [F+0x70] back to [M+0x38]).
   Material table MT = buf + [buf+4]: records at MT + [MT+0x10], count [MT+0x14], 0x34 bytes each.
2. [read in code] fn 0x69f8e0 (called from 0x6ced60 at 0x6cee54) builds 12 floats per material and copies them (fn 0x76c5a0) into
   the material's parameter block [[[M+0x38]+0x90]] + i*0x38: {rec+0 (2 f32), rec+8, rec+0xc | u16 rec+0x24 << 4, rec+0x10 (2 f32),
   [M+0xdf4], 0, **start = rec+0x18, 1 / (end - start + 1e-6) with end = rec+0x1c**, rec+0x20, 0}; start/end default to 7000/8000
   when both are 0 (constants at 0x69f93c / 0x69f944). A distance fade range handed to the grass shader.
3. [read in code] It runs every frame grass is drawn: 0x6ced60 calls it whenever fn 0x742de0 returns nonzero, and 0x742de0 returns
   [F+0x48], cleared at its entry (0x742dfc) and set to 1 when any layer of F is visible this frame (0x742f14..0x742f1c). So the
   shader's fade range is re-read from the chunk buffer each frame: a live write applies on the next frame, with no cell rebuild.
4. [measured, data] The fade ranges are short and never scaled: every map's materials are (start, end) = (2, 20 / 40 / 50 / 80)
   (a few (1, 50), (10, 80), (0, 0) = default). ma0101: (2,20) (2,80) (2,50) (2,40) (2,40) (1,50) at MT 0x490, records at +0xdc;
   ma0000: 5 x (2,20); ma0301: (2,20) x4, (2,80), (2,40) x3, (2,50), (2,40), (1,50) x2. Group radii (ma0101 10/30/30/30) and layer
   distances are what 0032 scales; the material end (20..80) is not, so beyond it the shader keeps fading the far cells out whatever
   the radius is. [guess, tested below] This end distance is the dense ring.
5. [read in code] Not the ring: the layer distance (+0xc) is a BVH cull distance (fn 0x6a6d80: node sphere vs (r + dist)^2), and
   the cell functions' constants are a coordinate offset (15000), cell sizes 10/20/40 from the level (0x6a3058..0x6a3090), and the
   fine path's 5/10/30 jitter (0x6a4818..).
6. [measured] The material fade end is the dense ring. Run `F:\Games\XB\work\sandbox\dev\runs\20261213-215656` (dev @ 3f9ad4b DLL
   from `<repo>\build\rt`, so agent-run filed it under sandbox\dev; settings: `-DebugMode -Set xc1de.fps=120,xc1de.grass_distance=4`,
   fixture film-0027 slot 2, script `mat_0037.tt` (field_0032's load steps, static camera), env `XC1DE_GFX_POKE_FILE` (D1 poke
   file, existing tool) filled by an outside watcher on the script's `@log` markers). Grass x4 at load (ma0101 radii 40/120/120/120).
   Poke at 151.2 s: the six ma0101 material ends at 0x23a5510000 + 0x490 + 0xdc + 0x34*i + 0x1c read exactly 20 80 50 40 40 50
   (layout confirmed) and were set x4; removed (back to console) at 154.7 s. Shots: g4 141.9 s and g4_mat4 149.9 s (both before
   the poke: two baseline frames), g4_mat4_b 153.9 s (poked), g4_after 161.9 s (restored).
   Edge density (mean |dx|, x 560-1580, 1080p) per 40-px band, g4 / g4_mat4 / **poked** / after: y 600: 7.61 / 7.38 / **8.45** / 7.53;
   y 640: 9.78 / 9.55 / **10.27** / 9.28; nearer bands (720-960) within about 1 of the baselines. Mean abs diff vs g4 at y 640: 18.7
   (baseline) / **28.0** (poked) / 20.2 (after). Crop `...\runs\20261213-215656\mid_mat1_vs_mat4.png` (top console ends, bottom x4):
   with x4 ends tall full-size blades and flowers reach the shoreline; with console ends the field past the middle distance is
   flat short meadow with sparse tufts, which is what the user describes. The change shows on the frame after the write (finding 3).
   Wind noise between unchanged frames, run 20261213-214958 (same setup, poke not applied): band values within about +-0.5.
7. [measured, tooling] Two things that cost runs: agent-run with `-Build <repo>\build\rt` names the sandbox topic after that build's
   branch (dev), not the worktree; and run `...\runs\20261213-215308` captured its four `@shot` frames (1 s hitch each) but wrote
   none of them, then froze in `tt::end_run -> wait_screenshot_writes` (watchdog FREEZE, no summary.json). Same DLL and script as
   the runs before and after it that wrote their shots. nxrt.log reached the disk about 9 s late in run 215656 (the watcher saw the
   POKE marker at 151 s, logged at 141.7 s), so an outside watcher cannot time anything to the second.

- User, 2026-12-14, dev@55194a0 installed (0037 fix in), the user's ini: fps 120, draw 4, grass 4 (6x and 8x tried), shadow_scale 4,
  DLSS, render_quality native, lock_render_size 1: **the dense grass ring still ends where it does at console**, at 8x as at x1,
  compared at the same spot with some movement. (The user's earlier report that 0037 worked is withdrawn.) 6x and 8x also
  cannot hold a stable 120 fps at max settings; x4 would likely be enough if the ring itself grew.
  The log of that session shows the data writes happen: e.g. play-1797269070.log, ma0201 `x4: 5 of 5 grid radius(es), 12 of 12
  fade distance(s) raised, 12 of 12 mater(ial fade ends)`. So either +0x1c is not what limits the ring on the user's path
  (another copy of the fade range, read once at load / cached per cell, a shader constant, an LOD or density falloff), or the
  sandbox measurement in 0037's Verify (`20261213-220327`) measured something other than what the user calls the ring.

### Investigation 2026-12-14 (reopened; xc1de-investigator, static: work/fps120 disasm.py on main_ns2.bin, chunk dumps of every
map's foliage chunk from F:\Games\XB\nup_dump\romfs\map with a scratch reader)
8. [read in code] The dense grass is its own grid group, and its radius is **hard-coded**: on Colony 9 (ma0101) group 0 is
   `07 03 02 00 00 00 00 00`, radius 10: level 7, kind 3, cell select (+5) 0. fn 0x69fc60 sends kind 3 to fn 0x6a3ba0 (0x69fe28..
   0x69fe60, level + bias capped at 60 in w3, +5 in w5). fn 0x6a3ba0: +5 = 1 -> 10-unit cells, = 2 -> 20-unit cells, both with the
   data radius; **any other value -> 5-unit cells and the radius replaced by 50.0** (0x6a3c6c: `mov w13, #0x42480000; mov w12, #5;
   fmov s8, w13`). The data radius (10) that 0032/0039 scale to 40 / 80 is never read for this group. Same record (07 03 02 00 00 ..,
   radius 10) on ma0102, ma0201, ma0301, ma0401, ma0801 (x2), ma1001, ma1101, ma1601 (and 0803.. / 0503.. variants on ma0701 / ma1101).
9. [read in code] Why it is the dense one: each cell gets side^2 sample points (loop at 0x6a3fcc..0x6a3fe0, spacing cell / side,
   jittered by fn 0x99ab00). Kind 3: side = level (7) on 5-unit cells -> one sample per 0.71 units. Kind 2 (fn 0x6a2fc0, 0x6a3000..
   0x6a3090): level <= 2 -> 40-unit cells, side level+1; 3..5 -> 20-unit cells, side 2*level-4; >= 6 -> 10-unit cells, side level-2.
   Colony 9's groups 1-3 (level 4) -> 20-unit cells, 4x4 samples: one per 5 units, 1/49 of group 0's density. These are the
   "sparse far tufts" that 0032 widened. The cell test is |cell - camera| <= radius on X and Z separately: the dense patch is a
   square of +-50 around the camera, faded by the materials (finding 2) inside it.
10. [read in code] Only one group is walked per frame (fn 0x69fc60: [grid+0x80] round-robin, 0x69fde0..0x69fdec, unless the first
   frame flag), and a walk returns at once while the camera stays in its cell (0x6a3c98..0x6a3cc4). A walk re-checks all placed
   cells of the group (radius test, bitmap) and fills the empty ones: cost ~ cells + new samples. Instances are binned per cell by
   height (<= 5 bins, fn 0x6a2d54..) and flushed into pool nodes of count*32+0x60 bytes (first fit on the free list [X+0x120],
   0x6a2e90..0x6a2f28); an empty pool ends the walk (fn 0x6a3b10) and retries next frame.
11. [measured] Same camera at x1 / x4 / x8 (grass factor set at load, one run each; all runs below: DLL dev @ 55194a0 from
   `<repo>\build\rt` (the installed DLL; this branch has no code change on top), tests/ini/reference.ini (4K, DLSS preset K at
   render_quality native, no shadow_scale), `-DebugMode -Set xc1de.fps=120,xc1de.grass_distance=N,xc1de.grass_probe=1,prof.sample_hz=250`,
   fixture film-0027 slot 2, scratch script ring_0037.tt (perf_rotate_grass's load, a still shot `flat`, two camera tilts, then
   perf_rotate's turns). Runs `F:\Games\XB\work\sandbox\grass-ring-2\runs\` 20261214-103724 (x1), -104150 (x4), -105011 (x8).
   Shots `flat.png` (3840x2160): x1 has tall dense grass up to a crisp edge a little past Shulk, then flat meadow to the shore. That
   edge is what the user calls the ring. At x4 and x8 the edge is softened (medium grass and flowers now reach the shore, the material
   ends at work), but the tall dense carpet does not reach further, and the near grass is a little shorter than at x1. Edge density
   (mean |dx|, x 2100..3100, 40-px bands) x1 / x4 / x8: y 1200: 4.5 / 9.7 / 13.2 (mid distance: the sparse grass and materials),
   y 1400..1520: 17.5..18.3 / 15.7..16.0 / 16.2..17.0 (near: lower than console at x4 and x8). The x4 run of the poke test below
   (pre-poke shot) reproduces x4 within 0.2 on every band.
12. [measured] The hard-coded 50 is the ring. Run 20261214-105019: same setup at x4, and at 152 s (XC1DE_GFX_POKE_FILE, written by a
   scratch watcher on the script's POKE_NOW marker) ma0101's group 0 record at chunk 0x23a5510000 + 0x3620 was changed live:
   level 7 -> 14, cell select 0 -> 1, radius 40 -> 150 (log: `poke: '0x23a5513620 u8 = 14' ... 7 -> 14`, `... 0 -> 1`, `... 40 -> 150`).
   10-unit cells with side 14 keep the 0.71-unit sample spacing. Shot `flat_poked` (after a camera turn; the view moved a little):
   the dense carpet reaches the shoreline; `top_poked` shows the inner 50 doubled (the old 5-unit cells stay and the bitmap no
   longer covers them: why a live switch of the cell select is not a fix, only a test).
13. [measured] The cell pool does not hold a bigger dense ring. grass_probe after load + 20 s: x1 / x4 / x8 pool empty in 0 of ~53k
   samples (free nodes 2..24 / 2..41 / 14..52); poke run (dense radius 150 from 152 s): **pool empty in 39044 of 75153 samples**,
   free nodes 0..2. Radius 150 is 9x the console's dense cells; the 0x380000-byte pool (X0 + 0x2000) runs dry and every walk ends
   early (finding 10), so the far part of a larger ring fills in only as cells free up. The pool's free list is doubly linked
   (+0x28 / +0x30, head [X+0x120], tail [X+0x128]); freeing coalesces with physical neighbours through +0x38 / +0x40 and sums sizes
   at +0x1c (fn ~0x6a0980..0x6a0a68) [read in code].
14. [measured] Performance, turning in place (perf_rotate's measured turns, 3 x 10 s windows each; sampler on at 250 Hz in all
   runs; no frame over 50 ms and 0..2 frames over 2x the median in the measured windows; the 3-4 s frames are the shot writes,
   outside them; OBS: not known whether it was attached, no stall signature seen):
   x1: 113.4 / 113.1 / 113.5 fps, 1% low 66.8 / 66.6 / 68.3, replay 5.6, present 3.1 ms, gprof rec 6.7 ms (11.8k cmds/f);
   x4: 114.6 / 114.7 / 113.1, 1% low 72.9 / 75.7 / 70.8, replay 6.1, rec 8.6 ms (13.9k cmds/f);
   x8: 116.0 / 116.0 / 116.0, 1% low 94.3 / 94.2 / 93.5, replay 5.0, rec 6.9 ms (12.6k cmds/f);
   poke run (x4 + dense radius 150): 115.8 / 115.8, 1% low 80.2 / 80.6, replay 4.4, rec 8.8 ms (pool starved: the ring was
   incomplete, so this is not the cost of a full radius-150 ring).
   All at the 120 cap (~116 presented): on this machine and setup the grass at x8 costs nothing measurable while turning in place.
   Sampler (game thread guest-83, label `rotate`, non-wait samples): grass functions (0x69e000..0x6a8800) inclusive x1 247 of 3421
   (7.2 %), x4 543 of 4293 (12.6 %), x8 477 of 3400 (14.0 %); the growth is in 0x6a6ec0 -> 0x6a6f60 -> 0x6a73c0 and 0x6a87e0 (per-frame
   instance lists; 0x6a73c0 is the per-instance append of the layer path, fn 0x6a70a0..) rather than in the cell walks (0x6a3ba0 /
   0x6a2fc0: 1..4 samples).
15. [measured, user log] play-1797269070.log, Colony 9, the user's ini (4K DLAA, shadow_scale 4; `draw_distance = 4` in the ini is a
   removed key and does nothing): x4 115.4..116.0 fps with render-thread idle 0.0..0.1 ms; after the live x8 at 3423 s: 112.8, 112.7,
   108.6, 104.7 fps, render idle 0.4..1.9 ms (the render thread waits for the game thread: CPU-bound on the game side), x6 at 3527 s:
   107.4, 111.9. One 58 ms frame at 3461 s. The user was moving (camera crossing cells, unlike the sandbox turns), and has
   shadow_scale 4 (grass also draws into the shadow cascades), so the sandbox's flat numbers do not contradict the user.
16. [measured] Walking (where the cell walks run). Scratch script walk_0037.tt (ring_0037.tt's load, then walk forward / back 6 s each:
   one pair warm-up, two pairs measured; in the plan), same settings as finding 11. Runs 20261214-110357 (x1), -114251 (x4),
   -111637 (x8). Measured windows (3 x 10 s), no frame over 50 ms, 0..7 over 2x the median (worst 36 ms, one, x8), no stall
   signature (OBS attachment not known):
   x1: 113.5 / 113.4 / 113.8 fps, 1% low 65..66, render idle 0.2 ms, gprof rec 8.7 ms;
   x4: 114.8 / 114.8 / 115.8, 1% low 70..83, idle 0.1..0.2, rec 9.5;
   x8: 112.5 / 112.3 / 113.4, 1% low 68..70, **idle 0.5..0.6** (the render thread starts waiting for the game thread), rec 10.7.
   Game thread (guest-83) busy / grass inclusive samples over the `walk` label (~42 s at 250 Hz): x1 5230 / 478 (9 %, ~0.4 ms a frame),
   x4 5482 / 1166 (21 %, ~1.0 ms), x8 6278 / 1488 (24 %, ~1.25 ms). Where: fn 0x6a00c0 (called from fn 0x69f7c0 after the grid, every
   frame) -> fn 0x6a79a0 -> **0x6a87e0: 65 / 489 / 646 samples**, and fn 0x742de0 (the per-frame layer visit of finding 3) -> fn 0x6a6d80
   -> **0x6a6ec0 chain: 114 / 394 / 501**. The cell walks themselves (0x6a3ba0, 0x6a2fc0) take 2..7 samples at every factor. So the cost
   is per frame and grows with what is placed and visible, not with walking; x4 -> x8 adds little in Colony 9 (radii and material ends
   already near their 300 caps there) but moves the game thread close to the frame budget. Not measured: shadow_scale 4 (the user's),
   Gaur Plain (ma0301: radii 120 / 100 / 100 reach 300 already at x3, the largest grid of the game; no fixture).

## Root cause
**Reopened 2026-12-14:** the dense ring is grid group 0 of each field map (level 7, kind 3, cell select 0): fn 0x6a3ba0 places it on
5-unit cells with its radius replaced by the constant 50.0 (0x6a3c6c), so neither the data radius (scaled by 0032/0039) nor anything
else in the chunk can move it [read in code, finding 8; measured, finding 12]. The material fade ends (below, the first round's cause)
are real but only soften what lies inside and beyond that square: they made the sparse groups and the dense group's far blades
taller, which is the "noticeable" change the user first reported and then found was not the ring. Making the ring bigger also needs
cell-pool room: the console pool is sized for the radius-50 square (finding 13).

First round (2026-12-13, superseded as the ring's cause): the dense ring's radius was taken to be the **fade range of the foliage chunk's grass materials**, a third table of the same chunk that
gfx_ns2.cpp section 3 (`foliage_layout` / `foliage_write`, gfx_ns2.cpp:1170 / :1276) does not know: MT = chunk + [chunk+4],
records at MT + [MT+0x10], count [MT+0x14], 0x34 bytes, fade start at +0x18 and **end at +0x1c** (2..20/40/50/80 on every map).
fn 0x69f8e0 hands (start, 1/(end-start)) to the grass shader each frame grass is drawn (findings 1-3), so blades fade out by the
end distance however far the grid places them: grass_distance raises the grid radii (placement) and the layer cull distances,
so at x4 more cells are placed, but beyond 20..80 units their blades are shrunk to the sparse tufts. [measured, finding 6]
Not the cell pool, the radius-40 cell switch or a per-model LOD (finding 5).

## Fix
**Implemented (reopened round, xc1de-feature, feature/grass-ring-2), gfx_ns2.cpp section 3, data only, no re-lift:**
- Dense ring (`foliage_dense`, called from `foliage_record` at chunk load, before the game parses the grid): each kind-3 group with cell
  select (+5) neither 1 nor 2 is converted when the dense factor d = min(f, 1.5) (`grass_dense`, `kGrassDenseMax`) is above 1 and the
  level bias reads: +5 = 1 (10-unit cells), level = 2 x (level + bias) - bias (Colony 9: 7 -> 14), radius 50 x d. Live changes write only
  its radius (`grass_dense_radius`: 50 at x1, 75 at x1.5+); cell select and level never change live. A chunk loaded with d = 1 keeps its
  5-unit group (`kDenseKept`, radius untouched) and the live line says "dense ring: console until the next area load". Load line:
  `...; dense ring: radius 75 (1 group(s) to 10-unit cells, level 7 -> 14, console 50)`; live: `..., dense ring radius 75 -> 50`.
- d is capped at 1.5, not 2, by the probe (step 0) and a walking run: with d = 2 the cell pool ran dry at moments while walking at x4
  (free bytes down to 0, two nodes < 1 KiB) and the game thread was ~14 fps slower (below); d = 1.5 keeps ~1.9 MiB of 3.5 free.
  No pool extension (step 2): not done (the pool's lifetime per X and its resets would have to be read first; a follow-up if a larger ring
  is wanted).
- Perf caps: layer fade distances `grass_layer` = v0 x min(f, 4); sparse group radii `grass_radius` = min(r0 x min(f, 4), max(r0, 300)).
  Material fade ends keep the full factor (`grass_mat_end` -> `grass_scaled(e0, f)`, up to 300): x6 / x8 now differ from x4 only there.
- Text: key docs (grass_distance, grass_probe), F1 option (zh/en) and launcher hint describe the dense ring (x1.5+, from the next area
  load when an area was loaded at x1) and the x4 cap.
- Measured (walk_grass.tt, all: reference.ini (4K, DLSS K at native, lock_render_size 1) + `-DebugMode -Set xc1de.fps=120,
  xc1de.grass_distance=N,xc1de.grass_probe=1,prof.sample_hz=250,gfx.shadow_scale=4`; fixture film-0027 slot 2, ma0101 loaded and shot
  `loaded` checked; two 10 s windows inside PERF_MEASURE..END (the third holds the end shot write); game thread guest-83 samples over the
  `walk` label; OBS: no obs / GameSentenceMiner process at the end of the runs, no stall signature (worst frame <= 19 ms, 0 over 2x the
  median in every measured window)):
  | run | DLL | fps | 1% low | render idle ms | game busy / grass incl. | 0x6a87e0 / 0x6a6ec0 | pool free KiB (min) |
  |---|---|---|---|---|---|---|---|
  | x1 `20261214-121652` (= before: x1 changes nothing) | b520914's code, d n/a | 114.0 / 115.2 | 68.8 / 69.5 | 0.0-0.1 | 4745 / 418 | 67 / 94 | 2614 |
  | x4 before `20261214-122602` | dev 55194a0 | 114.5 / 114.8 | 70.3 / 72.0 | 0.1-0.2 | 5433 / 1157 | 496 / 417 | (no probe) |
  | x4 after d=2 `20261214-120912` | 4cd692a+dirty (d=2) | 98.8 / 98.0 / 97.1 | 62-67 | 3.5-4.3 | 9359 / 1483 | 488 / 393 | **0** (2 s of 48) |
  | x4 after `20261214-123326` | 4896e3b+dirty (d=1.5 = b520914) | 111.4 / 113.7 | 73.5 / 75.0 | 0.8-1.2 | 7371 / 1319 | 461 / 428 | 1961 |
  | x8 before `20261214-124220` | dev 55194a0 | 115.5 / 115.2 | 77.9 / 75.2 | 0.1-0.2 | 5814 / 1405 | 585 / 484 | (no probe) |
  | x8 after d=2 `20261214-121254` | 4cd692a+dirty (d=2) | 85.3 / 89.2 / 97.8 | 62-68 | 1.8-2.8 | 10303 / 1605 | 586 / 390 | 1077 |
  | x8 after `20261214-124757` | b520914 clean | 116.0 / 116.0 | 101.8 / 102.0 | 0.0 | 6777 / 1120 | 406 / 365 | 1952 |
  Reading: the caps take x8's grass game-thread samples below the old x8 (1405 -> 1120; the 0x6a87e0 / 0x6a6ec0 chains 585/484 -> 406/365).
  The wider dense ring costs game-thread time outside the grass functions too (busy 5433 -> 7371 at x4: more instances recorded and
  drawn) and ~1-3 fps at x4 in this window; the x8 after run held 116. Runs of one build vary by 1-2 fps (TESTING.md), so x4 / x8 after
  are about at the cap. The sandbox does not reproduce the user's x8 drop (before x8 holds 115 here); not measured: Gaur Plain (no fixture).
  Look: shot `loaded` x1 vs x4 after (same camera): edge density (mean |dx|, x 2100..3100, 40-px bands) y 1160..1280: 2.1 / 4.2 / 4.9 / 8.2
  -> 4.8 / 9.6 / 9.2 / 11.4 (the dense carpet reaches further); near bands y 1400..1520: 18.9..17.9 -> 15.6..16.5 (near grass a little
  shorter at x4: finding 11, out of scope, see the plan).

**Review round 2 (xc1de-feature), one rule:** a dense group is converted only when the factor can actually be applied, and a
converted group always has its radius written by us.
- `foliage_dense` converts when grass_dense(want) > 1 and `xc1de_fx_arena::can_enlarge()` (new: armed and the whole block pool reserved,
  the fixed parts of fx_arena rule 5); otherwise "console (the enlarged effect arena cannot come: grass stays at the console's)". A held
  load (arena only late) still converts.
- `foliage_record` now always calls `foliage_write`, also at f = 1: a converted group gets grass_dense_radius(f) (50 while held; before,
  the raw data radius 10 stayed, which fn 0x6a3ba0 reads on 10-unit cells). If want drops back to 1 before the arena arrives, the chunk
  stays at factor 1 with radius 50 on 10-unit cells at the doubled level = the console's ring.
- Bias re-level independent of the factor: `grass_relevel_due` (converted group, bias >= 0, bias != bias0) makes `grass_apply` write a
  chunk whose factor is unchanged; the watcher posts a pass when grass_level_bias() changes. Live line: ", N dense group(s) re-levelled
  for bias A -> B". Still not exercised (the bias is 0 from 6 s on in every run).
- Load line: `...; dense ring: ...; setting xW[, held (the console's until the enlarged effect arena is in place)]` (f stays first).

**Proposed (reopened, for xc1de-feature), data only, no re-lift.** In gfx_ns2.cpp section 3 (`foliage_layout` / `foliage_write`):
0. First step, a probe (debug key, extend `[xc1de] grass_probe`, gfx_ns2.cpp ~1640): sum the free list's sizes ([node+0x1c], walking
   +0x28 from [X+0x120]) and log min/max free **bytes** per second, plus the count of walks that ended on an empty pool if it can be
   read cheaply. That gives the console ring's real pool use (finding 13 only knows "empty or not") and sizes step 2.
1. At chunk load (the hook, before the game parses the grid), for each group with kind (+1) == 3 and cell select (+5) not 1 or 2, when
   the dense factor d > 1: write +5 = 1 (10-unit cells: fn 0x6a3ba0 then reads the data radius), level (+0) = 2 x (level + bias) - bias
   (same 0.71-unit sample spacing; bias = [[main+0xc0fd10]+0x3b18], 0 in Colony 9; level + bias is capped at 60 by fn 0x69fc60) and
   radius (+8) = 50 x d. Live changes then only rewrite the radius of a converted group (50 x d, 50 at x1, which is the console's ring
   on 10-unit cells). Never change +5 or the level live (finding 12: the group's placed cells keep 5-unit indices and the bitmap stops
   covering them); a chunk loaded at x1 keeps its 5-unit group until the next area load (one log line, like the held groups). Bitmap:
   n = 2 x (int)(R/10) + 1, R <= 300 -> n <= 61, 3721 bits, inside the 0x2000 bytes.
2. Pool room: a ring of radius 50 x d needs about d^2 times the dense group's console pool use. Add a second free block to the cell
   pool when X is seen (fx_arena already tracks X: `xc1de_fx_arena::last_x()`): one node from a host-reserved guest block, its own
   physical chain (+0x38 / +0x40 = 0), size at +0x1c, linked at the free list's tail ([X+0x128], +0x28 / +0x30). The node header
   (0x60 bytes) and the split path in the allocator (0x6a2e90..0x6a2f28) must be read in full first; X is per area (re-add per X).
   Without it, cap d so the probe of step 0 shows the pool never empty in a dense field.
3. The dense factor: not grass_distance itself. Suggested d = min(f, 2) at first (x2 -> radius 100, 4x the dense cells; x4..x8 -> 100),
   raised once step 0/2 and a walking perf run with the user's shadow_scale 4 show room. The user said x4 would be enough if the
   ring grew: x4 -> d = 2 already doubles the visible ring.
4. Material ends: keep them, but cap each at the larger of its console value and the dense ring radius (50 x d) or 300: at x4..x8
   they are already at the 300 cap, so this changes nothing there; it keeps x1.5..x3 consistent with the ring.

**Performance at x6 / x8 (proposals, each to be measured with the walking script below at the user's shadow_scale 4):**
- a. Cap the layer distances (`grass_layer`, gfx_ns2.cpp:1245, uncapped today): ma0101's rock layer 300 becomes 2400 at x8, every
  layer's static instances are BVH-culled and appended per frame (fn 0x6a6d80 -> 0x6a70a0, finding 14: the growth x1 -> x4 -> x8
  is in these per-frame instance lists, not in the cell walks; finding 16: the 0x742de0 -> 0x6a6ec0 chain 114 -> 501 samples x1 -> x8).
  Cap at max(v0, 600) (or v0 x min(f, 4)): beyond ~600 units a grass model is a few pixels. Expected gain: part of the ~0.3 ms a
  frame of that chain at x8.
- b. Cap the sparse groups' radius growth at x4 (radius x min(f, 4), still <= 300): the fn 0x6a00c0 -> 0x6a87e0 per-frame cost
  (65 -> 489 -> 646 samples, finding 16) follows the placed cells, which grow with radius^2; past x4 the sparse tufts beyond 120
  units are tiny. With both caps, x6 / x8 would cost what x4 costs; then x6 / x8 differ from x4 only by the dense factor d.
- c. Drop x6 / x8 from F1 and the launcher unless d (Fix step 3) is tied to them: today they add the game-thread time of
  finding 16 and a visible gain only in the far sparse tufts.
- d. Not proposed: the cell walks (2..7 samples at every factor) and the instance arena are not where the time goes.
- Next measurement (one run per variant, walk_0037.tt): x4 and x8 with `-Set gfx.shadow_scale=4` (the user's setting), and the same
  with caps a + b once implemented; report render idle and the 0x6a87e0 / 0x6a6ec0 samples.

First round, implemented (gfx_ns2.cpp section 3): `foliage_layout` also finds the material table (MT = chunk + [chunk+4], records at MT + [MT+0x10],
count [MT+0x14] <= 256, 0x34 bytes, start/end finite, 0 <= start <= end <= 100000; otherwise `nmats` = 0 and the materials are left alone).
`FoliageChunk` keeps `mstart`, `mend0`, `mend_now`; `foliage_write` stores `grass_mat_end` (= `grass_radius`: end * f, capped at max(end, 300);
a (0, 0) record is left alone) at +0x1c, the same plain stores under the same ownership rules; `foliage_unchanged` checks them. No line to
hold live. Load and live log lines carry "N of M material fade end(s)" / "N material fade end(s) changed". Key text updated (keys.tsv,
key-docs.tsv). The end cap at the largest group radius (risk a) was not needed (see Verify of risk a below).

## Regression check
`tests/tt/field_0032_check.py` (field_0032.tt, unchanged) now also requires the ma0101 load line at x4 to report 6 material fade ends raised
and both live changes (x4 -> x1, x1 -> x4) to change them.
- Before (no fix; the log format of dev, run of a branch without this change `sandbox\map-distances-visible\runs\20261213-202611`): FAIL
  ("0 material fade ends raised (want 6)", "live x4->1 moved no material fade end", "live x1->4 ...").
- After: `F:\Games\XB\work\sandbox\grass-ring\runs\20261213-220327`: agent-run PASS (errors 0), field_0032: PASS; load "x4: 4 of 4 grid radius(es),
  8 of 8 fade distance(s) raised, 6 of 6 material fade end(s) raised"; live x4 -> x1 and x1 -> x4 each change 6.
  Settings: xc1de.fps=120 (-Set), grass_distance unset in the ini and driven by the script's @config; rest = tests/ini/reference.ini.
- Look (reported, not gated): band edge density y560 / y600 / y640, x4_load 5.13 / 8.81 / 10.53, x1_live 2.64 / 5.77 / 9.35, x4_live 4.39 / 8.76 /
  11.23 (x1 against x4 differs by 2.5 / 3.0 / 1.2, over the +-0.5 wind noise). Shot x4_load: dense full-size grass to the shoreline.
- Risk a (hard edge, end 320 vs radius 120 at x4): not visible in x4_load / x4_live (grass thins out evenly to the shore); no cap added.
- Risk b (GPU cost), new script `tests/tt/perf_rotate_grass.tt` (perf_rotate with save slot 2: grass in view; perf_rotate's newest save is a
  night street), one run each, place checked (ma0101 loaded, shot `loaded`), window PERF_MEASURE..END (hitch windows 160 s / 170 s):
  x1 run 20261213-220719: 115.9 / 115.6 fps, replay 5.5 / 5.4 ms, present 3.1 / 3.2, 1% low 96.0 / 93.1, gpuWait 0.
  x4 run 20261213-221019: 115.7 / 115.9 fps, replay 5.4 / 5.4 ms, present 3.2 / 3.2, 1% low 93.6 / 95.4, gpuWait 0.
  No measurable cost at 120 fps pacing on this GPU (settings: xc1de.fps=120, xc1de.grass_distance=1 / 4 (-Set)).

Reopened round (implemented): `tests/tt/field_0032_check.py` also requires the ma0101 load line to report the dense group converted with
radius 50 x min(F, 1.5) (`dense ring: radius 75 (1 group(s)`) and the live changes x F -> x1 / x1 -> x F to move its radius 75 -> 50 / 50 -> 75.
- Before: `py -3 tests\tt\field_0032_check.py F:\Games\XB\work\sandbox\grass-ring\runs\20261213-221638` (the first round's build, no dense
  conversion): FAIL ("Colony 9 load line: dense ring None, want radius 75 ...", "live x4->1: dense ring radius None", "live x1->4 ...").
  (Checked with 100 while d was 2; the same three lines fail with 75.)
- After: `F:\Games\XB\work\sandbox\grass-ring-2\runs\20261214-123936` (b520914, clean): agent-run PASS (errors 0), field_0032: PASS; load (75, 1 group), live 4->1 (75 -> 50),
  1->4 (50 -> 75), material ends 6 / 6 / 6, arena 8192 KiB, no overflow. Settings: xc1de.fps=120 (-Set), grass_distance unset (script @config).
- Pool check (grass_probe free bytes, walk_grass.tt at x4 / x8 with shadow_scale 4): pool empty in 0 of ~16.5k samples, free >= 1952 KiB
  (runs 20261214-123326, -124757); with d = 2 it reached 0 (run -120912), which is why d is 1.5.
- New scripts: `tests/tt/walk_grass.tt` (walking perf + pool), `tests/tt/ring_grass.tt` (same-camera look at a load-time factor).

Proposed for the reopened fix (the first round's check stays):
- Log check (extend field_0032_check.py): the ma0101 load line at x4 reports the dense group converted ("1 dense group(s): 5-unit ->
  10-unit cells, radius 50 -> 100" or similar); live x4 -> x1 -> x4 changes its radius only (never +5 / level); a chunk loaded at x1
  says its dense ring waits for the next load. Fails today (no such line).
- Pool check (grass_probe with free bytes, step 0): after load + 20 s at the chosen top factor in Colony 9, pool empty in 0 samples
  while walking (scratch walk script below, to be committed as tests/tt/walk_grass.tt). Today's poke at radius 150 fails it (finding 13).
- Look (reported): `flat` shot x1 vs x4 from ring_0037.tt (commit it as tests/tt/ring_grass.tt): the tall dense carpet reaches past the
  x1 edge (bands y 1160..1280 of finding 11 rise, the near bands do not fall below x1's by more than the wind noise).
- Perf: walking runs x1 / x4 / top factor, with `-Set gfx.shadow_scale=4` (the user's setting), one each.
Review round 2: `tests/tt/field_0037_boot_check.py` reads every load line (written factor, setting, held); a held load with a dense
group (forced by the debug key `[xc1de] grass_hold_s = 120` in field_0037_boot.tt) must say radius 50, the probe must read 50 in the
chunk (radii now read from guest memory, not the record) while it is at x1, and the live raise after the hold must move it 50 -> 75;
no load with the setting > 1 may keep a dense group. `field_0032_check.py` flags "dense ring: console (" on any load with factor > 1.
- Before (fix not in, test infra in, 174d169): `F:\Games\XB\work\sandbox\grass-ring-2\runs\20261214-134812`: agent-run PASS (errors 0),
  field_0037_boot FAIL: "ma0101/bin held: probe read dense radius ['10'] in the chunk, want 50", "live raise ... (10, 75), want 50 -> 75".
- After (f739057): `...\runs\20261214-135437`: agent-run PASS (errors 0), field_0037_boot PASS (held ma0101 at 100.6 s: radius 50, probe 50,
  raise 50 -> 75 at 124 s; bias -1 -> 0, constant). Settings both: xc1de.fps=120, grass_distance=4, grass_probe=1, grass_hold_s=120 (-Set),
  debug.enabled (agent-run -DebugMode); rest tests/ini/reference.ini.
- field_0032 (f739057): `...\runs\20261214-141506`: agent-run PASS (errors 0), field_0032 PASS (load 75 / 1 group, live 75 -> 50, 50 -> 75,
  materials 6/6/6, arena 8192 KiB, no overflow). Settings: xc1de.fps=120 (-Set), grass_distance unset (script @config).
- fx_arena_kb = 0 (f739057): `...\runs\20261214-141837`: agent-run PASS (errors 0); ma0101 loads "x1: 0 of 4 grid radius(es) ...; dense ring:
  console (the enlarged effect arena cannot come ...); setting x4, held", no live write at all. Settings: xc1de.fps=120, grass_distance=4,
  grass_probe=1, fx_arena_kb=0 (-Set), -DebugMode.
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->
- Review round 2: debug key `[xc1de] grass_hold_s` (kDebugKeys, key-docs.tsv, MODIFICATIONS.md): holds grass for N s as if the enlarged
  arena were late. Kept (promoted): field_0037_boot.tt needs it to reach the held path. grass_probe's radii are now read from the chunk.
- Reopened round (xc1de-feature): `[xc1de] grass_probe` (existing debug key) now also logs the cell pool's free KiB (sum of [node+0x1c]) and
  the smallest largest free node per second. Kept (promoted: key-docs.tsv text updated): it is how the dense factor cap was chosen and how
  a larger one would be checked. No other probe.
- Reopened investigation (2026-12-14): none added in code; existing debug keys `[xc1de] grass_probe`, `[prof] sample_hz` and the D1 poke
  file only. Proposed: grass_probe free-bytes (Fix step 0).
- None added in this change. The investigation used the existing D1 poke file (`XC1DE_GFX_POKE_FILE`, debug mode) with a scratch script and
  watcher outside the repo.

## Verify steps
1. Daytime Colony 9 outskirts (grass field towards the shore), grass distance x1, then load the area again (warp or load a save):
   note where the tall dense grass around Shulk thins to short meadow.
2. Set x4 (or x1.5 and up), then warp / load the area again (the dense ring is set up as the area loads): the tall dense carpet
   reaches about half again as far before it thins. Switching x4 -> x1 -> x4 live afterwards shrinks and regrows it as you move.
3. Walk around at x4 and at x8 for a minute: the far edge of the dense grass fills in as you move (no holes that stay), and the frame
   rate is close to x1's (x8 should no longer be slower than x4 by much).

## History
- 2026-12-13 21:18: new
- 2026-12-13 21:18: status triaged -> in-progress; branch  -> feature/grass-ring
- 2026-12-13 22:10: investigated (xc1de-investigator): cause = the foliage materials' fade end (chunk+[chunk+4], +0x1c), measured by poke in run 20261213-215656; fix proposed for xc1de-feature
- 2026-12-13 22:30: implemented (xc1de-feature): material fade ends scaled in the chunk hook and live writer; field_0032 check extended; fix-ready
- 2026-12-13 22:14: status in-progress -> fix-ready
- 2026-12-13 22:45: review fixes. (1) Live: while any group is held at radius 40 (its cell routine would change), the chunk's material ends
  are capped at the largest group radius in effect (the material -> group link is not in the data), and the live line says "dense ring: full
  at next area load". Held groups occur in areas whose level + [[main+0xc0fd10]+0x3b18] reaches 6 with a radius crossing 40 live; Colony 9
  (level bias 0) has none, only the title map's ma0000 line held some (seen in the log). (2) Material records are validated one by one (bad
  ones skipped, one warning "N of M material record(s) rejected" with the map's chunk name). Proof: build-dll ok, check.ps1 ok, field_0032
  PASS (run F:\Games\XB\work\sandbox\grass-ring\runs\20261213-221638, same settings as 20261213-220327; load 6 raised, live 6/6).
- 2026-12-13 22:21: status fix-ready -> verifying
- 2026-12-13 (user, dev @ ec43153): the difference is noticeable; no problems between areas, no crash. Resolved. Follow-ups: 0038 (Tephra Cave frame stalls), 0039 (x8).
- 2026-12-13 23:48: status verifying -> resolved
- 2026-12-14 (main session): reopened: the user sees the dense ring unchanged at 8x vs console (Evidence). Next: investigate
  (xc1de-investigator): reproduce with screenshots at x1 / x4 / x8 from the same camera in a grass field (Colony 9 outskirts),
  find what actually bounds the ring, propose the fix. Also: where the frame time goes at x6 / x8 (the user cannot hold 120 fps
  there) and any cheap optimisation of the grass path (instances, cull, arena), measured. Perf runs need OBS closed or noted.
- 2026-12-14 10:29: status resolved -> reopened
- 2026-12-14 10:29: status reopened -> in-progress; branch feature/grass-ring -> feature/grass-ring-2
- 2026-12-14 12:00: investigated (xc1de-investigator): the ring is grid group 0 (kind 3, cell select 0) whose radius fn 0x6a3ba0 hard-codes to 50; measured by poke (run 20261214-105019, dense carpet to the shore, cell pool then empty half the time); perf x1/x4/x8 turning and walking measured (game-thread grass 0.4 / 1.0 / 1.25 ms a frame, in per-frame lists 0x6a87e0 / 0x6a6ec0); fix proposed (convert the group at load to 10-unit cells, pool room, layer/radius caps) for xc1de-feature
- 2026-12-14 13:00: implemented (xc1de-feature): dense group converted at load (10-unit cells, level doubled, radius 50 x min(f, 1.5),
  live radius only); layer fades and sparse radii capped at x4; grass_probe free bytes. d = 2 ran the pool dry while walking and cost
  ~14 fps on the game thread, so d = 1.5. Walking x1/x4/x8 with shadow_scale 4 before/after in Fix; field_0032 PASS (20261214-123936).
- 2026-12-14 13:01: status in-progress -> fix-ready
- 2026-12-14 (review of 3439403, main session): two findings. (1) gfx_ns2.cpp foliage_dense bakes the level bias read at decompress time
  ([[main+0xc0fd10]+0x3b18]) into the stored level 2*(lv+bias)-bias; fn 0x69fc60 adds the live bias and caps at 60, and grass_fine_cells treats
  the bias as changeable: if it differs from the load-time value the converted ring no longer matches console density. Establish with
  grass_probe (bias at each chunk load and on live writes: boot / first area / area change / quality change); if it can differ, keep the
  load-time bias per chunk and re-convert on a change. (2) A chunk loaded while the factor is held at 1 (arena not enlarged yet) is marked
  kDenseKept forever and logged "loaded at x1": convert from `want` (radius 50 = console) and log "held". Both to fix with runs
  (boot at grass_distance=4; field_0032 check extended for the dense line on the first area).
- 2026-12-14 (xc1de-feature, review round): both findings addressed.
  Finding 1 (level bias): measured with grass_probe in boot run 20261214-130537 (`-DebugMode`, grass_distance=4, grass_probe=1, script
  field_0037_boot.tt): unreadable until 4.3 s, 0 from 6.5 s, never changed through the title map (14 s), the load of Colony 9 (101 s) or any
  later point; every load line and live line reads bias 0 (also 20261214-131344, field_0032: live x4->1->4 lines say "level bias 0").
  So the load-time value equals the live one in everything reachable by script (boot, first area, area change); a change by the in-game
  quality menu could not be scripted and was not seen. Safety net added anyway: FoliageChunk.bias0 keeps the load-time bias; foliage_write
  (every live write) re-levels a converted group as 2*(orig+b)-b when the live bias b differs. Not exercised (bias never differs).
  Finding 2 (held): foliage_dense now decides from `want`, not from the factor written; a chunk loaded while held converts (radius stays
  50 = console until the arena arrives, then grass_apply raises it as for any converted chunk) and its dense line says "held at the
  console's radius until the enlarged effect arena is in place". The kept line no longer says "loaded at x1" ("factor 1 at load").
  NOT exercised by a run: with the arena reserved at 4.3 s the first foliage chunk (ma0000, 14 s, no dense group) already loads at
  x4 not held, so the held path is verified by reading only.
  Checks: tests/tt/field_0032_check.py now requires "at bias N" on the dense line and no kept dense group at x4; new
  tests/tt/field_0037_boot.tt + field_0037_boot_check.py (boot at x4, bias constant, no kept dense group). Before: field_0032_check on
  20261214-123936 FAIL (no bias on the dense line); after: 20261214-131344 PASS (settings: xc1de.fps=120 -Set; others ini). Boot check
  20261214-130537 PASS (settings: xc1de.fps=120, xc1de.grass_distance=4, xc1de.grass_probe=1, debug.enabled via -DebugMode).
  check.ps1 ok, build-dll ok. Diagnostics added: probe line "grass probe: level bias A -> B" in grass_probe (existing debug key, kept).
- 2026-12-14 (review round 2 of a7a9abf, main session): five findings; rule for the fix: a dense group is converted only when the
  factor can actually be applied, and a converted group always has its radius written by us. (1) gfx_ns2.cpp:1478: a dense group
  converted while held (f = 1) draws at its raw data radius (10: cell select 1 makes fn 0x6a3ba0 read rec+8, foliage_write is not
  called at f = 1) while the log says 50; write grass_dense_radius(f) at conversion (radius_now to match), also correct when want
  drops back to 1 before the arena arrives. (2) :1374: conversion even when the arena will never be enlarged (fx_arena_kb = 0
  promises console grass): convert only when the arena can be enlarged. (3) :1376: the bias re-level runs only on a factor change
  (grass_apply skips factor == f): re-level converted chunks whenever the bias differs from bias0. (4) field_0037_boot_check.py:143:
  a held load logs "x1:" and the x4 regex skips it; log want and f on the load line, check the held chunk's dense line and radius,
  with a real held load (forced by a debug key if needed). (5) field_0032_check.py:74: the kept-dense check matches text never
  logged and misses x1.5; match "dense ring: console (" on any load whose factor > 1.
- 2026-12-14 (xc1de-feature, review round 2): all five findings fixed (Fix "Review round 2"); before FAIL 20261214-134812, after PASS
  20261214-135437; field_0032 PASS 20261214-141506; fx_arena_kb=0 run 20261214-141837 shows no conversion. build-dll ok, check.ps1 ok.
- 2026-12-14 14:22: status fix-ready -> fix-ready
- 2026-12-14 15:12: status fix-ready -> verifying
- 2026-12-14 evening (user, dev @ 477f590): the dense grass ring extends at x4 and x8. Resolved.
- 2026-12-14 21:58: status verifying -> resolved
