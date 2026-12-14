---
id: 0037
title: Grass distance extends only the sparse far tufts, not the dense grass ring
type: feature
status: in-progress
severity: S4
area: gfx
found_in: dev@3f9ad4b
branch: feature/grass-ring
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

## Root cause
The dense ring's radius is the **fade range of the foliage chunk's grass materials**, a third table of the same chunk that
gfx_ns2.cpp section 3 (`foliage_layout` / `foliage_write`, gfx_ns2.cpp:1170 / :1276) does not know: MT = chunk + [chunk+4],
records at MT + [MT+0x10], count [MT+0x14], 0x34 bytes, fade start at +0x18 and **end at +0x1c** (2..20/40/50/80 on every map).
fn 0x69f8e0 hands (start, 1/(end-start)) to the grass shader each frame grass is drawn (findings 1-3), so blades fade out by the
end distance however far the grid places them: grass_distance raises the grid radii (placement) and the layer cull distances,
so at x4 more cells are placed, but beyond 20..80 units their blades are shrunk to the sparse tufts. [measured, finding 6]
Not the cell pool, the radius-40 cell switch or a per-model LOD (finding 5).

## Fix
Proposed (for xc1de-feature; no re-lift, no new hook: the chunk hook and the slot-2 live writer of 0032 already own the buffer):
1. `foliage_layout`: also find MT (offset [d+4], then [MT+0x10] / [MT+0x14], 0x34 * count inside the chunk, count <= 256, every
   start/end finite, 0 <= start <= end <= 100000; on any failure leave the materials alone and keep the rest working, as the grid).
2. `FoliageChunk`: console ends `mat_end0`, current `mat_end_now`; `foliage_record` reads them; `foliage_unchanged` checks them.
3. `foliage_write`: end' = `grass_radius(end0, f)`-style scaling (end * f, capped at max(end, 300)); leave start alone; leave a
   (0, 0) record alone (it means the 7000/8000 default). Live: no line to hold (the value only feeds the shader, re-read each frame
   by 0x69f8e0), so it applies on the next drawn frame, unlike the radii.
4. Log line: add "N material fade end(s)" to the load / live lines (`field_0032_check.py` parses them: keep the old part as is).
5. Text (F1 / launcher / key-docs for grass_distance): it now widens the dense grass around the player as well as the far tufts.
Risks to check: (a) a hard edge where a material's end now exceeds the placed radius (ma0101 at x4: end 320 vs radius 120; at
console material 1 already has end 80 vs radius 30, so the game itself lives with end > radius, but look at it); if it shows,
cap end' at the largest scaled group radius of the chunk. (b) GPU cost: blades past the old end were already placed and drawn
(shrunk), so the vertex work is the same; fragment work grows with the larger visible grass area: measure x1 vs x4
with `tests/tt/perf_rotate.tt` in a grass field (Colony 9 outskirts or Gaur Plain), check the place on the shots first.

## Regression check
Proposed: extend `tests/tt/field_0032.tt` / `field_0032_check.py`: the check asserts the load line for ma0101 at x4 reports
6 material fade ends raised and the live x4 -> x1 -> x4 lines change them (fails on dev @ 3f9ad4b: no such count). Plus the look,
reported not gated: the y 600/640 band edge density of a static-camera shot at x4 is above the x1 shot by more than the wind
noise (finding 6: +0.8..1.0 against +-0.5). Before (no fix, measured): run 20261213-215656, frames with console ends.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->
- None in code. The investigation used the existing D1 poke file (`XC1DE_GFX_POKE_FILE`, debug mode) with a scratch script and
  watcher outside the repo.

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-13 21:18: new
- 2026-12-13 21:18: status triaged -> in-progress; branch  -> feature/grass-ring
- 2026-12-13 22:10: investigated (xc1de-investigator): cause = the foliage materials' fade end (chunk+[chunk+4], +0x1c), measured by poke in run 20261213-215656; fix proposed for xc1de-feature
