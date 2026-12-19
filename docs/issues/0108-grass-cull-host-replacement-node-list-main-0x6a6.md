---
id: 0108
title: Grass cull host replacement: node list main+0x6a6700 and layer BVH 0x6a6ec0/0x6a6f60/0x6a73c0 with the sphere test 0x659f90
type: feature
status: in-progress
severity: S3
area: fps
found_in: dev@eb9897d
branch: feature/grass-cull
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
From issue 0106 (Evidence 2, ranked item 2). In Gaur Plain at the user's `grass_distance 4` the grass path `grass::LayerVisit`
(main+0x742de0) is 2.50 ms of the frame builder's 5.57 ms busy (45 %), and the builder is the tightest chain of the scenes measured
(`nvn.gprof` guest_other 6.0-6.3 ms of the 8.6 ms period at 120 fps). Of it, 1.13 ms is two lifted culling functions that build
the grass instance index lists, both float tests plus pointer walking, both called directly (so they need entry-hook sites, as
0060 did for 0x6aa520):
- `0x6a6700` (0.67 ms: self 0.29 + the sphere test 0.36), tail-called from `grass::GridWalkGroups` 0x69fc60;
- `0x6a6ec0` (0.46 ms) -> the recursive `0x6a6f60` -> `0x6a73c0` (0.40, of it the sphere test 0.19), called from 0x742de0 at
  0x742e98.
`0x659f90` is the sphere-in-frustum test both use (also called from ~15 other sites: 0x688d14, 0x69501c, 0x6b5c64, 0x72b9c4, ...);
it stays lifted, the host versions inline their own copy. In Colony 9 the same path is 0.07 ms: this is a field / grass-distance item.

## Repro
`agent-run.ps1 -Save gaur-plain -Script tests\tt\perf_rotate.tt -Seconds 200 -UserIni -DebugMode -Set
prof.sample_hz=500,prof.sample_window_s=10,prof.sample_out=<file>,nvn.replay_stats=600`; sampler windows t150+t160 (= the measured
turns), thread guest-83; `nvn.gprof` lines give the builder's ms/frame.

## Expected / Actual
- Expected: the grass cull costs what its work needs in host code (estimate 0.3-0.4 ms).
- Actual: 1.13 ms of the builder (0106 R2), most of it in the lifted register-file traffic around five float dot products per node.

## Evidence
0106 R2 (`F:\Games\XB\work\sandbox\perf-round2\runs\20261218-155132`, profile `F:\Games\XB\work\prof\r2-gaur.folded`, DLL fd2f70d,
the install's ini) [measured]: `0x742de0` 2.50 ms/frame = `0x6aa520` 0.76 (host already) + `0x6a6700` 0.67 + `0x6a6ec0` 0.46 +
`grass::DrawList` 0x6a87e0 0.32 + `GridWalkGroups` 0.22 + `0x6a9240` 0.06. Read in the lift [read]:
- `0x659f90` (61 lifted lines): x0 = plane array (5 planes, 32 bytes apart from +16: xyz at +16+32i, w at +32+32i), x1 = centre
  (16 bytes), s0 = the bound (radius, sign as the caller passes it); for each plane d = dot(xyz, centre) + w, `fcmp d, s0`: on `le`
  (cond 13; false when unordered) go on to the next plane, otherwise return 0; after the fifth plane return 1. The lift does each step through `v_f3v` / `fp_add32` / `fcmp` + `cond`.
- `0x6a6700` (411 lines): calls 0x657f50 and the renderer getter 0x675bb0 twice, then walks a list of nodes (`next` at +40, flags u16
  at +0: bit 8 skip, bit 7 / bit 0 of x9 select an alpha/fade write at +32 and a flag write at +2, bits 5/6 pick one of three
  sphere tests with constant 0x4630...), and for each visible node appends its u16 instance indices to the list at `[x19+32]`
  (loop unrolled by 8, `wr16`), then writes the count. Pointer chasing + u16 stores + one sphere test per node.
- `0x6a6ec0` (42 lines): for each of `[x3+24]` layers calls `0x6a6f60(root)`; `0x6a6f60` (77 lines): node box/sphere test
  (0x657f50, 0x659f90), recursion into children, leaves (u16 counts at +24 / +26) tail-call `0x6a73c0` (205 lines), which tests the
  leaf's items with 0x659f90 and appends indices (calls 0x72b660 / 0x72b740 / sdk 0x9d1380).
Not yet known: calls per frame and nodes per call (see Fix step 1).

## Root cause
Lifted float-heavy culling on the builder chain (the 0060 / 0075 shape: every float op through the guest register file, `fcmp` +
`cond` per plane). [read in code + measured]

## Fix
For `xc1de-feature`, in a new module `xc1de/src/features/grass_cull.cpp` (docs/re/grass.md is the RE page; add these functions
there and to `xc1de/re/symbols.tsv`):
1. Probe first (debug key, e.g. `[xc1de] grass_cull_probe`): count calls, nodes walked, nodes visible and indices written per frame
   for 0x6a6700 and 0x6a6f60/0x6a73c0, in Gaur Plain and Colony 9; it sizes the gain before the port.
2. Entry-hook sites in `xc1de/sites/sites-main.txt` (`entryhook 71006a6700`, `entryhook 71006a6ec0`; the exe is re-lifted, as for
   0060), each hook guarded by an FNV-1a hash of the function's code (as `grass_draw.cpp` does) and falling back to the lifted
   function for any case it does not cover.
3. Host versions: walk the same structures, the sphere test inline with SSE (same operation order: mul, pairwise add, add w, compare
   with the guest's NaN behaviour: `le` false on NaN), the index appends as plain stores. Same stores in the same order.
4. A/B as 0060 / 0075: a debug key `[xc1de] grass_cull_check` runs both on every call against a copy of the written ranges and logs
   mismatches once a second; `tests/tt/grass_draw_0060_check.py`-style script over perf_rotate in Gaur Plain and Colony 9.
5. Default: a key `[xc1de] native_grass_cull` (default off until the user's batch; the user flips defaults).
Gain estimate [guess]: 0.7-0.8 ms off the builder in Gaur Plain at grass distance 4 (3x on 1.13 ms, as 0060 got 4x on 0x6aa520),
~0.05 ms in Colony 9; matters for the 4-core / Steam Deck track (perf-direction) and wider grass distances, not for this
machine's presented 1% low at 120 (0106 Evidence 4). Effort: 2-4 days with the probe and the check. Risk: the index lists feed the
grass draw directly: a wrong order or count shows as missing or flickering grass, which the check catches.

## Regression check
`[xc1de] grass_cull_check` over perf_rotate in Gaur Plain and Colony 9: 0 mismatches; R2's sampler command shows `0x742de0`
inclusive down from 2.50 ms with the key on; the frame strip (`-Strip 8`) shows no grass flicker.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->
- `[xc1de] grass_cull_ab` (debug key, kDebugKeys, `config/key-docs.tsv`): promoted. Every call of both culls runs lifted and in host
  code from the same memory; memory regions, member calls (target, x0..x3, s0) and callee-saved registers compared; once-a-second
  `grass cull ab:` line with calls, nodes, visible nodes, instances, BVH nodes, items, appends and both versions' ms (this is also
  Fix step 1's probe: the counts per second), plus the first member-call targets. No separate `grass_cull_probe` key.
- `[xc1de] native_grass_cull` (user-facing switch, default 0 until the user's batch): promoted.

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-18 16:02: new
- 2026-12-18 16:14: status new -> triaged
- 2026-12-18 20:22: status triaged -> in-progress; branch  -> feature/grass-cull
