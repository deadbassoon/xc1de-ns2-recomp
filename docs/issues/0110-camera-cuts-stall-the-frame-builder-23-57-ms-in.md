---
id: 0110
title: Camera cuts stall the frame builder 23-57 ms in the grass grid rebuild at grass distance 4 (cutscene presented 1% low 85 fps)
type: bug
status: in-progress
severity: S3
area: fps
found_in: dev@eb9897d
branch: feature/grass-place-host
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
From issue 0106 (R4-R6). In the Gaur Plain real-time cutscene (fixture `cutscene-glitch`) the presented frame cadence has
reproducible stalls at the camera cuts: 23, **57** and 23 ms (two runs, same times to 0.05 s), which make the presented 1% low
**84.8 fps** over the 20 s. The 57 ms one is the frame builder (guest-83) busy for ~52 ms in the grass grid walk
(`grass::GridWalkGroups` 0x69fc60 -> `0x6a0cc0` / `grass::CellWalkKind3` 0x6a3ba0) while main waits for the render job. With
`grass_distance 1` instead of the user's 4 the same cut costs 15.2 ms, the 154.8 s one disappears, and the 1% low is 99.7 fps.
The third stall (143.3 s, 23 ms) is not grass: a 55-61 MB texture-upload burst in one frame (render thread `uploads` 14 ms;
0106 ranked item 5). Any teleport (warp, cutscene cut, load-in) likely pays the same grass rebuild.

## Repro
1. Script: a copy of `tests/tt/cutscene_glitch_0073.tt` without the shot burst (0106 used
   `...\scratchpad\cutscene_perf.tt`: load, `stick left 0 1`, `wait 400`, `@log PERF_MEASURE`, `wait 2400`, `@log PERF_END`); add it
   as `tests/tt/cutscene_perf.tt` when this is worked on.
2. `agent-run.ps1 -Save cutscene-glitch -Script <it> -Seconds 210 -UserIni -DebugMode -Set
   prof.trace=<f>,prof.stall_ms=30,nvn.frame_csv=<f>` (and `xc1de.grass_distance=1` for the other side).
3. Frame csv: start-interval spikes in csv time 136.8-157.6 s at 143.3, 148.8, 154.8 s; `<trace>.stacks` holds the thread stacks.

## Expected / Actual
- Expected: a camera cut costs at most a few ms more than a normal frame (spread the rebuild, or make it cheap).
- Actual: 57 ms + 23 ms frames at grass distance 4; 15 ms at distance 1.

## Evidence
[measured] DLL fd2f70d (dev c2a45aa), the install's ini (`grass_distance 4`, `grass_dense_max 2.5`, `grass_extra_mb 96`):
- R4 `F:\Games\XB\work\sandbox\perf-round2\runs\20261218-160210` (+ sampler `work\prof\r2-cutscene.folded`, csv
  `r2-cutscene-frames.csv`): spikes 143.34 22.5 ms, 148.81 57.3, 154.81 22.5; presented 1% low 84.8.
- R5 `runs\20261218-160546` (trace `work\prof\r2-cutscene.trace` + `.stacks`, csv `r2-cutscene2-frames.csv`): 143.34 23.1,
  148.80 57.1, 154.85 22.9; 1% low 84.8. The 148.8 stall: `stall ended: 57.1 ms; CPU main 52.3, guest-83 51.8`; guest-83's guest
  stacks: `f_71006a3ba0 <- f_710069fc60 <- f_7100742de0 <- f_71006ced60 <- ...` (31 ms in) and `f_71006a0cc0 <- f_710069fc60 <- ...`
  (42.6 ms in); main in `job::WaitJobDone` under `frame::WaitRenderJob` 0x9b4d80. R4's sampler window holding the stall has more
  samples than the one before in `0x659f90`, `0x6a6700`, `0x6a11c0`, `0x6a3ba0` on guest-83.
- R6 `runs\20261218-160936` (`-Set xc1de.grass_distance=1`, trace `r2-cutscene-g1.trace`, `stall_ms 15`, csv
  `r2-cutscene-g1-frames.csv`): 143.33 23.8 (render thread: `texture_upload_kb +61463, uploads 14.0, replay 23.6`, builder
  waiting in an NVN call, CPU 3.0 ms), 148.85 **15.2**, no 154.8 spike; 1% low 99.7.
- RE (docs/re/grass.md): one group is walked per frame unless the first-frame flag `[grid+0x78]`; a kind-3 walk places at most 26
  cells; `0x6a0cc0` contains the cell pool free with neighbour merging inline (renderer-fx-arena.md).

