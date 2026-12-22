---
id: 0049
title: Render thread: small replay fixes and push_uniforms / ubo_only_rebind by default (0047 items 2, 3)
type: feature
status: resolved
severity: S3
area: fps
found_in: dev@55194a0
branch: feature/replay-small-fixes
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
From the 0047 survey (ranked list, items 2 and 3; read `docs/issues/0047-performance-survey-ranked-speed-ups-for-weaker-h.md` sections "Survey findings, leg 2", "Ranked list" and
"Diagnostics wanted"): cut the render thread's replay time, the chain that holds the frame at 120 fps and on weaker CPUs.

## Repro
1. `perf_rotate.tt`, fixture film-0027, reference ini, `xc1de.fps=120`, `nvn.replay_stats=600`: rstats `pass` ~0.50, `dyn` ~0.24,
   `sets` ~0.85 us/draw (0047 R2 / leg 2 numbers).

## Expected / Actual
- Expected: render thread -0.75 to -0.85 ms per frame in total.
- Actual: the costs in 0047.

## Evidence
0047 item 2: pass checkpoint tag built with snprintf/string/map per pass (`nvn_replay.cpp:1427`, `vk_device.cpp:1518`, 0.21 ms);
`fs_list_matches` memo of 8 colliding slots (`nvn_replay.cpp:4191`, 0.22 ms); a new/free in `run_list` (:7733, 0.13 ms).
Item 3: `[nvn] push_uniforms` + `ubo_only_rebind` exist (`nvn_pipeline.cpp:768-785`, `nvn_replay.cpp:5172`), -0.25 to -0.35 ms in 2 runs,
picture not compared yet.

## Root cause
Not a defect: measured overheads (0047).

## Fix
(a) done, three item-2 fixes (RT, `third_party/fefw-recomp/runtime`):
- pass checkpoint: `Device::intern_checkpoint` + `cmd_checkpoint_stable` (`vk_device.cpp`, `gfx.h`); `ensure_pass` keeps the interned pointer per distinct pass shape (32 slots), so no `snprintf`/string/map/mutex per pass; `cmd_checkpoint` kept, same behaviour, so device-lost reports still carry pass tags (the pointer is the same interned text `query_checkpoints` reads).
- `fs_list_matches`: new `nvn_fs_list.h` (`FsListCache`): per-key entry found by literal address, memo of the last shader per key, empty list answers without touching the shader; map fallback past 16 keys.
- the `new`/`free` in `run_list`: found to be the quad/polygon/line-loop index conversion (`std::vector in` + `idx` per such draw, three sites): reused render-thread scratch vectors (`prim_in_scratch`, `convert_prim_indices` returns a ref).
(b) NOT done: item 3 stays off by default (see History 2026-12-14 for why).

## Regression check
Unit test `tests/gfx/test_nvn_fs_list.cpp` (group `gfx_nvn_fs_list`): old 8-slot implementation copied in the test vs `FsListCache` and the pure rule over 10 keys x 19 hashes x 3 rounds, plus 40 distinct keys (map path). Before: does not build (no `nvn_fs_list.h`). After: `unit.exe gfx_nvn_fs_list`: 2 passed, 0 failed (built with clang-cl as in `scripts/nvn_unit.ps1`, which cannot link in a worktree without `build/release/nxrt.lib`).
rstats (us/draw, perf_rotate, film-0027, reference ini, fps=120, replay_stats=600; settings keys off default: xc1de.fps=120, nvn.replay_stats=600). A build/run by other agents may have overlapped, not controlled:
| | pass | dyn | sets | pipe |
|---|---|---|---|---|
| 0047 R2 (before) | 0.50 | 0.24 | 0.85 | 0.43 |
| this branch, `20261214-142354` | 0.44-0.46 | 0.12-0.13 | 0.74-0.79 | 0.39-0.40 |
Guard: dyn <= 0.12 met (0.12-0.13), pass target ~0.38 not met (0.45: the rest is vkCmdBeginRendering, not the tag), sets <= 0.72 only with item 3. The same run: PASS, 116.0 fps mean, 1% low 99, errors 0. The quad-conversion fix is not visible in these numbers (few such draws in this scene).

## Diagnostics added
- None in the code. `tests/tt/shots_pair_0049.tt` (script for A/B shot pairs) is kept as a test asset.

## Verify steps
1. Play Colony 9 for a few minutes with the new build: no new visual glitch, no stutter (nothing user-visible should change; this is a speed fix).

## History
- 2026-12-14 14:18: new
- 2026-12-14 (main session): filed from 0047 at the user's request (items 2 + 3); next: fix (xc1de-feature, Sonnet).
- 2026-12-14 14:18: status new -> triaged
- 2026-12-14 14:19: status triaged -> in-progress; branch  -> feature/replay-small-fixes
- 2026-12-14 (feature agent): item 2 implemented and measured (see Regression check). Item 3 NOT flipped. Pairs (keys on = `nvn.push_uniforms=1,nvn.ubo_only_rebind=1` vs off, `shots_pair_0049.tt`, 3 shots each, standing): film-0027 off `20261214-143716` / on `20261214-144830`; colony9-commercial-1022 off `20261214-145459` / on `20261214-150014` (all PASS, errors 0). Both fixtures load into a live battle (Colony 9, Lv 12 party, enemies moving), so the frames differ by game state: the mean per-pixel difference between off and on is 6-7 (of 255), but two off shots 3 s apart in one run differ by 0.19 only through animation, and the pictures read the same by eye in lighting, shadows, materials, HUD (only enemy/effect positions differ). That is not the equal-picture proof the brief asks for, and no validation-layer run was made (the layer needs the Vulkan SDK / a debug build). Measured effect with the keys on (colony9 pair): sets 0.81 -> 0.65 us/draw (alloc+update 0.26 -> 0.11), pass 0.53 -> 0.50, dyn 0.14 -> 0.13: about -0.25 ms/frame, as 0047 said. Next for item 3: a deterministic scene (title, or a fixture saved outside a fight) pair + one validation run, then flip the defaults in `nvn_pipeline.cpp:652` and `nvn_replay.cpp:364` and `config/keys.tsv`.
- 2026-12-14 15:04: status fix-ready -> fix-ready
- 2026-12-14 15:12: status fix-ready -> verifying
- 2026-12-21 16:27: status verifying -> resolved
- 2026-12-21 (main session): verified by the user on the installed build 3a56b98 (re-lifted 2026-12-18 22:09), sessions play-1797660752 (1.6 h) and play-1797705721 (4.3 h): no error lines, no crash or freeze, 115 fps median at 120; the user saw nothing wrong in the visual steps. push_uniforms on by default (`uniform buffers: pushed with each draw`), no new glitch or stutter. Resolved.
