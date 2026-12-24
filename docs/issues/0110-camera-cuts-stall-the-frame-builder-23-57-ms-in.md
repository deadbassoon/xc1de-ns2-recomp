---
id: 0110
title: Camera cuts stall the frame builder 23-57 ms in the grass grid rebuild at grass distance 4 (cutscene presented 1% low 85 fps)
type: bug
status: verifying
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

**Done (feature/grass-place-host): Fix 1 and Fix 2**, `xc1de/src/features/grass_place.cpp` (the 0060 pattern), on by default
(`[xc1de] native_grass_place`, 0 = the game's code):
- Fix 1: `0x6a11c0` in host code through an entry hook (every caller: the kind-2 walk, `0x6a46e0`, the moving walks).
- Fix 2: the kind-3 sample loop (`0x6a3fe4..0x6a43a4`) in host code from the second sample of each cell: mid-function hooks at
  `0x6a3fcc` / `0x6a4394` (the two places between samples) run the remaining samples (jitter, mesh boxes, grid BVH, leaf
  triangles inline, height list and merge, colour variation, bins), then set x22 = n - 1 so the game's code leaves the loop;
  the instance BVH (`0x6a2260`), the bins (`0x6a2d40`) and the twister refill (`0x652b00`) stay lifted and are called with the
  game's stack and frame records. The twister draws (`0x99ab00` / `0x99a8e0` / `0x99a9c0`) are native, same order.
- Both bit-exact (A/B below). The module checks the hash of the three function bodies, FMA, and that the lifted functions exist.
- Fix 3 not done (not proven from the lift that a no-change pass stays no-change), Fix 4 not wanted.
- **Needs a re-lift**: `xc1de/sites/sites-main.txt` gains `entryhook 71006a11c0`, `midhook 71006a3fcc`, `midhook 71006a4394`,
  `midhook 71006a43a4` (the last only used by the A/B). After install the user runs **Set up** (lift + build). Without the new
  lift the module arms but its hooks never fire: the game's code runs, as today (the smoke run below).
- Measured on a test exe lifted with these sites (`F:\Games\XB\work\measure\grass-place\build.py`: only `c_001a.cpp` and
  `module_main.cpp` change with Set up's bucket 0x40000), cutscene_perf.tt on cutscene-glitch, `-UserIni` (settings off their
  defaults: grass_distance 4, grass_dense_max 2.5, memory.grass_extra_mb 96, 3840x2160 DLSS, fps 120), one run each:

  | frame (frame csv start interval) | native_grass_place=0 (run 20261218-194025) | =1 (run 20261218-193730) |
  |---|---|---|
  | 148.9 s camera cut | 59.4 ms | **33.7 ms** |
  | 154.9 s cut | 22.6 ms | under 2x median (< 17 ms) |
  | 136.2 s | 26.3 ms | 21.7 ms |
  | 143.4 s (texture upload, 0111) | 22.8 ms | 20.8 ms |
  | `presented:` 1% low / worst | 115.7 fps / 59.4 ms | 115.8 fps / 33.7 ms |

  A/B timing (run 20261218-193300): the cell loops 2.7-2.8x faster (e.g. 229 cells 12.6 ms lifted, 4.6 ms host), triangle
  tests from lifted callers 1.5-1.9x (the entry hook's own cost stays). The rest of the 33.7 ms frame: the cut's ten
  `0x6a0cc0` passes (Fix 3), the first sample of each cell, the instance walks and the bins, all still lifted.

## Regression check
`tests/tt/grass_place_0110_check.py`:
- `ab <run>`: run with `-DebugMode -Set xc1de.grass_distance=4,xc1de.grass_place_ab=1` (cutscene_perf.tt, cutscene-glitch). PASS =
  both hooks fired, >= 500 cells / 100000 samples / 100000 triangle tests from lifted callers compared, none differs.
  - Before (install exe without the sites: nothing compared): run `20261218-193559` (60 s smoke, reference ini) -> FAIL
    "no `grass place ab:` line: nothing was compared", rc 1. Earlier A/B runs of the work in progress failed on real
    differences: `20261218-191527` (8 cells differ, 1 ulp in a sample's z: the twister's float scale, below).
  - After: run `20261218-193300` -> PASS: 1066 cells (197482 samples, 1575234 triangle tests, 89732 heights), 0 differ;
    544575 triangle tests from lifted callers, 0 differ.
  - After the /code-review fixes (frame [sp, x29) compared too; kill switch honoured under the A/B): run `20261218-195414` ->
    PASS, 1066 cells, 0 differ (0 bytes), 545394 triangle tests from lifted callers, 0 differ. With `native_grass_place=0`
    (the game gets the lifted result): run `20261218-195714` -> PASS, 0 differ.
- `cut <run> [max_ms]`: run with `-UserIni -Set nvn.frame_csv=<file>`; PASS = the 147.5-150.5 s cut frame under 40 ms.
  Before (`native_grass_place=0`, run 20261218-194025): 59.4 ms, FAIL. After (run 20261218-193730): 33.7 ms, PASS.
- 2026-12-24, same route and settings on both builds, 120 Hz virtual display: cut frame 33.8 ms on 3a56b98 (run virtual-display 20261224-092732), 35.3 ms on dev 7dcdf92
  (-093036); limit 40. Presented 115.5 to 116.0 fps on both.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->
- `[xc1de] grass_place_ab` (debug key, kDebugKeys, `config/key-docs.tsv`): promoted. Each triangle test from lifted code and
  each cell's remaining samples run lifted and host on the same input, every written region compared (once-a-second
  `grass place ab:` line, the first 40 differences with their 32-byte block). Needs the `midhook 71006a43a4` site.
- `[xc1de] native_grass_place` (user-facing kill switch, default 1): promoted.
- A per-sample x/z probe (finding the 1-ulp z): removed before commit d23c1b2.

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1. Install, then run **Set up** in the launcher (the new hook sites need a re-lift).
2. In the log: `grass place: first triangle test ...` and `grass place: first cell sample loop ...` appear once the grass loads.
3. Play the cutscene of the `cutscene-glitch` save (or any cutscene with camera cuts over grass): the cut frames hitch visibly
   less (the 57 ms cut is ~34 ms); grass looks the same as before (same places, colours, density).

## History
- 2026-12-18 16:12: new
- 2026-12-18 16:14: status new -> triaged
- 2026-12-18 17:48: status triaged -> in-progress; branch  -> feature/cut-stall
- 2026-12-18 18:10: investigated (runs 20261218-175347, -175931): cause found, placement + 10 cell passes at a cut; fixes (1)-(4) proposed; texture-upload frame needs its own issue
- 2026-12-18 18:06: status in-progress -> triaged
- 2026-12-18 (main session): investigation merged into dev; the profile script is now tests/tt/cutscene_perf.tt. Next: the user picks among Fix 1-4 (1+2 host replacements, bit-exact; 4 is visible). The texture-upload frame at 143.35 s moved to its own issue (0111).
- 2026-12-18 (main session): user's decision: do Fix 1 (host 0x6a11c0) and Fix 2 (host sample loop of 0x6a3ba0), bit-exact, no visible change; Fix 4 (visible fade-in) not chosen; Fix 3 only if proven from the lift. Next: xc1de-feature.
- 2026-12-18 18:27: status triaged -> in-progress; branch feature/cut-stall -> feature/grass-place-host
- 2026-12-18 19:45: Fix 1 + Fix 2 done, bit-exact by A/B (the A/B first caught a missed region: the cell's node list
  head/tail, which crashed one A/B run, and a real 1-ulp difference: `0x99ab00` scales by 1/(2^32-1), not 2^-32). Cut frame
  59.4 -> 33.7 ms. Needs Set up after install (sites). Fix 3 left.
- 2026-12-18 19:44: status in-progress -> fix-ready
- 2026-12-18 (main session): /code-review medium on feature/grass-place-host, two findings to fix before merge:
  1. grass_place.cpp:806: with `native_grass_place = 0` and `grass_place_ab = 1`, `install` arms every hook and the A/B paths hand
     the game the native result (`ab_tri` sets `c->x[0] = r`, `ab_loop` keeps the native writes): the kill switch does nothing while
     the A/B runs. Fix: when native is off, the A/B gives the game the lifted result in both paths (keep ref / w0, skip scatter), or
     refuses to arm with native off. Key docs say "with 0, the game's own code runs".
  2. grass_place.cpp:541: at the no-ground site `run_loop` starts `acc` at 0 and writes `c->x[23] = acc` (and x22); `ab_loop`
     restores `*c = before` and compares memory only, never registers or the loop's frame [sp, x29) that the post-loop code reads.
     Fix: in `ab_loop` save x22 / x23 (and the frame between sp and x29) after the lifted stop and compare them with the native run's;
     at kAtNoHit start `acc` from the incoming x23 unless the lift proves it is 0 there (say which, with the lift line).
  Then rerun the A/B (cutscene_perf.tt, reference ini, grass_place_ab = 1) and one perf run, and update Regression check.
- 2026-12-18 (review fixes): (1) with `native_grass_place = 0` the A/B now leaves the game the lifted result (`ab_tri`: ctx and
  regions restored from the lifted run; `ab_loop`: cell, frame and stack memory restored from the lifted run, x22/x23 from the
  exit-shaped values; no A/B continuation: no host run). (2) `ab_loop` now also compares the loop's frame [sp, x29) (0 differ).
  x22/x23 are NOT compared: in the lift (c_001a.cpp, L_71006a43a4 to the epilogue) every path after the exit sets x23 before reading
  it (`x23 = 0` at L_71006a4558, the reload at the epilogue) and x22 is reloaded at 0x6a43a4, so both are dead there; a first
  version comparing x23 differed in 408 cells (the lifted x23 is a mesh pointer), which confirms it is dead, not a bug. Starting
  `acc` at 0 at kAtNoHit stays: the incoming x23 is dead there too (the next sample's mesh walk overwrites it) and the game tests
  bit 0 only at 0x6a3fcc. Runs: A/B 20261218-195414, native=0 A/B 20261218-195714, perf 20261218-200025 (reference-ish: -UserIni,
  grass_distance 4, test exe): cut frame 34.2 ms (limit 40), presented 1% low 115.8 fps, worst 34.2 ms.
- 2026-12-23 10:43: status fix-ready -> verifying
- 2026-12-24: verify step 1 holds: Set up ran after both installs (12-18 22:08, 12-24 10:07). Step 2: both `grass place: first ...` lines are in the user's play logs of 12-18 and 12-22; today's has the first one so far (the cell loop runs only when a grid is rebuilt). The fix has been active for the user since 12-18, not only since today (0128). Step 3 (a cutscene, by eye) is open.