Investigation 2026-12-18 (xc1de-investigator). Both runs: DLL fd2f70d (the R4-R6 DLL, copied from `work\sandbox\perf-round2`;
the branch's only change outside docs is `symbols.tsv`), `-UserIni` (install ini: `grass_distance 4`, `grass_dense_max 2.5`,
`grass_extra_mb 96`, 3840x2160 DLSS K; `xc1de.fps 120` from agent-run), fixture `cutscene-glitch`, script = the scratchpad
`cutscene_perf.tt` of 0106 (not yet in `tests/tt/`), 210 s, `-DebugMode`. Place checked in the log: `ma0301/bin: x4: 10 of 10 grid
radius(es) ... dense ring: radius 125`, `PERF_MEASURE` reached.
- R7 `F:\Games\XB\work\sandbox\cut-stall\runs\20261218-175347` [measured]: `-Set prof.sample_hz=2000,prof.sample_window_s=1,
  prof.trace=c110-g4.trace,prof.stall_ms=20,nvn.frame_csv=c110-g4-frames.csv` (all in `F:\Games\XB\work\prof\`) plus, from the
  environment (agent-run splits `-Set` on commas, so comma lists cannot go through it), `NXRT_PROF_SAMPLE_THREADS=guest-83,nvn-render`,
  `NXRT_PROF_SAMPLE_OFFSETS=f_71006a0cc0,f_71006a3ba0,f_71006a11c0,f_710069fc60`. Csv spikes 143.35 **22.9**, 148.92 **63.0**,
  154.91 **24.4** ms (same cuts; the sampler adds ~6 ms). The sampler delivered ~470 samples/s per thread, not 2000 (197206 samples
  in 210 s over 2 threads), so a 60 ms stall holds ~30-40 samples: function-level split only, the `+0x` host offsets are one
  sample each and were not mapped back to guest instructions.
  - Stall stacks of the 63 ms frame (`c110-g4.trace.stacks`, `stall ended: 63.0 ms; CPU main 61.3, guest-83 58.9`): guest-83 at
    20.5 and 32.5 ms in `0x6a11c0 <- 0x6a3ba0 <- 0x69fc60`, at 45.0 and 56.6 ms in `0x6a0cc0 <- 0x69fc60`. Same order as R5 (31 ms
    `0x6a3ba0`, 42.6 ms `0x6a0cc0`): first the placement, then the cell-list passes.
  - Sampler window `t155` (log 155.2 s = csv 148.9 s), guest-83 under `0x69fc60`, weight: `0x6a3ba0 -> 0x6a11c0` 32 %, `0x6a3ba0`
    self 25 %, `0x6a0cc0` self 15 %, kind 2 (`0x6a2fc0 -> 0x6a1ee0`) and `0x6a46e0` 12 %, `0x6a2260` / `0x6a2d40` / `0x99a8e0` /
    `0x99ab00` (binning, pool split, jitter) 2-5 % each. R4 (500 Hz, 10 s windows `t140+t150`, 76 samples under `0x69fc60`):
    `0x6a0cc0` self 30, `0x6a3ba0` self 15, `0x6a3ba0 -> 0x6a11c0` 20, `0x6a2d40/0x6a1030` 4, `0x99ab00` 2. So: placement
    (`0x6a3ba0` + `0x6a11c0`) ~60-70 % (~35-40 ms), the cell passes of `0x6a0cc0` ~15-40 % (~10-20 ms), the jitter generation
    `0x99ab00` and the pool split/free (`0x6a1030`, `0x6a0970`) under 5 %. The pool is not the cost.
- R8 `runs\20261218-175931` [measured]: as R7 without sampler, `-Set xc1de.grass_dense_max=1,prof.trace=c110-d1.trace,
  prof.stall_ms=15,nvn.frame_csv=c110-d1-frames.csv,diag.hitch_ms=12`; log: `dense ring: radius 75` (sparse groups still x4).
  Spikes 143.38 **27.8**, 148.92 **29.8** (`CPU main 28.6, guest-83 25.9`), 154.90 **16.3**. So of the 57 ms cut, ~28 ms is the dense
  ring going from radius 75 to 125, and ~15 ms more the sparse groups x4 + dense 50 -> 75 (distance 1: 15.2 ms).
- Sample arithmetic [read + measured]: the dense group at radius 125 = 26 x 26 10-unit cells x 14 x 14 samples = 132k ground
  samples; radius 75 = 16 x 16 x 196 = 50k; console (radius 50, 5-unit cells, 7 x 7) = 21.6k. R7 - R8 = 82k samples for ~30 ms:
  **~0.36 us (~1300 cycles) per sample** lifted, the per-sample terrain BVH walk + triangle tests (`0x6a11c0`) of `0x6a3ba0`.
- Read in the lift (now in docs/re/grass.md): the caller passes a camera-cut byte (`[x3+0xae3]`, `ldrb` at `0x742eb8` and `0x69f884`).
  With it, `0x69fc60` sets `[grid+0x78] = 15` and `[grid+0x6c]` bit 7, then makes **one pass per group (10 at ma0301), each walking
  every group** (not the round-robin one) and calling `0x6a0cc0` once; `0x6a3ba0` skips its 26-cells-per-walk cap while
  `[grid+0x78] != 0` (`0x6a45d0`) and flags every old cell outside the square for release at once (`0x100`, no fade). `0x6a0cc0`
  walks every cell of every group on every call (state step in u16 +2, release / free); after the first pass the walks return at
  once (camera cell unchanged), so passes 2-10 are 9 more full walks of all cell lists. New cells are placed in raster order
  (columns, then rows), not nearest first.
- Texture-upload frame at 143.35 s [measured]: 22.9 (R7), 27.8 (R8), 23.1 (R5), 23.8 (R6, distance 1) ms in every run, so it does
  not depend on the grass. R7 trace: the worst-interval zone is `nvn-render replay 20.9 ms`; R6's hitch line: `texture_uploads +66,
  texture_upload_kb +61463, pool_mirror_chunks_mb +44; render thread replay 23.6 (uploads 14.0)`, the builder waiting. Separate
  cause (render thread), **needs its own issue** (0106 ranked item 5): 61 MB of new textures + 44 MB pool mirror in the one frame of
  the cut, ~4.4 GB/s upload on the render thread.

## Root cause
[read + measured] A camera cut sets the caller's cut byte; `grass::GridWalkGroups` (`0x69fc60`) then rebuilds the whole grass grid
in that one frame on the frame builder (guest-83) with no per-walk cap, while main waits in `frame::WaitRenderJob`. The work is the
ground placement of every new sample: `0x6a3ba0` (per sample: jitter, terrain BVH walk, triangle tests in `0x6a11c0`, height bins)
at ~0.36 us per sample lifted, for ~132k samples of the x2.5 dense ring plus the x4 sparse groups (~35-40 ms), then 10 passes of
`0x6a0cc0` over every cell list (~10-20 ms). The console pays the same design for 21.6k dense samples; the port's dense ring x2.5
(6x the samples) and sparse x4 make it a 57 ms frame. Not the cell pool (free/split < 5 %), not the jitter generation.

## Fix
Proposed, in order of value per risk (each for `xc1de-feature`; (1)-(3) change no pixels, (4) does):
1. **Host `0x6a11c0`** (entry hook, as 0060 `grass_draw.cpp`): a pure test of one ground sample (`[x0+0xd0]`, `[x0+0xd8]`) against
   one triangle (`x1`: three u32 vertex indices, u32 mask +0x20 vs `[x0+0x70]`; vertices 8 bytes at `[[x0+0x58]+0x18]`), result in
   w0 (+ what it writes: read the whole function, 0x6a11c0..0x6a1790, first). Bit-exact float order (the lift uses `fp_fma32`:
   `std::fmaf`). Expected ~1/3 of the placement, ~12-15 ms off the cut; also speeds kind-2 (`0x6a1ee0`) and `0x6a46e0` walks
   and the normal 26-cell walks while moving.
2. **Host sample loop of `0x6a3ba0`** (`0x6a3fcc..0x6a43a4`: jitter `0x99ab00`, the terrain BVH descent `0x6a40c0..`, leaf
   triangles `0x6a41ac..`, bins `0x6a2d40`) or the whole function: another ~15-20 ms. Larger; do after (1) and re-measure.
3. **`0x6a0cc0` passes**: host replacement of the cell-list walk, or stop the cut's passes once a pass changes nothing (needs a
   proof from the lift that a no-change pass stays no-change with the next mask). ~5-15 ms.
4. Visible option, for the user to decide: at a cut, place only the console ring (dense radius 50, sparse radii x1) in the cut
   frame and let the extension fill in through the normal capped walks (write the group's last cell = -10000, the game's own
   "incomplete" sentinel `0x6a46b0`, so it is walked again): far grass (50-125 units) then fades in over ~1-1.5 s (one group per
   frame, 26 cells per walk, raster order). Removes ~40 of the 57 ms without host code.
The texture-upload frame (22-28 ms at 143.35 s) is not grass: file it as its own issue (render-thread uploads of the cut).

## Regression check
The repro's frame csv: no start interval over 2x the median at 148.8 s with `grass_distance 4` (today 57 ms), presented 1% low
over the measured span within 5 fps of the `grass_distance 1` run.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-18 16:12: new
- 2026-12-18 16:14: status new -> triaged
- 2026-12-18 17:48: status triaged -> in-progress; branch  -> feature/cut-stall
- 2026-12-18 18:10: investigated (runs 20261218-175347, -175931): cause found, placement + 10 cell passes at a cut; fixes (1)-(4) proposed; texture-upload frame needs its own issue
- 2026-12-18 18:06: status in-progress -> triaged
- 2026-12-18 (main session): investigation merged into dev; the profile script is now tests/tt/cutscene_perf.tt. Next: the user picks among Fix 1-4 (1+2 host replacements, bit-exact; 4 is visible). The texture-upload frame at 143.35 s moved to its own issue (0111).
- 2026-12-18 (main session): user's decision: do Fix 1 (host 0x6a11c0) and Fix 2 (host sample loop of 0x6a3ba0), bit-exact, no visible change; Fix 4 (visible fade-in) not chosen; Fix 3 only if proven from the lift. Next: xc1de-feature.
- 2026-12-18 18:27: status triaged -> in-progress; branch feature/cut-stall -> feature/grass-place-host
