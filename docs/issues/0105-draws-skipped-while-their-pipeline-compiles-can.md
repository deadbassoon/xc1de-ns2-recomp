---
id: 0105
title: Draws skipped while their pipeline compiles can lose a one-shot bake (xc3 pipe_skip)
type: bug
status: in-progress
severity: S3
area: gfx
found_in: dev@3fb1287
branch: feature/pipe-defer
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
With `[nvn] gpl_async` (default on), a draw whose pipeline is to be linked from shader parts still compiling on the background
threads is skipped and the next draw asks again (nvn_pipeline.cpp ~1418, `if (pending && !later) return VK_NULL_HANDLE`). For a
target drawn every frame that is one missing frame; for a one-shot bake (a render-to-texture drawn once: a portrait, a map tile, a
baked LUT) the result is lost until the game draws it again, which may be never. XC3 NS2 fixed this as `[nvn] pipe_skip`
(MorpheusCode117/xc3-ns2-recomp 3363b3e): a skip only when every target of the pass was drawn in the last 2 frames or is a main
target; anything else compiles at the draw. Found while evaluating 0099.

## Repro
1. Not seen as a picture yet. The counter: `nvn.gpl: libraries ahead: ... draws deferred N for M parts` in a play log.

## Expected / Actual
- Expected:
- Actual:

## Evidence
- [measured] the user's last 12 play logs (F:\Games\XB\work\logs): 0 deferred draws in 10, **24 for 22 parts** (play-1797578681)
  and **48 for 23** (play-1797573820), 1-2 draws at a time from 150 s to 66 min into the session. Warm-cache sandbox runs: 0.
- [unknown] which targets those draws had. Next: a debug probe (`[nvn] defer_log`) naming each deferred draw's targets and how many
  frames ago each was last drawn, then a cold-cache sandbox run (`nvn.pipeline_keys`/`pipeline_cache` pointed at new files) to see
  whether any deferred draw goes to a target that is not redrawn (a bake). Port pipe_skip only if one does.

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
- 2026-12-18 00:18: new
