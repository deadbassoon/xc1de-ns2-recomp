---
id: 0089
title: Vertex explosions at the Colony 9 Armu save after installing dev 16d31b8 (0073 merge), default settings
type: bug
status: triaged
severity: S2
area: gfx
found_in: dev@16d31b8
branch: feature/regress-0089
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
User, 2026-12-16 ~21:05-21:09, right after installing dev @ 16d31b8 (the 0073 merge 16d31b8, RT diff vs the morning's
480e7f8: nvn_gpu_pool.cpp +353, nvn_replay.cpp, nvn_gpu.cpp, nvn_gpu_internal.h, nvn_snap_rules.h): at the 0087 save (fixture
`shadow-armu-c9`, Colony 9, Armu on the right) with default settings (log play-1797483951: mirror_capture on (auto), present_ahead 1,
shadow maps 4x then 1x via the debug menu) "I was getting vertex explosions here too... If I walked to the armu's side, it would
continuously glitch out." The same save on dev 480e7f8 this morning showed only the 0087 shadow problems, no explosions: a
suspected regression from the 0073 merge (its hardening commits 457843f / 517e266 / 006c03d touch code active with capture on:
compute_out_guard dirty bits, record_copies gpu_wr stamping, rebinds after a GPU write over a served snapshot).
Also the same evening (16d31b8): mirror_capture 0 + present_ahead 0 + mirror_gfx_storage_writeback 1 -> grass flickering black
already at the title screen and many artifacts in the Gaur Plain cutscene (play-1797483826, ma1401 title map).

## Repro
1. `agent-run.ps1 -Save shadow-armu-c9 -UserIni -Set hdr.mode=off ...` walking toward the Armu (the 0087 investigator's walk
   script, runs in work\sandbox\shadow-alias\runs\20261216-14*), installed DLL 16d31b8 vs a 480e7f8 build; shots every ~10 frames.

## Expected / Actual
- Expected: as on 480e7f8: no exploding vertices near the Armu.
- Actual: continuous vertex explosions when walking to the Armu's side.

## Evidence
**Verdict: not a regression of the 0073 merge.** All runs agent-run PASS unless noted; DLLs: 16d31b8 = `build\rt` of the main
checkout (identical to the install, md5 f13a2841...), 480e7f8 = the DLL the 0087 investigator ran this morning (copied from
`work\sandbox\shadow-alias`, built 10:35 from dev 480e7f8; the branch has no RT/xc1de code diff from 16d31b8). Settings: `-UserIni`
(the install's ini: shadow_scale 4, DLSS K, 3840x2160, mirror_capture / present_ahead / snapshot_instances auto,
mirror_gfx_storage_writeback 0), `xc1de.fps 120 (agent-run)`, `hdr.mode off (-Set)` plus the keys named per run.

1. Armu walk, defaults (capture on, present_ahead 1), fixture shadow-armu-c9, scripts in the 0089 agent's scratchpad (walk forward 280
   frames, to the Armu's side, camera turn, standing beside it):
   - 16d31b8 `F:\Games\XB\work\sandbox\regress-0089\runs\20261216-211927` (69 shots, every 10 frames) and `F:\Games\XB\work\sandbox\regress-0089\runs\20261216-213517` (59 shots, 20/30 frames apart): no exploding vertices.
   - 480e7f8 `F:\Games\XB\work\sandbox\regress-0089\runs\20261216-213238` and `F:\Games\XB\work\sandbox\regress-0089\runs\20261216-213819` (same script as 213517): no exploding vertices.
   - Same-position shot differences (pixels off by > 40 at 480x270): 480 vs 480 (213238/213819) mean 0.111, 480 vs 16d
     (213238/213517) 0.022, 480 vs 16d (213819/213517) 0.109: the DLLs differ no more than two runs of one DLL.
   - The user then confirmed (2026-12-16, to the main session) that the glitch beside the Armu is **the Armu's shadow**: issue 0087,
     seen on 480e7f8 this morning.
   - Code: with mirror_capture on, resolve_read goes to mirror_capture_bind before any of the 0073 changes; the rebinds in
     compute_out_guard / shadows_after_dispatch are gated on `!mirror_capture_on()`; snap_ser exists only without the capture; the
     trace_vb_clobber code runs only with its debug key. What does reach capture-on play: TRANSFER_DST on the upload buffers, and
     gpu_wr stamped by record_copies / note_pool_gpu_copy, read only by the CPU-snapshot paths (mirror_fill bit 4 may now take the GPU
     copy instead of a snapshot for pages a compute result was copied into: the safe direction).
