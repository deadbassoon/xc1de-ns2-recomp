---
id: 0110
title: Camera cuts stall the frame builder 23-57 ms in the grass grid rebuild at grass distance 4 (cutscene presented 1% low 85 fps)
type: bug
status: in-progress
severity: S3
area: fps
found_in: dev@eb9897d
branch: feature/cut-stall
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

## Root cause
Narrowed, not found [measured + read]: at a camera cut the grass grid releases and re-places the cells around the new camera
position in one frame on the builder; the cost scales with the grid radius (x4 with `grass_distance 4`: up to 16x the cells),
57 vs 15 ms. Which part dominates (the pool free/merge in `0x6a0cc0`, the placement in `0x6a3ba0` / `0x6a2fc0`, the instance
generation `0x99ab00` jitter loop, or the cull functions of 0108 running over the fresh cells) is not measured.

## Fix
Next step (`xc1de-investigator`, no code): one run of the repro with `-Set prof.sample_hz=2000,prof.sample_window_s=1,
prof.sample_threads=guest-83,prof.sample_offsets=f_71006a0cc0,f_71006a3ba0,f_71006a2fc0,f_710069fc60` and read the 1 s window
holding the 148.8 s stall: the split between free, placement and generation, and the hot instruction ranges. Then choose:
(a) spread the rebuild: after a cut let `0x69fc60` keep its per-frame cap (the console's 26 cells per walk) instead of the
first-frame full walk, at the cost of grass popping in over a few frames (a visible change: the user decides); (b) host
replacement of the hot part (as 0060 / 0108; entry-hook sites); (c) for the free/merge, a cheaper pool (the 0057/0064 pool
work). Also out of the same runs: the 61 MB texture-upload frame at the cut (0106 ranked item 5).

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
