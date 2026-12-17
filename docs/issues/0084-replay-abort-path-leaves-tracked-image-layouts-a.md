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
