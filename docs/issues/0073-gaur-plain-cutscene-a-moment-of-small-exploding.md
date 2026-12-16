---
id: 0073
title: Gaur Plain cutscene: a moment of small exploding vertices and random black texture flickers at the trigger
type: bug
status: in-progress
severity: S2
area: gfx
found_in: dev@75edcb6
branch: feature/cutscene-glitch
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
User, 2026-12-15 ~22:47, installed dev @ 75edcb6 after the 0060/0064 re-lift, playing with `[xc1de] grass_distance = 4`,
`grass_dense_max = 2.5`, `[memory] grass_extra_mb = 96`, `heap_probe = 5`, debug on, OBS Game Capture attached: at a cutscene
trigger on Gaur Plain (ma0301) there is a moment of small vertices "exploding" and random black texture flickers. The user saved
just before the trigger: fixture `cutscene-glitch` (tests/fixtures.tsv; user slot 1 at 22:47, chapter 4 assumed). Session log:
`F:\Games\XB\work\logs\play-1797403508.log` (ma0301, ends 22:49).

## Repro
1. `agent-run.ps1 -Save cutscene-glitch` with the user's settings above (and without the capture), load slot 1, walk straight
   forward ~5 s (the user's direction, 2026-12-15) into the trigger, watch the cutscene start; shots around it.

## Expected / Actual
- Expected:
- Actual:

## Evidence

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
Triage first: split the suspects with A/B runs on the fixture before any code reading.
- 0064 / 0060 (new tonight): `grass_dense_max = 1.5` + `grass_extra_mb = 0`, and `[xc1de] native_grass_draw = 0`. Exploding small
  vertices near grass at a scene cut fit grass instances drawn from a stale or reused stream/list (a cutscene changes the camera
  and may rebuild the grid).
- 0026 (a cutscene crash in the grass list fn f_71006a87e0), 0011 (texture garble), 0046 / 0061 (shadow_scale 4) and the
  upscaler (DLSS on a camera cut) as the other suspects; also whether it shows without OBS.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-15 22:56: new
- 2026-12-15 (main session): user: walk straight forward ~5 s from the save; never seen before tonight (before the 0060/0064
  re-lift); happens every time. Next: xc1de-investigator.
- 2026-12-15 23:00: status new -> triaged
- 2026-12-15 23:00: status triaged -> in-progress; branch  -> feature/cutscene-glitch
