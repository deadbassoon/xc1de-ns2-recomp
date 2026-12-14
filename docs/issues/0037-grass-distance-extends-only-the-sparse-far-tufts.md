---
id: 0037
title: Grass distance extends only the sparse far tufts, not the dense grass ring
type: feature
status: in-progress
severity: S4
area: gfx
found_in: dev@3f9ad4b
branch: feature/grass-ring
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
User, 2026-12-13, on dev @ 3f9ad4b (issue 0032 live grass): Console vs x1.5..x4 are visibly different and apply live, but
the extra distance is only the distinct far tufts. The dense ring of grass that unfurls around the player as they walk keeps its
console radius. The user expected the option to widen that ring.

## Repro
1. Daytime Colony 9 / Gaur Plain, grass_distance x1 then x4 (dev panel, unverified options): far tufts reach further; the
   dense ring that grows in as you walk starts at the same distance.
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence
- What 0032 scales (gfx_ns2.cpp section 3, log `grass: ... x4: N grid radius(es), M fade distance(s) raised`): per area 2-5
  grid radii and 5-12 fade distances of the foliage chunk (ma0000: 2/5, ma0101: 4/8, ma0201: 5/12). These drive the sparse tufts.
- 0032 Investigation: some groups switch cell routine when their radius crosses 40 (held at the line on a live change); level
  bias 0 in Colony 9. grass_probe: the grass cell pool's free list had 2 free nodes at x1 and 8..66 after x4 live: the pool
  is sized close to the console ring, which may be what caps the dense ring (unconfirmed).
- User log work/logs/play-1797224786.log: live x1 -> x1.5 -> x2 -> x3 -> x4 on ma0101, warps ma0101 <-> ma0201 at x4, no errors.

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
Next: investigate (xc1de-investigator). Questions: which data or code sets the dense ring's radius (a per-group value
the chunk scan skips, the cell-routine switch at 40, the cell pool's capacity, a per-model LOD/cull distance, or a shader fade);
whether it can be raised without a re-lift (0032's map-slot hooks and chunk hook are available); cost (cells, draw calls) at
x2/x4. Debug keys available: [xc1de] grass_probe, grass_trace (0032).

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-13 21:18: new
- 2026-12-13 21:18: status triaged -> in-progress; branch  -> feature/grass-ring
