---
id: 0076
title: "[nvn] rec_hash: a hash of every Vulkan command a submission records (mt-replay step A0)"
type: feature
status: verifying
severity: S3
area: tooling
found_in: dev@75edcb6
branch: feature/rec-hash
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
Step A0 of the multi-threaded replay plan ([docs/plans/mt-replay.md](../plans/mt-replay.md), section Steps; issue 0051,
gate G0 passed 2026-12-16, numbers in the plan's "Gate G0"). Before any replay call is moved to another thread (A1-A3),
we need an equality check that says "this build records the same Vulkan commands as that one": a running hash per
submission over every `vkCmd*` call the replay makes into the submission's command buffer, plus `vk calls/frame`. Debug
key, off by default, zero cost when off. No change to what is recorded.

## Repro
Not a defect. Use: `agent-run.ps1 -DebugMode -Set nvn.rec_hash=1 ...` on a scripted run; read the `nvn.rechash` lines.

## Expected / Actual
- Expected: with `[nvn] rec_hash = N` (N > 0) the log gets, every N-th submission and at every script `@hash`, one line
  `nvn.rechash: sub <serial> frame <present#> calls <n> full <hash64> shape <hash64> pro <hash64>` and every 10 s a
  `vk calls/frame` summary; two runs of the same build and script give the same hashes at the same `@hash` marks (or the
  issue states why not and how the guard is made instead).
- Actual: nothing like it exists; rstats counts draws and passes, not Vulkan calls.

## Evidence
- [read in code] Vulkan device functions are volk globals: `volkLoadDevice(device_)` at
  `third_party/fefw-recomp/runtime/src/gfx/vk_device.cpp:1020` (after the Streamline interposer swap at :1012-1019). Every
  `vkCmd*` in `RT/src/gfx/nvn/*.cpp` goes through those globals: 69 distinct functions, 225 call sites (155 in
  `nvn_replay.cpp`; list in the plan, option 4). DLSS/NGX and Streamline record through their own pointers: not seen, fine.
- [read in code] A submission is bracketed in `submit_on_render_thread` (`RT/src/gfx/nvn/nvn_gpu.cpp:918`):
  `vkBeginCommandBuffer(s.cb)` :953, `record(f)` (= `replay_begin_submit` / `replay_lists` / `replay_end_submit`,
  `submit` :1209-1224; `nvn_replay.cpp:8625`, `:8922`) and `vkEndCommandBuffer(s.cb)` :987; the abort path re-begins at
  :979. The prologue (uploads, captures) records into a second buffer `s.pro_cur` (`Frame::prologue`, `nvn_gpu.cpp:545-562`,
  `end_prologue` :911).
- [read in code] Script marks: `@hash [label]` -> `tt::add_checkpoint` (`RT/src/testtools/tt_runner.cpp:489`,
  `tt_core.cpp:618`), logged as `tt: checkpoint '<label>' at frame N hash H`.
- [read in code] Debug keys: `kDebugKeys` in `RT/src/diag/config.cpp:102`; key docs in `config/key-docs.tsv`, then
  `py -3 tools/ci/config_table.py`. rstats output: `nvn_replay.cpp:875` (`[nvn] replay_stats`, :828).

- [measured, G0] Sizing: ~19.5 k NVN commands and 1650-1900 draws a frame in `perf_rotate` (film-0027); the driver is
  35-38 % of the replay (1.3-2.1 ms). Measure later steps with the G0 key set (`nvn.push_uniforms=1,nvn.ubo_only_rebind=1,
  memory.ww_hot_cold=1,memory.vamm_run_reserve=1` unless they have become defaults) so numbers compare with the plan's table.

## Root cause
Not a defect: the probe the plan's steps A1-A3 and B1-B4 use as their guard.

**Result for A1 (the determinism question): hashes do not compare across runs, even on a paused scene.** Same build, same script, twice
(`rec_hash_0051.tt`, perf_rotate with marks): the mark frames differ (11935 vs 11728) and so do the call counts (14417 vs 15242 at the
first mark); `full` and `shape` never match. Paused cutscene (`rec_hash_0051_paused.tt`, marks 10 frames apart on the still picture): within a
run the count alternates 18547/18269/18549/17165/18549/17166 (a period-2 pattern plus small noise), and run 2 shows the same
pattern with other values (17170, 18490, 18412, 18490, 18209, 17107): the recorded stream is not a pure function of the paused picture
(effects, dynamic resolution, upload timing). So later steps may rely on: (a) **in-run equality** (A2: the same submission's commands
recorded through the front end and the back end of one process: `full` must match exactly); (b) across runs only the statistical guard:
`vk calls/frame` in a steady scene is stable to 0.1 % between 10 s windows (4890.6, 4894.6, 4894.5, 4894.3 in one run, the rows
before the turn), and the per-function top-10 list. A byte-equal comparison of two builds needs a replay of one recorded game
submission through both (a record-and-compare mode: not built here, A2's job).

## Fix
Implemented as briefed: `RT/src/gfx/nvn/nvn_rec_hash.{h,cpp}` (Rec accumulator, field-by-field serializers, 69 shims generated by one
macro, registered at static init; `install()` after `volkLoadDevice` in `vk_device.cpp`; `sub_begin` after both
`vkBeginCommandBuffer(s.cb)` (normal and abort path), `sub_end` before `vkEndCommandBuffer`, `pro_begin` in `Frame::prologue`
(`nvn_gpu.cpp`)). Script marks: `tt::checkpoint_count()` (new, `tt.h`/`tt_core.cpp`, an atomic) is polled at each submission end; a mark logs
the next completed submission. The template push (`nvn_replay.cpp:4050`) tells the hasher its data with `rechash::note_template_buffers`
(no-op when off); the other template pushes are not made by the replay. Deviations: no rstats field (the 10 s `vk calls/frame` line
carries the same); `pro` stays empty in every run so far (no prologue was opened in these scenes: that path is untested in game);
`BeginRendering` pNext structs are hashed by sType only. Log line also has `procalls` and `shapepro`.
Implementation brief for xc1de-feature (Sonnet is enough; Opus if the determinism question below turns hard).
1. **Key** `[nvn] rec_hash` (int, default 0, into `kDebugKeys`): 0 off; N > 0 = log every N-th submission. Read once
   when the device is created; never toggled live (the shims are installed or not).
2. **Shims** (new file `RT/src/gfx/nvn/nvn_rec_hash.{h,cpp}`): right after `volkLoadDevice` (`vk_device.cpp:1020`), when the
   key is on, save each of the 69 `vkCmd*` volk pointers the nvn back end uses and replace it with a shim that (a) hashes
   the call if the calling thread has a hash target and the call's `VkCommandBuffer` is that target's buffer, then (b)
   forwards to the saved pointer. A macro per signature keeps this short; the ones with pointer arguments need a field
   serializer: `vkCmdBeginRendering` (VkRenderingInfo + attachments + pNext), `vkCmdPipelineBarrier2` (VkDependencyInfo +
   the three barrier arrays), `vkCmdPipelineBarrier`, `vkCmdBindDescriptorSets` (sets + dynamic offsets),
   `vkCmdPushDescriptorSetKHR` (writes with their infos), `vkCmdPushDescriptorSetWithTemplateKHR` (the template's data size
   is only known from the template: hash the handle + a size the call site passes, or leave the data out and say so),
   `vkCmdPushConstants`, `vkCmdUpdateBuffer`, `vkCmdBindVertexBuffers(2)`, `vkCmdSetViewport(WithCount)`,
   `vkCmdSetScissor(WithCount)`, `vkCmdCopy*`/`Blit`/`Resolve`/`Clear*` regions, `vkCmdClearAttachments`,
   `vkCmdBeginDebugUtilsLabelEXT` (hash the label string). Serialize field by field, never `sizeof(struct)` (padding).
3. **Hash target**: `rec_hash_begin(cb, serial)` at `nvn_gpu.cpp:953` (and :979 on the abort path: restart), `rec_hash_end()`
   just before :987, on the render thread only (thread_local target). The prologue buffer gets its own running hash
   (`pro`), started where `Frame::prologue` (`nvn_gpu.cpp:545`) begins `pro_cur`. Calls on other threads or other buffers are not hashed.
4. **Two hashes per submission**: `full` over function id + every argument byte, handles canonicalised; `shape` over
   function id + arguments with handles, buffer offsets and dynamic offsets left out (tolerates upload-ring positions and
   descriptor-set reuse that differ between runs). **Handles**: a raw `VkPipeline` / `VkDescriptorSet` / `VkImageView` /
   `VkBuffer` value differs from run to run; map each handle to its first-seen index within the submission (a small
   open-addressing table reset per submission) and hash the index. Within one run (A2: front end vs back end) raw values
   would also do; canonical is right for both.
5. **Output** (`NXLOG_I("nvn.rechash", ...)`): every N-th submission and, for every `@hash` the script issues, the next
   completed submission (add a hook from `tt::add_checkpoint` or a polled checkpoint counter; tests use `@hash` marks).
   Every 10 s: `vk calls/frame` (mean, and per function id the top 10). Also an rstats field `vk calls/frame` when both
   `replay_stats` and `rec_hash` are on.
6. **Cost**: off = nothing changes (pointers untouched). On: measure it once (us/draw with and without) and write it in
   key-docs; it is a debug probe, a few hundred ns per call is acceptable.
7. Docs: `config/key-docs.tsv` entry, `docs/DIAGNOSTICS.md` table row ("Vulkan stream equality: `[nvn] rec_hash`"),
   `third_party/fefw-recomp/MODIFICATIONS.md` line. Plan `docs/plans/mt-replay.md`: Status line + A0 done.

Out of bounds: no change to any recorded command or its order; no conversion of call sites (that is A1); no threads.

## Regression check
RESULTS (new probe, so there is no before/after of a defect; the guards below ran on commit 4a0c947 + this issue's commit):
1. Unit test `RT/tests/gfx/test_nvn_rec_hash.cpp`, group `gfx_nvn_rec_hash`: 6 passed (same content at two addresses equal; one field changed
   differs; raw handles canonicalised by first-seen order; shape ignores handles and buffer offsets, full does not; barriers; buffer
   copies). Whole suite `tools/ci/unit-tests.ps1`: 167/167 groups pass. `tools/ci/check.ps1`: ok.
2. Same build, same script, twice: `F:\Games\XB\work\sandbox\rec-hash\runs\20261216-004634` and `...20261216-010016` (settings off their defaults: `xc1de.fps=120,
   nvn.rec_hash=600,test.deterministic=1`, `test.script=rec_hash_0051.tt`): NOT equal (see Root cause). Paused cutscene, twice: `...011308` and
   `...011939` (`xc1de.fps=120, nvn.present_interval_hz=120, nvn.rec_hash=600`, `test.script=rec_hash_0051_paused.tt`): NOT equal.
3. Cost, one `perf_rotate` run per variant, same DLL, G0 key set (`xc1de.fps=120, nvn.replay_stats=600, nvn.push_uniforms=1,
   nvn.ubo_only_rebind=1, memory.ww_hot_cold=1, memory.vamm_run_reserve=1`): key off `...013125`: replay 3.65-3.87 ms/frame at ~1750-1860 draws
   (call 0.20-0.22); key on (600) `...013615`: 4.10-4.37 ms/frame (call 0.25-0.27): about +0.45 ms/frame = 0.25 us/draw, ~50 ns per
   vkCmd call at 5-15 k calls/frame. Off vs dev was not run (needs a dev DLL beside this one): with the key off no pointer is touched and the per-submission
   cost is three `g_on` tests; the G0 numbers for the same set (plan, "Gate G0 result") are within the run-to-run spread seen here.
Old text of this section (the brief):
The probe's own guards (plan, A0):
1. **Unit test** (`RT/tests/gfx/test_nvn_rec_hash.cpp`, model after `test_nvn_capture_order.cpp`): the serializer of each
   pointer-argument record hashes the bytes, not the pointer (same content at two addresses -> same hash; one changed
   field -> different hash; handle canonicalisation: two submissions with different raw handles in the same order -> same
   `full`).
2. **Same build, same script, twice**: `agent-run.ps1 -DebugMode -Save film-0027 -Script tests\tt\perf_rotate.tt -Set
   xc1de.fps=120,nvn.rec_hash=600,test.deterministic=1` (add `@hash` marks to a copy of the script after `@shot loaded` and
   in the measured turns, or a new `tests/tt/rec_hash_0051.tt`). Record whether `full` / `shape` match at the marks.
   If they do not (issue 0007's determinism question is open), compare on a paused scene instead
   (`tests/tt/paused_cutscene_0016.tt`, marks while paused: the same frame recorded again and again) and state which
   level of equality later steps can rely on: that statement is this issue's main result for A1.
3. Off-cost: one `perf_rotate` run with the key off on the same DLL: replay us/draw within noise (+-0.05) of dev.
Tiers 0-2 (`build-dll.ps1`, `tools/ci/check.ps1`, unit tests, one `agent-run` smoke).

## Diagnostics added
- Probe `nvn.rechash` log channel + `tests/tt/rec_hash_0051*.tt` scripts. `[nvn] rec_hash` (debug key): stays as a promoted tool for the whole mt-replay series (DIAGNOSTICS.md row); removed or
  kept by the decision at gate G1.

## Verify steps
1. Nothing for the user to play: a debug probe. Review the two-run hash comparison in this file.

## History
- 2026-12-16 (xc1de-feature): implemented, unit test + check + 6 runs; determinism result above (no cross-run equality, even paused). Open for A1: the in-run comparison mode is A2's job.
- 2026-12-16 (xc1de-investigator, issue 0051 gate G0): brief written; G0 passed (numbers in the plan). Next: number it
  (`issue.ps1`), triage, xc1de-feature.
- 2026-12-16 00:33: status new -> triaged
- 2026-12-16 00:33: status triaged -> in-progress; branch  -> feature/rec-hash
- 2026-12-16 01:48: status in-progress -> fix-ready
- 2026-12-17 15:07: status fix-ready -> verifying
