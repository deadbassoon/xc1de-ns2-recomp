---
id: 0091
title: Frame strip without GPU waits: deferred, downscaled readback of every Nth frame to catch one-frame vertex explosions
type: feature
status: in-progress
severity: S3
area: tooling
found_in: dev@16d31b8
branch: feature/frame-strip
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
From 0089 (coordinator request): vertex explosions and black-grass flicker are often one-frame events; `@shot` catches only the frames it
asks for, and each one waits for the GPU (vk_renderer.cpp:1013-1020, a `vkWaitForFences` on the frame's slot right after its submit)
and writes a 4K PNG (~10-20 MB). Note: the captured frame itself is recorded and submitted before that wait, so its content is made
with the normal render-thread lag; the wait perturbs the frames after it (with shots 40 frames apart the next shot sees a steady state).
Proposal: a `[shot] strip = N` debug key: every Nth presented frame is blitted (vkCmdBlitImage) to a small readback image (e.g. 480x270)
in the present command buffer, and read back when that slot's fence is waited anyway at its next reuse (frames_in_flight later): no extra
wait, ~0.5 MB a frame, written as one raw strip file per run. A script (the temporal-outlier scan of 0089: pixels that differ by > 50 from
both neighbours while the neighbours agree) flags the frames to look at, and `@shot` is kept for full-size evidence.
This would let the agent runs cover every frame of the Event Theater close-up or the Armu walk instead of 1 in 10 / 1 in 40.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
Implemented (commit 5385039, UNTESTED IN GAME: the user's game was running when the proof runs were due, so none was started):
- `RT/src/gfx/vk_renderer.cpp`: `[shot] strip = N`: in `end_frame`, every Nth presented frame is blitted (vkCmdBlitImage2, linear) to a per-slot
  1/8-size RGBA8 image and copied to a per-slot readback buffer in the present command buffer; `begin_frame` reads it after the fence wait it
  does anyway (slot reuse) and appends a record (`XSTP`, u64 frame, u32 w, u32 h, RGBA8) to `<[shot] strip_dir>/strip.raw`; the rest is flushed
  at renderer teardown. Frames that carry an `@shot` capture are not stripped (they have their own copy). SDR and HDR swapchains both blit (HDR is clipped / PQ-coded: enough to see a glitch).
- `tools/dev/strip_scan.py` (`--selftest` passes): flags a frame whose pixels differ by > 50 from both neighbours while the neighbours agree; saves the triplet as a PNG.
- `tools/dev/agent-run.ps1 -Strip N` (sets the keys and debug mode, scans, result in `summary.json` "strip"), `-Hdr`, and a new `output` block in summary.json (the runtime's HDR / swapchain lines).
- `tests/tt/event_theater_0091_strip.tt`: the 0073 close-up with 4200 frames and no shots.
- HDR in the sandbox, cause: not the ini (reference.ini has `[hdr] mode = auto`, controls.ini is copied) but the display. The borderless window opens on the
  primary display: sandbox runs of 2026-12-16 21:xx logged `window 1920x1080 (borderless, auto display)`, `display \\.\DISPLAY5: hdr off ... surface offers HDR10 no, scRGB no`
  (a SudoMaker virtual display; the physical 4K monitor DISPLAY2 was off), so `scene SDR`; the user's play log has DISPLAY2 hdr on, 3840x2160, `scene HDR`.
  So `-UserIni` cannot help; only the physical HDR monitor being on and primary does. `-Hdr` sets `[hdr] mode = auto` and adds a `why` line when the run came out SDR. Default unchanged.

## Proof still to run (when the machine is free, no user game)
1. Build 480e7f8 + this patch (`git worktree add --detach ..\strip-480 480e7f8`, `git apply` the vk_renderer / config / keys diff, build; a worktree `.claude\worktrees\strip-480` was created for it and
   its build stopped when the user's game started: remove it with `git worktree remove` after use).
2. `agent-run.ps1 -Build <strip-480>\build\rt -Topic strip480 -Save film-0027 -Script tests\tt\event_theater_0091_strip.tt -Seconds 300 -Strip 1 -DebugMode -UserIni -Set hdr.mode=off,nvn.mirror_capture=0,nvn.present_ahead=0,nvn.mirror_gfx_storage_writeback=1`: must flag frames near close-up frame ~1520-1600 (q038/q040 of run 214646). Then the same on this branch's DLL (16d31b8 side, clean): must flag none beyond the cuts.
3. Strip at 1 stores 0.5 MB x ~12000 frames = 6 GB over 100 s of 120 fps: use `-Strip 2` or keep scenes short; check the cost of the `vkCmdBlitImage` at 4K in the hitch line.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
`[shot] strip`, `[shot] strip_dir` (debug keys, kept: documented in DIAGNOSTICS.md and keys.tsv), `tools/dev/strip_scan.py`.
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-16 22:10: implemented, check.ps1 ok, strip_scan selftest ok; no game run (user's game running); proof runs listed under Fix
- 2026-12-16 21:56: new
- 2026-12-16 21:58: status new -> in-progress; branch  -> feature/frame-strip
