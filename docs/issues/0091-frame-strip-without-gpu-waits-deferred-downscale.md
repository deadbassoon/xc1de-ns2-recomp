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

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-16 21:56: new
- 2026-12-16 21:58: status new -> in-progress; branch  -> feature/frame-strip
