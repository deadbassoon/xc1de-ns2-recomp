---
id: 0083
title: MT replay A3: convert the remaining sync sites, move the submit to the back end
type: feature
status: in-progress
severity: S3
area: fps
found_in: dev@75edcb6
branch: feature/rec-a3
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
Step A3 of docs/plans/mt-replay.md (after A1 0078, A2 0081, placement 0082, all merged into dev). With `[nvn] replay_backend = thread` and
nvn-vk placed (`[sched] vk_place = auto`), perf_rotate is -0.59 us/draw / ~-1.0 ms front per frame against inline. A3 (plan text): convert
the remaining hot sync sites until syncs/frame is single-digit in Colony 9 and in a cutscene, and move the end-of-submission submit
(`vkQueueSubmit2` of the batch) to the back end. The default stays `inline`; `replay_backend` stays a debug key (flipping it is the user's
call, plan A5 / G1).

## Pointers (main session)
- Syncs per direct site (run `F:\Games\XB\work\sandbox\vk-place\runs\20261216-074740`, perf_rotate, rstats `backend thread:` line): 25.8
  syncs/frame (23.8 waited, 0.066 ms/frame waiting), by site: `nvn_replay.cpp:6927` 13.2 (`flush_pending_reports` -> `transfer_pre_barrier`),
  `:7306` 2.0 (`do_clear_depth_stencil`, masked clear `g_mask.record_depth_stencil`), `:1293` 2.0 (`flush_rt_cpu_readback` copy), `:7601` 2.0
  (`do_write_memory` -> `transfer_pre_barrier`), `nvn_gpu_texture.cpp:1011` 1.7 (`copy_regions_to_image`), `:6756` 1.0
  (`try_bypass_upscaled_output_compute` copy), then `api_dlss_replay` and others. Line numbers are dev @ 0740435; recheck.
- Pattern for a conversion: `move_layout` in `nvn_gpu_texture.cpp` (0081 commit 2930090): record through `f.rec` instead of `f.cmd()`;
  pointer payloads are copied into the record (see `nvn_rec.h`, `Rec::cmd<>` and the pointer records).
- Submit path: `nvn_gpu.cpp` `submit_on_render_thread` (~:990-1040: `f.rec.end()`, `vkEndCommandBuffer`, `end_prologue`), batch
  `flush_batch` (~:370), `take_batch_for_present`, `flush_wanted`. The lifetime audit of A2 (0081 Fix section) lists what must stay ordered
  (deferred destroys, device-lost retire, prologue pool). Moving the submit changes frame pacing: plan's risk table row "Frame pacing
  changes" (film_0027.tt + film_slots.py, perf_rotate 1% low, `extras::lowlat` markers in order).
- Tools: `[nvn] rec_hash = 600` (front == played, 0 unsynced) must hold in thread mode; `[nvn] replay_stats = 600` for syncs and front ms.
- Out of bounds: the default backend (`inline`) and its call stream (rec_hash inline must not change); `[sched]` placement (0082);
  descriptor allocation (A4).

## Repro
1. perf_rotate, `nvn.replay_backend=thread, nvn.replay_stats=600`: the `backend thread:` rstats lines (syncs/frame by direct site).

## Guards (plan)
A2's guards (rec_hash 0 mismatches / 0 unsynced on perf_rotate, cutscene_glitch_0073, film_0027, event_theater_0026, save_pictures_0011 +
check; validation: no new VUID; device-lost path once) + `@shot` pairs inline/thread at fixed frames (0007's compare tolerance) + film_slots
pacing. Perf: A B A B CPU-side (OBS may be attached), inline vs thread, front ms/frame and us/draw; syncs/frame single-digit.

## Expected / Actual
- Expected:
- Actual:

## Evidence

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-16 07:51: new
- 2026-12-16 08:00: triaged (main session): next: fix (xc1de-feature, Opus: design of the submit move)
- 2026-12-16 07:52: status triaged -> in-progress; branch  -> feature/rec-a3
