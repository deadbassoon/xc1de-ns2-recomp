---
id: 0078
title: MT replay A1: Rec recorder for the draw path, inline and loopback modes (no threads)
type: feature
status: verifying
severity: S3
area: fps
found_in: dev@75edcb6
branch: feature/rec-inline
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
Step A1 of `docs/plans/mt-replay.md` (read "Design: Stage A", "Steps" A1-A2, "Gate G0 result" and the 2026-12-16 status line first;
0051 is the plan issue, 0076 the `[nvn] rec_hash` probe now in dev). Gate G0 said GO (driver share 35-38 % of the replay,
1.3-2.1 ms a frame, is what Stage A moves off the render thread).
Scope:
1. `Rec`: the object the replay records through instead of `vkCmdX(F->cb, ...)` for the draw path named in the plan (`begin_draw`,
   `ensure_pass`, `end_pass`, `set_dynamic_state`, `bind_sets`, the `do_draw_*` functions, clears) in
   `third_party/fefw-recomp/runtime/src/gfx/nvn/nvn_replay.cpp`. Fixed-layout records (id + arguments, pointer arguments copied
   behind them), the format A2's queue will carry.
2. `[nvn] replay_backend = inline | loopback` (default `inline`). `inline` forwards to `vkCmdX` at once: same calls, same order as
   today. `loopback` (debug key in `kDebugKeys`) encodes every record into a buffer and plays it from there on the same thread at
   once (or at the next sync point): it exercises the encoder/decoder with no threads. `thread` is A2, not here.
3. Unconverted sites stay direct; give `Rec` the `sync()` entry point (a no-op in these two modes) and call it at every site that
   touches `F->cb` directly, so A2 only has to make it real. List the sites in the issue.
