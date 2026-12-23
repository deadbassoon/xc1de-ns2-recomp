---
id: 0051
title: Plan: multi-threaded NVN command replay / Vulkan recording (0047 item 8)
type: chore
status: resolved
severity: S3
area: fps
found_in: dev@55194a0
branch: feature/mt-replay-plan
plan: docs/plans/mt-replay.md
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
From the 0047 survey (ranked item 8): record the replayed NVN command lists into Vulkan on several threads. Estimated
render thread -2.5 to -3.2 ms (-40 to -50 %) with 2-3 recorders at +10-15 % total CPU; weeks of work, high risk. The user
(2026-12-14) wants it **planned** now (no code): a design document a later feature series can follow in safe steps.

## Repro
1. 0047 R2 / leg 2: render thread replay 6.4-6.8 ms per frame, ~1700 draws, ~500-580 passes.

## Expected / Actual
- Expected: `docs/plans/mt-replay.md`.
- Actual: written 2026-12-14 ([docs/plans/mt-replay.md](../plans/mt-replay.md)), reviewed by the user 2026-12-14; gate G0 run 2026-12-16: GO.

## Evidence
Read `docs/issues/0047-performance-survey-ranked-speed-ups-for-weaker-h.md` (leg 2, ranked list, diagnostics wanted) and `third_party/fefw-recomp/runtime/src/gfx/nvn/nvn_replay.cpp`,
`vk_renderer.cpp`, `vk_device.cpp`, `nvn_gpu_pool.cpp` (mirror_capture), `nvn_gpu_texture.cpp`.

### Findings (xc1de-investigator, 2026-12-14; details and file:line in the plan)
Looked at: 0047 (R2 `work\sandbox\perf-survey\runs\20261214-123140`: settings off default `xc1de.fps=120`,
`prof.sample_hz=500`, `prof.sample_window_s=10`, `prof.sample_out`, `nvn.replay_stats=600`, all -Set), the `nvn.trace` frame
of run `20261214-134812`, and `nvn_replay.cpp`, `nvn_gpu.cpp`, `nvn_gpu_pool.cpp`, `nvn_gpu_texture.cpp`, `nvn_pipeline.cpp`,
`vk_device.cpp` at dev@8478a6c. No new game run was needed.
- [measured, 0047] Of the replay's 6.4 ms, 2.2 ms (25.9 % of the thread's wall time) is inside the Vulkan driver; 4.2 ms is the
  replay's own code. One submission and 2 lists (18.2 k commands) per frame, complete before the replay starts.
