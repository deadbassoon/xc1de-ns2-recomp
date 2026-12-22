---
id: 0108
title: Grass cull host replacement: node list main+0x6a6700 and layer BVH 0x6a6ec0/0x6a6f60/0x6a73c0 with the sphere test 0x659f90
type: feature
status: resolved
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
Read in the lift for the port (details and corrections in docs/re/grass.md, "The per-frame culls"): `0x6a6700` does not append
indices, it counts each visible node's instances into the layer's count `[Q+32]` and a 16-bucket histogram by instance address, then
calls the layer's member-function pointer (a list builder, `0x6a86a0` / `0x6ad940` / `0x6ad970`) with the node; `0x6a73c0` does the
same per item with two list types and the fade tracker `0x72b660` / `0x72b740`. `0x659f90` lets a NaN distance pass a plane
(`b.le` is taken on unordered), not "return 0". [read]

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


**Done (feature/grass-cull)**, `xc1de/src/features/grass_cull.cpp` (the 0060 / 0110 pattern), off by default
(`[xc1de] native_grass_cull`, 1 = host code):
- Entry hooks on `0x6a6700` (`grass::NodeListCull`) and `0x6a6ec0` (`grass::LayerCull`, with `0x6a6f60` / `0x6a73c0` inside):
  the same reads, float operations (no fused ops, AArch64 NaN results where a value is stored or passed), stores and calls in the
  same order. The guest functions they call stay lifted and are called as the game calls them (arguments, s0, return address, frame
  records): the layer list builders through their member-function pointers, the fade tracker `0x72b660` / `0x72b740`, sqrtf.
  The module checks the FNV-1a hash of the seven functions it replaces or inlines (`0x659f90`, `0x657f50`, `0x675bb0` too).