Guards (0076 found no cross-run determinism, so no byte-equality across builds):
- In-run equality, loopback: hash each record's arguments at the `Rec` API boundary and compare with `[nvn] rec_hash`'s shim
  hash of what was played, per submission; 0 mismatches over `perf_rotate.tt` and `tests/tt/cutscene_glitch_0073.tt` (or
  `film_0027.tt`). A unit test per record type with poisoned source memory after encode (the plan's Risks table).
- `vk calls/frame` (rec_hash 10 s line) inline vs dev within 0.1 % in a steady window; rstats us/draw inline within +-0.05 of dev
  (quiet machine: no compiler running at the start).
- `@shot` pairs inline vs loopback at fixed times look identical; `gfx.validation=1` run clean of new VUIDs (the known
  geometry-shader ClipDistance one from 0063 is pre-existing).
Out of bounds: threads, descriptor allocation moves (A4), the present path, any change of call order. Mechanical commits per
group of sites so a regression bisects.
## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence

## Root cause
Not a defect: step A1 of the MT replay plan (the recorder that A2's back-end thread will play).

## Fix
**`Rec`** (`RT/src/gfx/nvn/nvn_rec.{h,cpp}`), a member of `Frame` (`nvn_gpu_internal.h`), which no longer has a `cb` field:
- `Frame::rec` holds the command buffer; `Frame::cmd()` = `rec.sync()` + the buffer: **every direct site** (everything not converted,
  in every file) now gets the buffer through `cmd()`, so "sync() at every site that touches F->cb" is enforced by the compiler, not by a
  list. Identity uses (caches keyed by buffer: `g_bound_*_cb`, `g_sets_cb`, `g_pushed0.cb`, fb memo key, `g_bound_dyn`) read
  `rec.handle()` (no sync). `rec.reset(cb, loopback)` at submission begin and on the abort path (drops pending records); `retarget` in
  `split_flush` (after its `cmd()` synced); `f.rec.sync()` right after `record(f)` (before the tail timestamps and `rechash::sub_end`).
- Inline (default): each method is `if (!loop_) vkCmdX(cb_, ...)` in the header: same calls, same order.
- Loopback: records = 16-byte header (player function pointer + size in words) + payload, in 64 KiB chunks that never move until
  played (an oversized record gets its own chunk), so pointer arguments are copied behind the fixed part and referenced absolutely.
  Value-only records come from one template (`cmd<&vkCmdX>(args)`: a `std::tuple` of the PFN's parameter types, played through the
  volk pointer read at play time); 19 hand-written encoders for pointer arguments (blend constants, depth bias 2 + its representation
  pNext, viewports, scissors, vertex/xfb buffers (5 kinds), descriptor sets, push descriptors (image/buffer/texel infos by type),
  template push, push constants, BeginRendering, PipelineBarrier2, ClearAttachments, ClearColor/DepthStencilImage, debug label,
  UpdateBuffer, CopyBuffer). An unknown pNext chain falls back to `sync()` + the direct call.
- Barrier helpers `image_barrier` / `memory_barrier` / `transfer_pre/post_barrier` (`nvn_gpu.cpp`) gain `Rec&` overloads (one builder,
  two emitters).
- Key `[nvn] replay_backend = inline | loopback` (debug key; `config/keys.tsv`, `kDebugKeys`). `thread` is A2.
- `nvn_rec_hash` (A0's probe) gains the loopback check: Rec hashes each record at its API by calling the same `vkCmdX` on a sentinel
  buffer (`front_cb()`: the shim hashes into "front" and does not call the driver); while Rec plays, the shims also hash into "played";
  `sub_end` compares them per submission; a call into the submission's buffer that Rec did not play while records were pending is
  counted as an unsynced direct call (a site that missed `cmd()`), with its function name in the log. New shim:
  `vkCmdSetCheckpointNV` (the pass checkpoints now go through Rec).

**Converted (commits per group, each builds):** 1 passes: `flush_write_mem_barrier`, `xfb_end_in_pass`, `end_pass`, `ensure_pass`
(barrier, checkpoints, BeginRendering); 2 dynamic state: `set_viewports_and_scissors` (incl. the pillarbox ClearAttachments),
`set_dynamic_state`, `earlyz_depth_state`, `earlyz_stencil_state`, `earlyz_prepass_begin/end`, `earlyz_mask_rebuild`; 3 binds:
`bind_index_buffer_cached`, `push_set0` (incl. the template push), `bind_sets`, `begin_draw` (pipeline, xfb bind/begin, push
constants, vertex buffers, lazy occlusion query); 4 draws: `do_draw_arrays`, `do_draw_elements`, `draw_indirect_cpu`,
`do_draw_indirect`, `do_draw_xfb`, `quad_split_draw`, `snapshot_instances`, `draw_occ_begin/end`; 5 `do_clear_color`,
`do_clear_depth_stencil` (the ClearAttachments path), `do_clear_texture`, `cw_end_query`, `occ_end_query`, run_list's debug labels,
occlusion/counter query begin/reset, game barriers (`PipelineBarrier2`, `memory_barrier`).

**Direct sites left (each syncs through `cmd()`; A2 counts them per frame, A3 converts the hot ones).** `nvn_replay.cpp`:
`film_probe_flush`, `flush_rt_cpu_readback`, `feedback_prepare`, `vol3d_prepare`, `flush_compute_out`, `compute_out_guard`,
`sh_barrier_once`, `shadow_of`, `shadows_after_dispatch`, `temporal_for_draw`, `scene_upscale_for_draw`,
`try_bypass_upscaled_output_compute`, `do_dispatch`, `flush_pending_reports`, `report_from_query`, masked clears (`g_mask.record*`
in `do_clear_color/depth_stencil`), `do_copy_buffer_texture`, `do_copy_texture_texture`, `do_downsample`, `do_write_memory`, run_list's
fills/copies/semaphore ops, `replay_begin_submit` (draw_occ frame begin), `replay_end_submit` (out_end_submit, mirror_capture_end,
open query/labels); `nvn_gpu.cpp`: `gpass_stamp`, `split_flush`; `nvn_gpu_pool.cpp`: `mirror_capture_begin` (cap_put),
`mirror_begin_submit`; `nvn_gpu_texture.cpp`: `move_layout` (every `tex_transition`, also those ensure_pass and prepare_textures
make), `copy_regions_to_image`, `sparse_update`, `fill_zero`, `swap_image`, `gpu_pitch_copy`, `gpu_untile_impl`, `snapshot_record*`,
`dump_texture`, `download_texture`; `api_dlss_replay.cpp`: `to_general`, `blit_out`, `dump_worker`, `dlss_replay` (NGX evaluate);
`nvn_hudless.cpp`: `hudless_capture`, `hudless_view`; `nvn_framegen.cpp`: `fg_note_eval`; `nvn_present.cpp` (own Frame, inline).

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->
1. **Unit test** `RT/tests/gfx/test_nvn_rec.cpp`, group `gfx_nvn_rec` (6 tests: inline forwards at once; loopback plays at sync in
   order and the abort reset drops; 12 value records and 21 pointer records (every encoder, both clear kinds, null xfb arrays) with their
   sources poisoned by volatile stores before the play: played hash == API hash, 1 call each; 10001 records over several chunks plus a
   64 KiB UpdateBuffer in its own chunk; a direct call while records are pending is counted). No device: counting stubs under the
   rec_hash shims. **Before**: it does not build without `Rec`; as a sensitivity check, a mutation that makes the viewport encoder
   shallow (`r->p = p`) fails it (`c.front == c.played viewports`, 5 passed 1 failed); **after**: 6/6. Whole suite
   `tools/ci/unit-tests.ps1`: 170/170 groups pass (`test_nvn_texgpu.cpp` moved to `f.cmd()`).
2. **In-run equality, loopback** (`nvn.replay_backend=loopback, nvn.rec_hash=600`):
   - `perf_rotate.tt`, run `F:\Games\XB\work\sandbox\rec-inline\runs\20261216-020649` (DLL of the clears commit, built before it was
     committed: build-info c0a8db1 + the clears diff; settings off default: `xc1de.fps=120, nvn.replay_backend=loopback, nvn.rec_hash=600`,
     reference ini): PASS, errors 0; place checked (2 `mpfmap/ma0101` loads, shot `end` shows Colony 9's commercial district);
     **18130 submissions compared, 0 mismatches, 0 unsynced direct calls**.
   - `cutscene_glitch_0073.tt` (fixture cutscene-glitch, `-UserIni`), run `...\runs\20261216-022242` (DLL eab7221 = this branch merged
     with dev; `-Set nvn.replay_backend=loopback, nvn.rec_hash=600` over the install's ini): PASS, errors 0; place checked (2
     `mpfmap/ma0301` loads; shots c40/c60 show the field and the cut to Juju and the old man, nothing broken); **15353 submissions,
     0 mismatches, 0 unsynced**.
3. **Validation layer, loopback**: `perf_rotate.tt`, run `...\runs\20261216-022918` (DLL eab7221; `xc1de.fps=120,
   nvn.replay_backend=loopback, gfx.validation=1`, reference ini): PASS, place checked (2 `mpfmap/ma0101` loads, PERF_END reached at ~37 fps);
   the only VUID is the known geometry-shader `VUID-RuntimeSpirv-maxCombinedClipAndCullDistances-00710` (8x, pipeline creation, issue 0063):
   **no new VUIDs** (no layout, render-pass or order complaint from the recorded commands).
4. **Inline vs dev**, `perf_rotate.tt`, one run each, same sandbox, `-DebugMode`, settings off default `xc1de.fps=120, nvn.replay_stats=600,
   nvn.rec_hash=600` (reference ini); no compiler running at either start; place checked in both (2 `mpfmap/ma0101` loads). dev = dev@224a9e5
   (detached worktree `.claude/worktrees/rec-inline-base`) run `...\runs\20261216-030119`; inline = eab7221 run `...\runs\20261216-031806`.
   - `vk calls/frame`, the two 10 s windows inside PERF_MEASURE..PERF_END: dev 15860.5 / 15913.2; inline 16251.3 / 16322.1, of which
     `SetCheckpointNV` 389.1 / 388.8 is newly *counted* (this branch shims it; dev's rec_hash did not), not newly issued. Without it: inline
     15862.2 / 15933.3 = **+0.01 % / +0.13 %, means +0.07 %**; the per-function top 10 agree to the decimal (DrawIndexed 1730.8 vs 1731.2,
     BindIndexBuffer 1671.6 vs 1669.7, PushDescriptorSetWithTemplate 1016.2 vs 1014.1, ...). Same stream: met.
   - rstats us/draw (4 windows in the measured turns): dev 2.304, 2.333, 2.303, 2.344 (mean 2.321); inline 2.407, 2.409, 2.332, 2.409 (mean
     2.389): **+0.068, over the +-0.05 bound**, with one inline window equal to dev, and both runs carry rec_hash's ~0.25 us/draw shim cost (its
     variance too). **Open**: a rec_hash-off pair (`xc1de.fps=120, nvn.replay_stats=600` only) decides whether this is noise or Rec's inline
     cost (one load + branch per call, the out-of-line template push, a pending check per `cmd()`); see Resume here.
5. **Shots**: `end` of the inline run and of the loopback run 020649: both the commercial district, characters, HUD and lighting intact, no
   artefact (the turn does not end at the same camera angle, so no pixel compare).

- 2026-12-16 04:10 (main session): guard 4 measured, A B A B on perf_rotate (`xc1de.fps=120,nvn.replay_stats=600`, film-0027, no
  rec_hash, no compiler running at each start; OBS attached): replay us/draw (replay ms/frame / draws, the 4 rstats windows inside
  PERF_MEASURE..PERF_END) base dev@224a9e5 `rec-inline/runs/20261216-033608` 2.049, A1 @67afabe `-034136` 2.097, base `-034822` 2.051,
  A1 `-035830` 2.114. **A1 inline = +0.055 us/draw (+2.6 %, ~0.1 ms/frame), consistent in both pairs: over the +-0.05 bound, not noise.**
  Next leg: find and remove the inline-mode overhead (candidates from Resume here: out-of-line template push, the pending check in
  `cmd()`, the per-call mode branch; consider making the inline wrappers header-inline with the mode test hoisted per submission),
  then the same A B A B pair (base DLL in `.claude/worktrees/rec-inline-base/build/rt`).

- 2026-12-16 04:50 (main session): review (`/code-review medium`): one finding, fixed: with `[nvn] split_draws` the loopback check
  kept rec_hash's main target on the old command buffer after `split_flush` retargeted `Rec` (false MISMATCH lines, unsynced calls into
  the new buffer not flagged). `rechash::retarget_main(cb)` after the split barrier in `split_flush` (nvn_gpu.cpp). Runs: loopback +
  rec_hash + `split_draws=400` (`rec-inline/runs/20261216-044153`, no splits: mirror_capture blocks them) and + `force_split_draws=1`
  (`-044502`): PASS, 0 mismatches, 0 unsynced. No log line shows a split happened, so the split path itself is confirmed by reading only.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->
- `[nvn] replay_backend` (debug key, `kDebugKeys`, `config/keys.tsv`): stays a debug key until A2 adds `thread` (then promoted with it).
- `nvn_rec_hash`: loopback front/played targets, per-submission compare, unsynced-call counter, 10 s `loopback:` line, `vkCmdSetCheckpointNV`
  shim; documented in `docs/DIAGNOSTICS.md` (row "Recorder equality"). Part of the A0 probe (debug key `[nvn] rec_hash`); kept for A2/A3.

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1. Play 10 minutes with the default settings (Colony 9, one battle, one cutscene): the picture and frame rate are as before (inline mode
   records the same Vulkan calls as dev).
2. Optional, debug: `[debug] enabled = 1`, `[nvn] replay_backend = loopback`, `[nvn] rec_hash = 600`: the same scenes look the same, and the
   log's `nvn.rechash: loopback:` lines show 0 mismatches and 0 unsynced direct calls.

## History
- 2026-12-16 01:49: new
- 2026-12-16 01:50: status new -> triaged
- 2026-12-16 01:50: status triaged -> in-progress; branch  -> feature/rec-inline
- 2026-12-16 03:10: **Resume here** (if this leg stops): code, unit test, loopback equality (perf_rotate, 0073 cutscene) and validation are done
  and committed (Regression check 1-3). Left: guard 4, inline vs dev on `perf_rotate` (`xc1de.fps=120, nvn.replay_stats=600, nvn.rec_hash=600`,
  `-DebugMode`, one run each, quiet machine): dev = detached worktree `.claude/worktrees/rec-inline-base` at dev@224a9e5, DLL in its
  `build\rt` (run with `-Build <that>\build\rt -Topic rec-inline`); compare `vk calls/frame` (rec_hash 10 s lines inside PERF_MEASURE..PERF_END,
  want within 0.1 %) and rstats us/draw (within +-0.05); `@shot` pair inline (`end`, `loaded`) vs loopback run 020649. Then Verify steps,
  status fix-ready, and remove the base worktree (`git worktree remove`, after `git status` in it).
- 2026-12-16 03:45: **Resume here** (supersedes 03:10): everything is done except one guard. Guard 4 (inline vs dev): the call stream is equal
  (+0.07 %), us/draw measured +0.068 with rec_hash on in both runs (bound +-0.05). Next leg: one pair `perf_rotate` with
  `xc1de.fps=120,nvn.replay_stats=600` only (no rec_hash), dev DLL `-Build C:\Users\user\source\xc1de-ns2-recomp\.claude\worktrees\rec-inline-base\build\rt
  -Topic rec-inline` and this branch's DLL, quiet machine; if inline is within +-0.05: status fix-ready; if not, profile Rec's inline path
  (candidates: make `push_descriptor_set_with_template` inline when rec_hash is off; `cmd()` sync check). Then remove the base worktree
  (`git -C <it> status`, then `git worktree remove`).

- 2026-12-16 04:40 (leg 2): removed the inline overhead: `push_descriptor_set_with_template` is header-inline in `Rec` (loopback encoder moved
  to `enc_tmpl`), and the rec_hash `note_template_buffers` call is guarded by a member flag set in `reset()` (was an out-of-line call
  per push in every mode). Code `src` commit 0581536+edit. A B A B `perf_rotate` (`xc1de.fps=120,nvn.replay_stats=600`, film-0027, no compiler
  running at each start, OBS attached), replay us/draw over the 4 rstats windows: A1 `runs/20261216-041011` 2.131, base dev@224a9e5
  `-041526` 2.139, A1 `-041849` 2.139, base `-042534` 2.072; **A1 mean 2.135 vs base 2.106 = +0.029 us/draw (pairs -0.008 / +0.067): inside
  +-0.05** (was +0.055; run-to-run noise ~0.04). Unit test `gfx_nvn_rec` 6/6 (full suite 169/170: `gfx_pacing` failed under load, passes
  alone 3/0/2 skipped). Loopback + rec_hash 600 `perf_rotate` run `-043303` (`xc1de.fps=120, nvn.replay_backend=loopback, nvn.rec_hash=600`,
  `-DebugMode`): PASS, totals 19238 submissions / 0 mismatches / 0 unsynced. check.ps1 ok.
- 2026-12-16 04:36: status in-progress -> fix-ready
- 2026-12-17 15:07: status fix-ready -> verifying
