---
id: 0109
title: Native grass draw emit: SIMD across instances (grass_draw.cpp emit, 0.5 ms of the builder in Gaur Plain)
type: chore
status: verifying
severity: S4
area: fps
found_in: dev@eb9897d
branch: feature/grass-emit-simd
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
From issue 0106 (ranked item 3). Our own host code: the native dense-grass draw (0060, `xc1de/src/features/grass_draw.cpp`) is
0.76 ms of the frame builder in Gaur Plain at the user's grass settings (`grass_distance 4`, `grass_dense_max 2.5`), of it
**`emit` 0.51 ms** (`grass_draw.cpp:96`) and `run_native` 0.22. `emit` runs once per drawn instance, scalar: three guest reads
for the push-point grid (`rd(e.self + 0x30)`, `rd(g + 0x7270)`, `rd(b + 0x71f0)`, `grass_draw.cpp:104-107`) and a loop over every
push point (characters walking through the grass) per instance, then a quaternion and a 3x4 matrix in scalar floats.

## Repro
As 0106 R2: `agent-run.ps1 -Save gaur-plain -Script tests\tt\perf_rotate.tt -Seconds 200 -UserIni -DebugMode -Set
prof.sample_hz=500,prof.sample_window_s=10,prof.sample_out=<file>`; guest-83, windows t150+t160, leaves under `f_71006aa520`.

## Expected / Actual
- Expected: the per-instance work vectorised, the per-call constants read once.
- Actual: 0.51 ms/frame in `emit` (0106 R2), 0.09 ms in Colony 9 (R1).

## Evidence
0106 R2 profile `F:\Games\XB\work\prof\r2-gaur.folded` (DLL fd2f70d, `native_grass_draw` default on): under `f_71006aa520` on
guest-83, leaves `emit` 590 samples, `run_native` 252, the lifted function 39 (2320 frames, 500 Hz) [measured]. `emit` body
[read in code]: `grass_draw.cpp:96-200`.

## Root cause
Scalar per-instance code with per-instance guest reads of per-call data. [read in code]

(Fixed as below.)

## Fix
For `xc1de-feature`, in `grass_draw.cpp`:
1. Read the push-point grid once per call (base, count, pointer) into `Env` instead of per instance (only if the lifted function
   also cannot see it change inside the call: it writes nothing there; confirm in the lift at 0x6aa520).
2. Process instances in groups of 8 (AVX2, the module is already built with FMA: `NGD_FMA`): gather position / normal, the push
   test as a min over points per lane (first point within 1 unit: keep the "first" rule with a mask, not a min), the quaternion and
   matrix per lane with the same operation order and the same `fma32` positions as the scalar code, so the bytes stay identical;
   the records are still written in instance order (the bucket front/back pointers are per instance: compute in SIMD, store scalar).
3. Keep the scalar path for the tail and as the reference.
Bit-exactness check: `[xc1de] grass_draw_ab` (debug, 0060) already runs the lifted function beside the host one and compares
every written byte; run it over perf_rotate in Gaur Plain and Colony 9 (`tests/tt/grass_draw_0060_check.py`).
Gain estimate [guess]: 0.25-0.35 ms off the builder in Gaur Plain at grass distance 4 (more at 6-8), ~0.05 in Colony 9. Effort
1-2 days. Risk low (the A/B check exists). Not a presented-1%-low item on this machine (0106 Evidence 4); it is for the builder chain on
weaker CPUs and higher grass distances.

## Fix (done)
`grass_draw.cpp`: pass 2 now collects (instance, record) jobs and `emit_all` runs them 8 at a time through `emit8` (AVX2+FMA, same
operations per lane, branches as blends, push-point loop per lane with first-hit mask, sin/cos by gather from the 256 table);
tail and CPUs without AVX2 use the scalar `emit`. The push-point grid is read once per call into `Env`.

## Regression check
Result: `grass_draw_ab` on fixture gaur-plain, perf_rotate, 200 s, `-UserIni -DebugMode -Set xc1de.fps=120,xc1de.grass_draw_ab=1`
(run `F:\Games\XB\work\sandbox\grass-emit-simd\runs\20261218-175418`): 7610 calls, 231M instances, 0 calls differ (0 bytes);
`tests/tt/grass_draw_0060_check.py` PASS. Timing in the same run: lifted ~460 ms/s vs native ~31 ms/s (93 calls/s, A/B overhead
included); no scalar-before number was taken on this scene (0106 R2: 0.73 ms/frame for emit + run_native). Colony 9 not run.
(Original text:)
`grass_draw_ab` over perf_rotate in both scenes: 0 mismatches; the 0106 R2 sampler command: `emit` + `run_native` under 0x6aa520
down from 0.73 ms/frame.

## Before / after (review request, same scene and command)
Command both: `agent-run.ps1 -Wait 900 -Save gaur-plain -Script tests\tt\perf_rotate.tt -Seconds 200 -UserIni -DebugMode -Set xc1de.fps=120,xc1de.grass_draw_ab=1`; obs / GameSentenceMiner / game closed.
Averages of the A/B timer lines with >= 50 calls in the second (the native timer wraps only the host call):
- Scalar baseline (ead16b7~1 file, run `runs\20261218-180433`): 81.6 calls/s, native **0.462 ms/call** (37.7 ms/s), lifted 5.5 ms/call.
- SIMD (ead16b7, run `runs\20261218-175418`): 89.5 calls/s, native **0.356 ms/call** (31.9 ms/s), lifted 5.2 ms/call.
- About one call per presented frame (81-85 fps), so per frame 0.46 -> 0.36 ms: -0.11 ms (-23 %), less than the 0.25-0.35 guessed.
  The rest is pass 1 (fade classify, guest reads), the job vector and the 8x12 scalar copy-out, and memory; emit8 itself is no longer the
  dominant part. Not run: grass_draw_ab=0 with the sampler (the timers do not include the A/B copies). Scenes differ slightly in time
  (calls/s 81.6 vs 89.5), so +-0.03 ms of the difference is scene noise. Further gain would need pass 1 vectorised (new issue if wanted).
Push grid not written by the call: the call's writes are exactly the pieces `run_ab` snapshots (L and its arrays, the writer, the call's
stream region, list-2 instances' fade at +0x1c); the A/B compares all of them with 0 differences over 231M instances, and the grid
(`[[self+0x30]+...+0x7190..]`, owned by the fx arena, docs/re/renderer-fx-arena.md) is none of them. Not re-read in the lift.

## Diagnostics added
None (grass_draw_ab is the existing 0060 debug key).
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1. Play in Gaur Plain at grass distance 4: grass looks unchanged (no flicker, no missing blades, pushed down where you walk).

## History
- 2026-12-18 16:02: new
- 2026-12-18 16:14: status new -> triaged
- 2026-12-18 17:48: status triaged -> in-progress; branch  -> feature/grass-emit-simd
- 2026-12-18 18:03: status in-progress -> fix-ready
- 2026-12-23 10:43: status fix-ready -> verifying
