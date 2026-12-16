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
Not a defect: step A3 of the MT replay plan.

## Fix
**Leg 1: the hot direct sites record through `Rec`** (commit 309fd5b). Every site of the pointer list now records through `Frame::rec`
instead of `Frame::cmd()` (no sync in thread mode; inline makes the same calls as before):
- `nvn_replay.cpp`: `flush_pending_reports` (barriers, report copies, `copy_query_pool_results`, update), `do_write_memory` (barriers,
  update), the masked colour / depth-stencil clears (`MaskClear::record*(Rec&)`, `nvn_mask_clear.cpp` through an emitter so the unit test's
  `VkCommandBuffer` overloads stay), `flush_rt_cpu_readback` (image->buffer copies, the 1.0 host barrier), `try_bypass_upscaled_output_compute`
  (copy / blit, barrier). `nvn_gpu_texture.cpp` `copy_regions_to_image`. `nvn_gpu_pool.cpp` `mirror_capture_update` and
  `mirror_capture_end` take `Rec&` (the write-back copies at each submission end).
- `nvn_rec.{h,cpp}`: new records `copy_query_pool_results`, `write_timestamp`, `set_viewport` / `set_scissor` (1.0 forms), `copy_buffer_to_image`,
  `copy_image_to_buffer`, `copy_image`, `blit_image`, `pipeline_barrier` (1.0; a pNext chain falls back to sync + direct); unit tests for each
  (`test_nvn_rec.cpp`, poisoned sources, front hash == played hash).
Left direct (synced): NGX / DLSS evaluate (`api_dlss_replay.cpp:445`, `:747`: the SDK records into the buffer itself), and cold paths
(snapshots, traces, untile, first uploads into the prologue).


## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->
Runs under `F:\Games\XB\work\sandbox\rec-a3\runs\<stamp>`, all `-DebugMode`; reference ini unless `-UserIni`; `settings` off default besides
the reference ini's and agent-run's own (`xc1de.fps=120`, `debug.enabled=1`, ...) are the `-Set` keys listed per run.

**Leg 1** (DLLs: base = c73fbab = dev 0740435 + issue commits, `work\base-rt`; leg 1 = 309fd5b, `work\l1-rt`):
1. Unit tests (`tools\ci\unit-tests.ps1`): `gfx_nvn_rec` 11/11 with the 9 new record checks (before: they do not build without the records);
   `gfx_nvn_mask_clear` 3/3 (the emitter refactor); suite 169/170 with the game running beside it (`gfx_pacing` 120 fps timing), 170/170 alone.
2. Syncs per frame, thread mode (`nvn.replay_backend=thread, nvn.replay_stats=600, nvn.rec_hash=600`):
   | script | base | leg 1 |
   |---|---|---|
   | cutscene_glitch_0073 (`-Save cutscene-glitch -UserIni`) | `075600`: 20.0-24.4 (6927 9-13, 7306 2, 1293 2, 7601 2, 6756 1, DLSS 2, texture 0.2-1.2) | `075914`: **5.0** (DLSS 445 + 747, `mirror_capture_end` 1; the rest are end-of-submission syncs) |
   | perf_rotate (`-Save film-0027`) | 25.4-25.6 (perf runs below) | `080416`: **5.0** (DLSS 2) |
   rec_hash in both leg-1 runs: **0 mismatches, 0 unsynced** (14178 and 18511 submissions); `mpfmap/ma0301` resp. 2x `mpfmap/ma0101` loaded,
   shot `end` = commercial district in combat, intact. (`mirror_capture_end` was converted after `075914`: its 1.0 is gone in `080416`.)
3. Performance, perf_rotate, A B A B (`-Save film-0027`, `nvn.replay_stats=600` + `nvn.replay_backend=thread`; no compiler running at each
   start; OBS may be attached: CPU-side numbers only; place checked: 2 `mpfmap/ma0101` loads, PERF_END reached). us/draw = front replay
   ms / draws over the rstats windows inside PERF_MEASURE..PERF_END:
   | run | DLL | us/draw | front ms/frame | back end busy | syncs/frame |
   |---|---|---|---|---|---|
   | `080716` | base thread | 1.652 | 3.03 | 1.23 | 25.6 |
   | `081042` | leg 1 thread | 1.624 | 3.00 | 1.29 | 5.0 |
   | `081407` | base thread | 1.704 | 3.13 | 1.25 | 25.4 |
   | `081732` | leg 1 thread | 1.620 | 2.76 (1702 draws) | 1.23 | 5.0 |
   | `082055` | leg 1 inline (reference) | 2.270 | 4.18 | - | - |
   **Leg 1: -0.056 us/draw (1.678 -> 1.622, -3.3 %)** against A2+0082 in thread mode; thread vs inline on this DLL -0.65 us/draw (-28 %),
   front ~-1.2 ms/frame. Hitch mean fps 106.5/107.7 (base) vs 107.6/110.7 (leg 1), display-bound; the inline run's 1 % low (44.1) is far
   above the thread runs' (24.5-27.6): one run, not interleaved: leg 2's series repeats inline beside thread before anything is read into it.


## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->
- None in leg 1 (the existing `backend thread` rstats lines measured it).

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-16 07:51: new
- 2026-12-16 08:00: triaged (main session): next: fix (xc1de-feature, Opus: design of the submit move)
- 2026-12-16 07:52: status triaged -> in-progress; branch  -> feature/rec-a3
- 2026-12-16 08:30 (xc1de-feature): leg 1 done (309fd5b): syncs/frame 20-26 -> 5.0 in Colony 9 and the 0073 cutscene, rec_hash 0/0,
  -0.056 us/draw against base thread. Leg 2 (submit on nvn-vk) next.
