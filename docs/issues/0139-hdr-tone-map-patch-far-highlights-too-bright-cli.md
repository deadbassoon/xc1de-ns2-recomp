---
id: 0139
title: HDR tone-map patch: far highlights too bright, clipped lights lose their colour, noise above white
type: feature
status: new
severity: S4
area: gfx
found_in: dev@7dcdf92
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
Three flaws of the patched tone map (`extras/hdr_tonemap_scene.cpp`) and the output noise, found in 0136 (Evidence 7, rows 4 to 6 of its table). Game HDR only.

## Repro
1.

## Expected / Actual
- Expected: far highlights as bright as near ones of the same light; coloured lights keep their colour above white; no steps above paper white.
- Actual: see Evidence.

## Evidence
- [read in code, size computed] The curve comes from the first (near) grading volume for every pixel; far pixels are graded with the second. Far highlights 15 to 20 % too bright from scene value 1.5 up; about 1 % in the scene looked at.
- [read in code, computed] The colour is taken after the clip at 1: a light of (4, 1.5, 0.3) comes out yellow (1, 1, 0.27) instead of orange (1, 0.38, 0.04).
- [read in code] `deband` adds noise of one 8-bit code and none above paper white (`gen_extras_shaders.py`).

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
1. Take the curve from both volumes with the shader's own distance weight (3 more volume samples a pixel).
2. Grade highlights at their own colour ratio. This changes the look: the user decides, side by side.
3. Noise of one step of the 10-bit output after the encode, also above white.

## Regression check
None yet: a fixture with strong coloured lights and far highlights is needed.
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-24 21:09: new