- [measured, trace 134812] The frame's 1735 draws fall into 82 render-target segments, but one holds 897 draws (52 %), the
  next 256; the median is 1. Chunking per target change cannot balance; cuts must be allowed at any draw boundary (a cut
  costs one pass restart; there are ~500 a frame today, 294 of them from the game's `Barrier` commands).
- [read in code] `nvn_replay.cpp` holds 472 file-scope variables and 90 mutable function statics; the order-dependent ones are
  texture layouts and content flags, tracked barriers, GPU writes into pool copies and their write-back, queries/reports,
  transform feedback, feedback clones. Caches (sets, pipelines, views, samplers) are order-free but unsynchronised.
- [estimate] Two stages. A: a Vulkan back-end thread (the replay encodes its `vkCmd*` calls, a second thread plays them in the
  same order): -1.3 to -1.9 ms, output provably identical call for call, no global touched. B: parallel front ends over
  equal chunks, built on A's command stream (layouts patched at stitch): down to ~2.0-2.4 ms. The frame builder (6.0 ms) is
  the co-limiter, so B buys no frame rate until the builder is below ~4 ms; nothing helps below 6 hardware threads.

### Gate G0 (xc1de-investigator, 2026-12-16; table and method in the plan, "Gate G0 result")
Looked at: 7 `perf_rotate` runs of the installed DLL dev@75edcb6 (clean; dev@70869d4 differs in docs only), fixture film-0027,
sandbox `F:\Games\XB\work\sandbox\mt-replay-plan\runs\` 20261215-234750, -235111, 20261216-000003, -000458, -000822,
-001544, -002500 (all PASS, errors 0; 20261215-235835 is an empty folder from a first fff attempt, no game started).
`settings` off default besides the reference ini (all -Set): `debug.enabled=1`, `xc1de.fps=120`, `nvn.replay_stats=600`,
`prof.sample_hz=500`, `prof.sample_window_s=10`, `prof.sample_out`; the P variants also `nvn.push_uniforms=1`,
`nvn.ubo_only_rebind=1`, `memory.ww_hot_cold=1`, `memory.vamm_run_reserve=1`; pinned ones `sched.host_cpus=<mask>` + process
affinity (watcher). Sampler folded files beside the runs (`g0*.folded`).
- [measured] replay us/draw: 2.15-2.3 on the V-cache CCD (unpinned with nvn-render placed, `fff`, `55`), 3.0-3.35 on the
  frequency CCD (`fff000`, `ff000`); R2 was 3.7.
- [measured] Driver share of the replay 35-38 % in every configuration = 1.3-2.1 ms/frame (the part Stage A moves).
- [measured] Builder chain (guest-83: frame - present) minus render thread: +2.8 ms unpinned on dev defaults, +1.6-2.1
  unpinned with P, +0.25-0.55 on `fff000` (the 6-core stand-in), 0-0.4 on `ff000`, -0.4-0 on `55` (render thread limits).
- [measured] fps and 1% low contaminated (10-32 frames over 2x per 10 s in all runs except `55`; OBS/GSM attached, displays
  off: SDR 1080p swapchain, hitch median 8.6 ms so not 60 Hz-capped). Gate based on CPU-side numbers only.
- [measured] Run 234750's console cores went to the frequency CCD because "other nxrt processes" held slot mask 3ffc
  (none identified); rerun 002500 got the normal placement.
- **Gate decision: GO for Stage A.** A0 brief: `docs/issues/NEW-rec-hash.md`.

## Root cause
Not a defect: design work. Proposed order: prerequisites (0049, the 0047 counters, items 4 and 7, 0050) -> gate G0 (re-measure)
-> Stage A in steps A0-A5 -> gate G1 -> Stage B in steps B1-B5 only if the render thread still limits the frame.

## Fix
xc1de-investigator (Fable), no code changes. Write `docs/plans/mt-replay.md` from the template (`docs/plans/_TEMPLATE.md`):
1. The replay's shared state today, with file:line: what each draw reads and writes (pipeline/descriptor caches, render-pass
   state, barriers and image layouts, mirror_capture / write-back bookkeeping, texture upload/heal, query and checkpoint
   state, per-frame allocators), and which of it is order-dependent.
2. Candidate split points (per pass, per pass group, per command list / secondary command buffers, a record-ahead pipeline)
   and what each needs: secondary command buffers inside dynamic rendering, per-thread pools and descriptor allocators,
   layout/barrier resolution order, cache locking or per-thread caches, determinism.
3. Measured or estimated gain per option (use the 0047 rstats split), CPU cost, and what it does on a 4-core CPU.
4. A step-by-step series of feature issues, each shippable on its own behind a key, each with its guard test, and the
   prerequisites from 0047 that come first (items 2-4, 7: counters, pass restarts).
5. Risks and how each is tested (validation layers, shot pairs, the 0011/0026/0027 checks, soak).
Runs are allowed for measurements (agent-run, -Wait 1800); no code on dev paths.

## Regression check
None: a plan. Each step it proposes names its own.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1. Nothing to install. Read `docs/plans/mt-replay.md` and answer its two open questions (A before B with the gates; 120 fps on
   6-core CPUs or 60 fps on 4-core ones as the target).

## History
- 2026-12-14 14:18: new
- 2026-12-14 (main session): filed from 0047 at the user's request (plan item 8 while Fable is available); next: investigate (xc1de-investigator on Fable), plan only.
- 2026-12-14 14:18: status new -> triaged
- 2026-12-14 14:19: status triaged -> in-progress; branch  -> feature/mt-replay-plan
- 2026-12-14 (xc1de-investigator): plan written, `docs/plans/mt-replay.md` (two stages: back-end thread, then parallel front ends behind gates; step list with guards). No code, no game run. Next: user review, then issues for the 0047 counters (P2) and items 4/7 (P3).
- 2026-12-14 (main session): the user's answers: (1) A before B, B only past gate G1; (2) target 120 fps on 6-core CPUs. 0049 and 0050 finish first, then G0. 4-core / Steam Deck (4c/8t Zen 2, 90 Hz) is a separate, later track: chain-shortening work (0049, 0050, 0047 items 4, 6, 7, the frame builder) rather than more threads; the Deck's 8 hardware threads may still let Stage A help there. Not testable here (no Deck, Linux/Proton untested): stand-in = 4 pinned cores of the non-V-cache CCD.
- 2026-12-16 (xc1de-investigator): gate G0 run (7 perf_rotate runs, unpinned dev/P, `fff`, `fff000`, `ff000`, `55`): GO for Stage A; numbers in the plan; A0 brief `docs/issues/NEW-rec-hash.md`. Next: number NEW-rec-hash on dev, xc1de-feature for A0. Open for the user: default flip of the P keys before A2/G1 measurements.
- 2026-12-23: resolved by the main session (docs/ISSUES.md rule 7): the plan is written and the user answered its questions on 2026-12-14.
- 2026-12-23 12:25: status in-progress -> resolved
