---
id: 0084
title: Replay abort path leaves tracked image layouts ahead of the GPU
type: bug
status: new
severity: S4
area: gfx
found_in: dev@75edcb6
branch:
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
When a replay submission is dropped after its recording ran (a throw late in `record(f)` on the front, a record that throws on nvn-vk in
`[nvn] replay_backend = thread`, synced or async end), its commands never reach the GPU, but the front's per-texture layout tracking
already counts the dropped transitions. The next submissions transition from the wrong layout: the validation layer reports
`VUID-vkCmdBeginRendering-pRenderingInfo-09592` / `VUID-vkCmdDraw-None-09600` (30x each per drop in 0083's run `093209`). `replay_abort_submit`
(`nvn_replay.cpp`) resets pass, bound, occlusion and per-submission state, not layouts. Needs a throw (bad_alloc; tests: `[nvn] test_throw_every`);
the game ran on. Found under issue 0083 (Regression check 11).

## Repro
1. Thread mode, async end (dev after 0083): perf_rotate `-DebugMode -Set xc1de.fps=120,nvn.replay_backend=thread,gfx.validation=1,nvn.test_throw_every=997`,
   300 s: one burst of the two VUIDs after each `a record threw on nvn-vk` line.
1.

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
- 2026-12-16 10:01: new
- 2026-12-17: Issue review: tail of the MT replay group (0051); only matters in thread mode and after a throw.
- 2026-12-18 01:20 (main session, read only): design for whoever takes it.
  - Every tracked layout change goes through `move_layout` (nvn_gpu_texture.cpp:998, `g.layout = to`) on the front, at record time.
    **Synced end** (nvn_gpu.cpp ~1095, the `catch` around `record(f)`): a per-submission journal fixes it. `move_layout` appends
    (TexGpu*, VkImage, old layout) on a TexGpu's first change in the submission (a flag per TexGpu stamped with the submission serial);
    `replay_begin_submit` clears it; the catch restores each entry whose `g.img.image` is still the journaled image (a rescale or
    remake mid-submission set its own layout). Lifetime: TexGpu objects are retired by serial (defer_destroy), not freed during a
    recording, so the pointers hold until the restore; check that before relying on it.
  - **Async end** (thread mode, `g_async_fault`, nvn_gpu.cpp ~1035): the fault is seen when the front starts a later submission, so the
    submissions recorded in between already contain barriers from the dropped layouts; no restore can fix those. Options: (a) keep the
    journals of the submissions still in flight and, on a fault, set every journaled texture's tracked layout to UNDEFINED (a barrier
    from UNDEFINED is always valid; the content is lost, on a path where a submission was already lost), or (b) make the back end's
    record not throw (catch per record and skip only that command). (b) also keeps the content.
  - Not done tonight: S4, reached only through a throw (bad_alloc; `[nvn] test_throw_every` in tests).
