---
id: 0023
title: Reflections warp around a model in front of a reflective surface (SSR)
type: feature
status: triaged
severity: S4
area: gfx
found_in: dev @ 9fbcffa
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
Reported by the user 2026-12-11: when a model stands in front of a reflective surface, the surface's reflections warp around the model. Present on the Switch 2 too (console behaviour), so this is an enhancement request: can it be fixed?

## Repro
1.

## Expected / Actual
- Expected (wish): reflections behind a model stay stable.
- Actual: typical screen-space-reflection artefact: rays that hit the foreground model or leave the screen have no data, and the game smears or stretches what is there.

## Evidence
[xc1de] ssr = console. Matches the console, so not a recomp bug.
Options to evaluate (investigator): a) more SSR ray steps / a thickness test so rays passing behind the model are not treated as hits; b) fade SSR where the ray is occluded and fall back to the environment/cube map; c) a higher-quality SSR shader replacement (largest effort). Each needs the game's SSR shader identified (frame trace F9 at such a spot).

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
Next action: xc1de-investigator, low priority (S4 polish): identify the SSR pass and estimate options a-c.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
1. Same kind of scene: reflections behind a model no longer warp around it (compare with ssr = console via F6).

## History
- 2026-12-11 15:41: new
