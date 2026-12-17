---
id: 0083
title: MT replay A3: convert the remaining sync sites, move the submit to the back end
type: feature
status: verifying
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

**Leg 2: the submission ends on the back end** (commits aa92204, b6975ac, ee229e6, ddfdef1). Thread mode only; inline unchanged.
- `Rec::end_async(play, payload)` (`nvn_rec.cpp`): the submission's end is queued as its last record, a *control* record (header flag): it runs
  on `nvn-vk` after every record before it, also after a record that threw (it takes the fault: `rec_take_fault`) or inside a dropped range.
  The front returns at once; the Rec records nothing more. The command-buffer switch is a control record too (`target`, queued by every
  `Rec::reset` / `retarget`), so the next submission's records follow in the same stream while the back end still plays the previous tail.
  `drop()` skips only its own submission's records (`[start_, queued)`), earlier submissions' records and ends still play.
- `nvn_gpu.cpp` `submit_on_render_thread`: when `f.rec.threaded()` and nothing after the draw path needs the buffer on the render thread
  (no `[prof] gpu_passes` tail, no `rec_hash`, `[nvn] submit_batch = 1` with the batch empty, a signalling serial), the GPU-busy tail
  timestamp goes through Rec (`write_timestamp`), the front ends its prologue (own pool), and `async_submit_play` is queued with
  {prologue, serial, present-timeline wait}: on nvn-vk it runs `vkEndCommandBuffer` and the `vkQueueSubmit2` that `flush_batch` would have made
  (same signal and wait, `test_device_lost` counted, failures through the shared `submit_failed`); a fault drops the commands and submits
  only the signal (as the front's abort path). The front sets `submitted` / `flushed` as if flushed (handed over in order).
- Queue order: everything else that puts work on the queue or idles it waits for the owed submits first: `rec_drain_submits()` (any thread,
  waits until the last queued end record has played) at the top of `flush_batch` (so `split_flush`, `submit_recorded`, the sparse bind and the
  debug sync submit), `take_batch_for_present` (the present's submit and the RENDERSUBMIT_END marker come after the frame's submits), and
  `gfx::Device::submit_once` / `wait_idle` through a new queue-order hook (`set_queue_order_hook`, set at `bring_up`, cleared at shutdown).
  `rec_sync_active` (device-lost retire, `flush_deferred_destroys`, shutdown) also waits for what earlier submissions left.
- Lifetime (A2's audit, re-read for an end that runs after the front moved on): deferred destroys are keyed by serial and run after the GPU
  completed it, which needs the back end's submit first; slot reuse waits for the slot's serial the same way; the immediate destroys after an
  idle go through `wait_idle` (hook: drained) or `rec_sync_active`.
- Wake-up: nvn-vk used to sleep on `active_` (0 -> 1 at the next submission); with end_async deactivating while records are still queued, a
  whole submission between its check and its wait left it asleep with the end unplayed: the first boot froze (run `083201`: nvn-vk in atomic
  wait, the render thread in `rec_drain_submits`). It now sleeps on the publish counter, with a sleeping flag the producer reads after every
  publish (seq_cst on both sides). (The old protocol had the same window in A2, narrower: a whole submission between check and wait.)
- Debug key `[nvn] rec_async_end` (default on): `false` keeps A2's synced end, for the A/B below. rstats `backend thread:` counts the
  submissions ended on the back end per frame.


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


**Leg 2** (DLL ee229e6, `work\l2-rt`):
4. Unit test `gfx_nvn_rec.thread_end_async_many_short_submissions_never_stall` (3000 short end_async submissions with pauses; a stall fails
   after 30 s): **before** (nvn_rec.cpp of b6975ac, the old wake-up) "stalled", **after** (ee229e6) pass; with it `gfx_nvn_rec` 15/15 (also
   stream order, a record that threw, drop after end_async). Suite: 169/170, the failure is `play_pad_live` (virtual pad / gamepad count:
   Steam was running; it passed at 08:24 on the leg-2 code, no input code is touched): environment.
5. Freeze found and fixed: run `083201` (b6975ac, cutscene) froze at boot (nvn-vk asleep, render thread in `rec_drain_submits`); after the
   wake fix `083526` (ee229e6, cutscene_glitch_0073 `-UserIni`, `nvn.replay_backend=thread, nvn.replay_stats=600`): PASS, `mpfmap/ma0301`,
   shot c60 (the cut to Juju and the old man) intact, errors 0; **syncs/frame 2.0 (DLSS only), 1.0 submission/frame ended on the back end**.
6. Performance, perf_rotate, interleaved I S T I S T on one DLL (ee229e6; `nvn.replay_stats=600`; S = `nvn.replay_backend=thread,
   nvn.rec_async_end=0` (A2's synced end), T = thread (async end); no compiler at each start; place checked: 2 `mpfmap/ma0101`, PERF_END):
   | run | variant | us/draw | front ms/frame | busy | syncs/frame | hitch mean / 1 % low |
   |---|---|---|---|---|---|---|
   | `084025` | I inline | 2.221 | 4.10 | - | - | 116.0 / 87.8 |
   | `084330` | S thread, synced end | 1.578 | 2.93 | 1.33 | 6.0 | 116.0 / 92.1 |
   | `084658` | T thread, async end | 1.611 | 2.97 | 1.40 | 3.0 | 115.6 / 88.7 |
   | `085026` | I inline | 2.205 | 4.06 | - | - | 116.0 / 97.2 |
   | `085354` | S | 1.612 | 2.95 | 1.31 | 6.0 | 116.0 / 98.5 |
   | `085723` | T | 1.591 | 2.90 | 1.37 | 3.0 | 114.1 / 86.0 |
   Means: I 2.213, S 1.595, T 1.601 us/draw. **Thread vs inline -0.61 us/draw (-28 %), front -1.15 ms/frame. Async end vs synced end: no
   difference (+0.006, noise)**: in Colony 9 one replay submission a frame ends on the back end, and the front's end wait was already tiny
   (0.006 ms/frame waiting); the submit (~0.1 ms) moves off the render thread but the present drains right after. 1 % lows interleaved:
   inline and thread alike (the leg-1 inline 44 vs thread 25 was time of day).

**Guards** (DLL ee229e6, `work\l2-rt`; resumed 09:17 in the main session, OBS/GSM attached):
7. **Validation, thread + async end**: perf_rotate `091728` (`xc1de.fps=120, nvn.replay_backend=thread, gfx.validation=1`, 300 s): PASS,
   PERF_END reached; the only VUID is the known `VUID-RuntimeSpirv-maxCombinedClipAndCullDistances-00710` (8x, 0063): **no new VUID**.
8. **Device-lost, thread + async end**: `092122` (`nvn.test_device_lost=4000`, 75 s): the simulated loss came from the async submit on nvn-vk
   (`nvn async submit(vkQueueSubmit2)`) at 40.5 s; report and log name a pass (`stage 0x1: pass 3840x2160 c1:97 d:129`); the game ran on to
   64.8 s, no hang. Verdict FAIL by design (a device-lost report).
9. **Pacing**: film_0027 `092302` (thread, `nvn.film_slot_trace=1`, 440 s): PASS; `film_slots.py`: **PASS**, 0 steps back in 2813
   presents, 0 unmatched inside a film (film 1: 140 of 743 pictures never shown, ends on #730 of 743; film 2: 83 of 128 never shown; run
   lengths mostly 4 presents). No earlier thread-mode film run to compare the never-shown counts with: inline on the same DLL in step 12.
10. **Smoke** `092940` (defaults, 60 s): PASS. `tools\ci\check.ps1`: ok.

**Review fix** (6f000a5, DLL `build\rt`; F: ran full at ~09:57, see History):
11. **Back-end throws + validation**: perf_rotate `093209` (`nvn.replay_backend=thread, gfx.validation=1, nvn.test_throw_every=997`, 300 s;
    the throw is now injected on nvn-vk when the end is async): PASS, PERF_END; 12 submissions threw on nvn-vk, each dropped and each followed
    by `replay state reset before submission N` on the render thread; the game ran on. VUIDs: the known ClipDistance one (8x),
    `vkGetDeviceFaultInfoEXT-device-07336` (9x: `gpu_report` queries the fault info on every render throw, also on the synced path), and
    **`vkCmdBeginRendering-09592` / `vkCmdDraw-09600` 30x each, one burst after each dropped submission**: the front's tracked image layouts
    include the dropped submission's transitions. Comparison `095303` (same, `nvn.rec_async_end=0`: the throw is on the front, before
    `record(f)`): no layout VUID, 12 throws, but not equal: a throw before the recording leaves no tracked transition behind. A record that
    throws on nvn-vk under A2's synced end (or anything that throws late in a recording) drops the same transitions: the abort path has never
    rolled the layout tracking back. Out of scope here (follow-up issue); it needs a throw, and the game runs on.
12. **Pacing, inline vs thread** (film_0027, `nvn.film_slot_trace=1`, 440 s; logs moved to the session scratchpad when F: filled):
    `093603` inline: film_slots **PASS**, 0 steps back / 2775 presents, never shown 137 + 84; `094242` thread: **PASS**, 0 / 2788, never shown
    144 + 86 (and 140 + 83 in step 9): thread mode skips the same pictures as inline (a 30 fps film at ~110 presents/s).
13. **Smoke** `094919` (defaults, 60 s): PASS. Unit tests: 169/170 with a sandbox game starting beside it (`gfx_scene`'s env screenshot
    not yet written when read: 3 failures in a row under that load); alone `gfx_scene`, `gfx_nvn_rec` (15/15), `gfx_nvn_mask_clear` pass.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->
- None in leg 1 (the existing `backend thread` rstats lines measured it).
- Leg 2: debug key `[nvn] rec_async_end` (kDebugKeys, keys.tsv, DIAGNOSTICS row "Recorder equality"); rstats `backend thread:` field
  "ended on the back end N/frame". Both meant to stay (A5's policy / A/B); promote or drop at review.

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1. Defaults (inline): play 10 minutes in Colony 9: picture and fps as before (nothing changes without the debug keys).
2. Optional, thread mode: `[debug] enabled = 1`, `[nvn] replay_backend = thread`: walk in Colony 9 and into the Gaur Plain cutscene:
   same picture, no stall or freeze at boot or at the cut; the log has no `a record threw on nvn-vk` line.

## History
- 2026-12-16 07:51: new
- 2026-12-16 08:00: triaged (main session): next: fix (xc1de-feature, Opus: design of the submit move)
- 2026-12-16 07:52: status triaged -> in-progress; branch  -> feature/rec-a3
- 2026-12-16 08:30 (xc1de-feature): leg 1 done (309fd5b): syncs/frame 20-26 -> 5.0 in Colony 9 and the 0073 cutscene, rec_hash 0/0,
  -0.056 us/draw against base thread. Leg 2 (submit on nvn-vk) next.
- 2026-12-16 09:05 (xc1de-feature): **paused at the user's request** (token budget). Done and committed: leg 1 (309fd5b), leg 2 (aa92204,
  b6975ac, ee229e6 wake fix, ddfdef1 stall test), docs (DIAGNOSTICS row, MODIFICATIONS.md row, this file). Numbers: Regression check 1-6.
  Result: syncs/frame single-digit (Colony 9 3.0, cutscene 2.0; DLSS evaluate is the rest); leg 2 gives no measurable CPU gain here (one
  submission a frame), so whether to keep it (risk: queue order, new freeze class just fixed) or default `rec_async_end` off is a review /
  user call. Nothing uncommitted. **Next step**: run the remaining guards on `work\l2-rt` (ee229e6 DLL; rebuild with build-dll.ps1 if gone):
  validation perf_rotate `-Seconds 300 -Set xc1de.fps=120,nvn.replay_backend=thread,gfx.validation=1` (no new VUID); device-lost
  `-Seconds 75 -Set xc1de.fps=120,nvn.replay_backend=thread,nvn.test_device_lost=4000` (report names a pass, no hang); film_0027.tt `-Seconds 440
  -Set xc1de.fps=120,nvn.replay_backend=thread,nvn.film_slot_trace=1` + `py -3 tools\dev\film_slots.py <run>`; 60 s default smoke;
  `tools\ci\check.ps1`; then fill Verify steps and set fix-ready. Scratch runner: series2.sh pattern (all `-DebugMode -Save film-0027`).
- 2026-12-16 09:35 (main session): guards on ee229e6 all hold (Regression check 7-10). Review (`/code-review high`): one finding: a record
  that throws on nvn-vk drops the submission after the front moved on, and nothing reset the front's replay state (the synced end's catch
  runs `replay_abort_submit`). Fixed in 6f000a5: the render thread runs it before its next submission; `test_throw_every` injects on nvn-vk
  when the end is async. Rerun 11-13: reset logged after every drop, game runs on; the layout VUIDs after a drop are the abort path's
  (pre-existing, follow-up). **F: is full** (0 bytes at 09:57: `work\` holds 150 GB of sandbox runs); the last run's end shot failed to write.
- 2026-12-16 10:00: status in-progress -> fix-ready
- 2026-12-17 15:07: status fix-ready -> verifying
