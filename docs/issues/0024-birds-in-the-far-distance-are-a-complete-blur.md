---
id: 0024
title: Birds in the far distance are a complete blur
type: bug
status: in-progress
severity: S3
area: gfx
found_in: dev @ 9fbcffa
branch: feature/far-birds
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
Reported by the user 2026-12-11: birds in the far, far distance are basically a complete blur.

## Repro
1.

## Expected / Actual
- Expected: distant birds are small but readable silhouettes, as on the Switch 2.
- Actual: smeared blur.

## Evidence
User settings at report (F:\Games\XB\nxrt.ini): 120 fps, DLSS preset K, sharpness 0.65, render_quality native, draw_distance 4, grass_distance 4, ssr console, post_aa console.
Hypotheses: 1) DLSS (temporal) with missing or wrong motion vectors for small fast objects (birds may be particles/instanced billboards without velocity) -> ghosting; try upscaler off / FSR via F6. 2) Drawn into a reduced-resolution transparency buffer (transparency_res); try full. 3) Game-side LOD/impostor at distance (compare with console footage, polish tier 4b).

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
Next action: xc1de-investigator together with or after the distant-flicker issue (same A/B method, temporal upscaler is a shared suspect).

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
1. Distant birds visible as small silhouettes, no smear.

## History
- 2026-12-11 15:41: new
- 2026-12-14 01:27: status triaged -> in-progress; branch  -> feature/far-birds
