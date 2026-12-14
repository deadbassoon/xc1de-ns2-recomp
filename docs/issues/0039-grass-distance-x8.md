---
id: 0039
title: Grass distance x8
type: feature
status: in-progress
severity: S4
area: gfx
found_in: dev@ec43153
branch: feature/grass-x8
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
User, 2026-12-13: after 0032/0037 (grass distance live, dense ring), is x8 feasible? Today the option offers up to x4;
radii cap at kGrassGridMax (300) and material ends at max(end, 300) in gfx_ns2.cpp section 3.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
Next: fix (xc1de-feature), feasibility first. Find what x8 hits: the grid/material caps (why 300), the grass cell pool
(grass_probe: free nodes 2 at x1, 8..66 at x4 live), the effect arena (issue 0026 rule: raises wait for enlarged()), the
radius-40 cell switch, GPU and CPU cost. Measure x4 vs x8 with tests/tt/perf_rotate_grass.tt (and, once 0038 has a Tephra Cave
fixture, there too). If x8 is safe: add it (F1/dev panel value list, keys docs, launcher if listed) with the caps raised only as
far as needed; if not, write down what limits it and stop. Coordinate: 0038 investigates Tephra Cave stalls in parallel; do not
investigate those here.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-13 23:48: new
- 2026-12-13 23:49: status triaged -> in-progress; branch  -> feature/grass-x8