- Fix step 1 (probe) is the A/B key's once-a-second line: in Gaur Plain at grass distance 4, ~1 node-list call per frame (~9000 nodes,
  ~3100 visible, ~15000 instances) and ~14 layer-cull calls per frame (~860 BVH nodes, ~10100 items, ~7300 appends), ~10400 member
  calls per frame (one second of run 20261218-205801 during the turn, at the A/B's ~30 fps).
- **Needs a re-lift**: `xc1de/sites/sites-main.txt` gains `entryhook 71006a6700` and `entryhook 71006a6ec0` next to 0110's sites;
  after install the user runs **Set up** once (one re-lift covers 0110 and 0108). Without it the hooks never fire (game's code).
- Test exe: `F:\Games\XB\work\measure\grass-cull\` (`jobs.json` = the lift of main with this branch's sites, as Set up's bucket
  0x40000; `build.py` compiles the units that differ from the install's lift, `c_001a` and `module_main`, and links).
- Measured, same test exe, `-UserIni` (settings off their defaults: grass_distance 4, grass_dense_max 2.5, memory.grass_extra_mb 96,
  3840x2160 DLSS, native_blend 1, fps 120), `-DebugMode -Set nvn.replay_stats=600`, perf_rotate.tt on gaur-plain (place: `ma0301`,
  dense ring radius 125, `PERF_MEASURE` reached), builder = `nvn.gprof` guest_other (guest-83), the measured turns (lines 164 + 174 s):

  | | native_grass_cull=0 (run 20261218-210906) | =1 (run 20261218-211204) |
  |---|---|---|
  | builder guest_other ms/frame, measured turns | 5.68, 5.86 (mean 5.77) | 4.92, 5.06 (mean 4.99) |
  | warm-up turn (154 s line) | 5.75 | 4.92 |
  | `presented:` | 1% low 115.8 fps, worst 9.1 ms | 1% low 115.7 fps, worst 8.8 ms |

  ~0.8 ms/frame off the frame builder (14 %), as estimated; the presented rate was already paced at 120 here (0106 Evidence 4), so it
  matters for the 4-core / Steam Deck track and wider grass distances, not for this machine's 1% low.
- Cutscene (cutscene_perf.tt on cutscene-glitch, same settings): builder guest_other at the 135 / 145 / 155 s lines 3.19 / 3.56 /
  3.32 ms (=0, run 20261218-211813) vs 3.02 / 3.37 / 3.22 ms (=1, run 20261218-212100); last `presented:` line (the camera-cut window
  150-160 s) 1% low 115.5 fps, worst 33.0 ms vs 115.8 fps, worst 31.9 ms. Little grass in view: ~0.15 ms; the cut frame is 0110's.
- What the A/B timed (both versions run the lifted member calls, so the host side carries them too): node list 7-10 ms lifted vs
  2.7-4.8 ms host per second, layer cull 11-14 ms vs 5-6 ms (runs 20261218-205801, -210315; ~30 calls / 440 calls a second).
- Review points of 0110 checked up front: (1) with `native_grass_cull = 0` and the A/B on, the host run is the reference and the
  lifted run goes second, so the game keeps the lifted result (run 20261218-210315 logs "the game gets the lifted result"); without
  the A/B key and with 0 nothing is hooked. (2) The A/B compares every region the cull and its callees write (nodes 48 bytes each,
  layer records, both histograms, the current list blocks and the list arena window past its cursor, the fade tracker, `[O+8..24)`)
  and x19..x31 and d8..d15; x0..x18, v0..v7 and the flags are dead after both culls (read in the lift: `0x742de0` after `0x742e98`
  and `0x742ec0`, `0x69f89c` -> `0x6a00c0`, set every one they read; docs/re/grass.md).

## Regression check
`tests/tt/grass_cull_0108_check.py ab <run>`: run with `-DebugMode -Set xc1de.grass_distance=4,xc1de.grass_cull_ab=1` (and
`xc1de.native_grass_cull=1` or `0`), perf_rotate.tt on gaur-plain, on an exe lifted with the sites. PASS = both entry hooks fired,
each cull compared >= 1000 times with member calls among them, nothing differs (memory incl. the member calls' list blocks,
registers). (The key was planned as `grass_cull_check`; it is `grass_cull_ab`, as 0060 / 0110 name theirs.)
- Before (the install's exe, lifted without the sites; 60 s smoke, reference ini, `-Set xc1de.native_grass_cull=1,xc1de.grass_cull_ab=1`):
  run `20261218-212411` -> FAIL "no `grass cull ab:` line: nothing was compared", rc 1 (agent-run PASS, errors 0: the module is inert
  without the sites). A first A/B version that recorded the lifted run's member calls through a patched member pointer failed on
  real differences (run `20261218-204812`: the list builders rewrite their own member pointers), which is why the A/B now runs them for
  real in both runs and compares their output.
- After, native = 1: run `20261218-205801` -> PASS: node list 15165 compared (0 skipped), layer cull 79269 (0 skipped), 82339688
  member calls; differ: memory 0/0 bytes, registers 0/0.
- After, native = 0 (the kill switch under the A/B: the game gets the lifted result): run `20261218-210315` -> PASS: 15172 / 79127
  compared, 0 skipped, 82359732 member calls, 0 differ.
Colony 9 was not run separately (0106: the path is 0.07 ms there); the frame strip was not run (the A/B compares every byte the
draw lists get, so a flicker would be a difference).

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->
- `[xc1de] grass_cull_ab` (debug key, kDebugKeys, `config/key-docs.tsv`): promoted. Every call of both culls runs lifted and in host
  code from the same memory; memory regions, member calls (target, x0..x3, s0) and callee-saved registers compared; once-a-second
  `grass cull ab:` line with calls, nodes, visible nodes, instances, BVH nodes, items, appends and both versions' ms (this is also
  Fix step 1's probe: the counts per second), plus the first member-call targets. No separate `grass_cull_probe` key.
- `[xc1de] native_grass_cull` (user-facing switch, default 0 until the user's batch): promoted.

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1. Install, then run **Set up** in the launcher (the new hook sites need a re-lift; one Set up also covers 0110).
2. Set `[xc1de] native_grass_cull = 1` (default 0), start the game: the log shows `grass cull: first node list cull ...` and
   `grass cull: first layer cull ...` once you are in a map with grass.
3. Walk and turn in Gaur Plain (grass distance 4): grass looks the same as with 0 (same tufts, same fade-in at the ring, no
   flicker or holes). The gain (~0.8 ms of the frame builder) is not visible at 120 fps on this PC; it shows in the log's
   `nvn.gprof` guest_other with `[nvn] replay_stats = 600`.

## History
- 2026-12-18 16:02: new
- 2026-12-18 16:14: status new -> triaged
- 2026-12-18 20:22: status triaged -> in-progress; branch  -> feature/grass-cull
- 2026-12-18 21:30: implemented on feature/grass-cull (`grass_cull.cpp`, both culls by entry hook, off by default); A/B 0 differ in
  both kill-switch modes; builder -0.8 ms/frame in Gaur Plain at grass distance 4. Needs Set up (sites). Status fix-ready.
- 2026-12-18 21:27: status in-progress -> fix-ready
- 2026-12-18 21:45: review (medium): the A/B restored its whole snapshot (kBlock past each block, kWindow past the arena cursor,
  possibly past the arena's end) between the runs, which could undo another thread's write into that slack, so with
  native_grass_cull = 0 the game could see state a lifted-only run would not. Fixed: `restore_changed` puts back only the bytes the
  first run changed. Re-run (perf_rotate, gaur-plain, 200 s, grass distance 4): native 1 run `20261218-213612` node list 12963 /
  layer cull 48441 compared, 0 differ; native 0 run `20261218-213935` 12935 / 48108, 0 differ (agent-run FAIL only because the
  script did not finish in 200 s at the A/B's ~30 fps; the agent's runs used 300 s).
- 2026-12-21 16:27: status fix-ready -> verifying
- 2026-12-21 16:28: status verifying -> resolved
- 2026-12-21 (main session): verified by the user on the installed build 3a56b98 (re-lifted 2026-12-18 22:09), sessions play-1797660752 (1.6 h) and play-1797705721 (4.3 h): no error lines, no crash or freeze, 115 fps median at 120; the user saw nothing wrong in the visual steps. status was still fix-ready although installed; `native_grass_cull = 1`: `first node list cull` and `first layer cull` through their entry hooks in both sessions; grass as before. Resolved; the default (0) is flipped in the batch of 0113.
