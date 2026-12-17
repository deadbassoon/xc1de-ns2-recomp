---
id: 0102
title: Hybrid hardware ray tracing: shadows, then AO (tracking)
type: feature
status: triaged
severity: S4
area: gfx
found_in: dev@16d31b8
branch: feature/raytracing
plan: docs/plans/raytracing.md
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
User request, 2026-12-17: a ray tracing option, as many recomps have. Chosen target: hybrid hardware RT (keep the game's renderer and
art, replace individual lighting passes), off by default, on GPUs with `VK_KHR_ray_query`.

Tracking issue only. The plan is `docs/plans/raytracing.md` on `feature/raytracing`. Each phase gets its own issue and branch when it
starts; the first is phase 0, a go/no-go spike (scene geometry into a BVH, traced over the game's image). Phase 0 needs builds and game
runs, so it starts when the current test runs are done and nobody is playing.

Related: 0046, 0061, 0087 (raster shadow bugs, fixed independently of this), 0023 (SSR warp, may need phase 4).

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
- 2026-12-17 11:39: new
- 2026-12-17 11:40: status new -> triaged; branch  -> feature/raytracing; plan  -> docs/plans/raytracing.md
