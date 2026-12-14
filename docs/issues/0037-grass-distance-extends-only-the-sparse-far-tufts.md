---
id: 0037
title: Grass distance extends only the sparse far tufts, not the dense grass ring
type: feature
status: in-progress
severity: S4
area: gfx
found_in: dev@3f9ad4b
branch: feature/grass-ring-2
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

## Root cause
The dense ring's radius is the **fade range of the foliage chunk's grass materials**, a third table of the same chunk that
gfx_ns2.cpp section 3 (`foliage_layout` / `foliage_write`, gfx_ns2.cpp:1170 / :1276) does not know: MT = chunk + [chunk+4],
records at MT + [MT+0x10], count [MT+0x14], 0x34 bytes, fade start at +0x18 and **end at +0x1c** (2..20/40/50/80 on every map).
fn 0x69f8e0 hands (start, 1/(end-start)) to the grass shader each frame grass is drawn (findings 1-3), so blades fade out by the
end distance however far the grid places them: grass_distance raises the grid radii (placement) and the layer cull distances,
so at x4 more cells are placed, but beyond 20..80 units their blades are shrunk to the sparse tufts. [measured, finding 6]
Not the cell pool, the radius-40 cell switch or a per-model LOD (finding 5).

## Fix
Implemented (gfx_ns2.cpp section 3): `foliage_layout` also finds the material table (MT = chunk + [chunk+4], records at MT + [MT+0x10],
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
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->
- None added in this change. The investigation used the existing D1 poke file (`XC1DE_GFX_POKE_FILE`, debug mode) with a scratch script and
  watcher outside the repo.

## Verify steps
1. Daytime Colony 9 outskirts (grass field towards the shore), launcher or F1 grass distance x1: note where the dense grass thins to short meadow.
2. Switch to x4 (live, no reload): the next frame the full-size grass reaches much further (to the shoreline).
3. Walk around at x4 for a minute: no hard edge in the grass, no frame-rate loss against x1.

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