2. Step-2 settings (`nvn.mirror_capture=0, nvn.present_ahead=0, nvn.mirror_gfx_storage_writeback=1`, `-DebugMode`, film-0027):
   - Title screen, 12 shots 600 ms apart, 16d31b8: `F:\Games\XB\work\sandbox\regress-0089\runs\20261216-213042` (hdr off) and `F:\Games\XB\work\sandbox\regress-0089\runs\20261216-215224` (hdr from the ini; the sandbox still
     gets an SDR swapchain: `scene SDR, wanted output sdr8`): no black grass.
   - Event Theater close-up, event_theater_0073_closeup.tt with sparse shots (one title shot, then a shot every 40 frames, 100 shots):
     16d31b8 `F:\Games\XB\work\sandbox\regress-0089\runs\20261216-214210`: Dunban close-up clean (q038, q040 kept); 480e7f8 `F:\Games\XB\work\sandbox\regress-0089\runs\20261216-214646`: the 0073 hair explosions (black shards over
     Dunban's face in q038, q040). Both show the same black sky with green bars in q079 (laser scene; not a difference).
     An earlier 16d31b8 attempt `F:\Games\XB\work\sandbox\regress-0089\runs\20261216-212351` lost all shots (FAIL, issue 0090).
   - So in the sandbox 16d31b8 is better than 480e7f8 with the step-2 settings; the user's real play of 16d31b8 with them (log
     play-1797483826) showed title-screen black grass and severe explosions: **0073 part A does not hold in real play**, which is
     0073's (reopen), not a regression of 16d31b8 against 480e7f8.
   - Real play vs sandbox, what differs: the user's display runs HDR (scene HDR, float16 targets; the sandbox gets SDR), the window has
     focus and input, and the sandbox takes shots. A shot's GPU wait (vk_renderer.cpp:1013-1020) comes after the captured frame was
     submitted, so that frame was made with the normal lag; with shots 40 frames apart the shots are unlikely to hide it alone.
     A capture of every frame without waits is proposed in issue 0091.
Shots kept: q038/q040/q079 of 214210 and 214646, a10 of 213238 and 213517; the rest deleted.

## Root cause
Not a regression of the 0073 merge as far as the sandbox can tell: 480e7f8 and 16d31b8 are equally clean on the Armu walk
(Evidence 1), and with capture on the merge's changes are skipped except TRANSFER_DST on the upload buffers and the gpu_wr marks
(read only by the CPU-snapshot paths). Correction (main session, 21:55): the user's "it's the Armu's shadow" answered 0087's question
(which shadow vanishes); it does NOT explain the vertex explosions the user saw at this save in real play on 16d31b8, which the
sandbox did not reproduce on either build. Those are unexplained and belong to the vertex-explosion family (0073 form B: real play
only; sandbox runs differ from real play in HDR swapchain vs SDR, window focus/input, and GPU waits for shots).
The step-2 artifacts are 0073 part A failing in real play (Evidence 2).

## Fix
None on this branch (nothing to bisect or revert).

## Regression check
None: no regression found. The A/B runs are listed in Evidence.
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
None in the code. Scratch scripts (agent scratchpad, not committed): armu_0089.tt, armu2_0089.tt, title_0089.tt, et_sparse2_0089.tt,
scan89.py (temporal-outlier scan), pair89.py (same-shot difference between runs).

## Verify steps
Nothing to verify for 0089: follow 0087 (Armu shadow) and 0073 (step-2 settings in real play).

## History
- 2026-12-16 21:16: new
- 2026-12-16 21:20: filed by the main session from the user's checklist report (step 3)
- 2026-12-16 21:17: status new -> in-progress; branch  -> feature/regress-0089
- 2026-12-16 21:58: A/B 480e7f8 vs 16d31b8 (Evidence): not a regression; Armu glitch = its shadow (0087, user confirmed);
  step-2 real-play artifacts belong to 0073 (part A holds in the sandbox, not in play). New: 0090 (@shot lost), 0091 (frame strip).
- 2026-12-16 21:57: status in-progress -> duplicate
- 2026-12-16 21:55 (main session): not duplicate: the explosions the user saw here are unexplained (sandbox clean on both builds); triaged into the vertex-explosion family, no regression of 16d31b8 found
- 2026-12-17 ~15:00: user: no vertex explosions at the Armu save on dev @ c8c6679 (0073 form B fix, barrier_keeps_pass owed barrier); likely the same cause
- 2026-12-17: Issue review: same symptom and, per the user's check on c8c6679, same cause as 0073 (form B, barrier_keeps_pass owed barrier). Proposed: duplicate of 0073, awaiting the user's yes.
- 2026-12-17 (main session): its sandbox runs were deleted for disk space (F: was filling up); the numbers quoted here are what remains.
