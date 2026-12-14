---
id: 0051
title: Plan: multi-threaded NVN command replay / Vulkan recording (0047 item 8)
type: chore
status: in-progress
severity: S3
area: fps
found_in: dev@55194a0
branch: feature/mt-replay-plan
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
From the 0047 survey (ranked item 8): record the replayed NVN command lists into Vulkan on several threads. Estimated
render thread -2.5 to -3.2 ms (-40 to -50 %) with 2-3 recorders at +10-15 % total CPU; weeks of work, high risk. The user
(2026-12-14) wants it **planned** now (no code): a design document a later feature series can follow in safe steps.

## Repro
1. 0047 R2 / leg 2: render thread replay 6.4-6.8 ms per frame, ~1700 draws, ~500-580 passes.

## Expected / Actual
- Expected: `docs/plans/mt-replay.md`.
- Actual: none.

## Evidence
Read `docs/issues/0047-performance-survey-ranked-speed-ups-for-weaker-h.md` (leg 2, ranked list, diagnostics wanted) and `third_party/fefw-recomp/runtime/src/gfx/nvn/nvn_replay.cpp`,
`vk_renderer.cpp`, `vk_device.cpp`, `nvn_gpu_pool.cpp` (mirror_capture), `nvn_gpu_texture.cpp`.

## Root cause
Not a defect: design work.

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
1.

## History
- 2026-12-14 14:18: new
- 2026-12-14 (main session): filed from 0047 at the user's request (plan item 8 while Fable is available); next: investigate (xc1de-investigator on Fable), plan only.
- 2026-12-14 14:18: status new -> triaged
- 2026-12-14 14:19: status triaged -> in-progress; branch  -> feature/mt-replay-plan
