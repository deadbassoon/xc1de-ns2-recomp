---
id: 0060
title: Dense grass draw fn 0x6aa520: host replacement of its per-instance loop
type: feature
status: in-progress
severity: S3
area: fps
found_in: dev@477f590
branch: feature/grass-draw-native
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
From 0057's investigation (feature/grass-pool, issue 0057 Evidence): fn 0x6aa520, the dense grass group's per-frame draw,
computes sinf/cosf/sqrt per visible instance on the frame builder (guest-83): ~1.0 ms/frame at the console radius 50, 2.3 ms at 75
(today's x1.5), 5.0 ms at 100 (run 20261214-121254), ~45 % of the game thread at radius 100. A host (native) version of the inner
loop would cut the frame builder at every grass setting and is what makes a ring past 1.5x (0057/0056) affordable.

## Repro
1.

## Expected / Actual
- Expected: the loop 3-5x faster natively, bit-exact (or within a stated float tolerance) with the lifted version.
- Actual: lifted code, ~1 ms at x1.

## Evidence
0057's issue file on feature/grass-pool (Evidence, the cost table). **Reconcile first**: issue 0054 (frame builder survey, merged)
found no lifted function above 1.6 % / 0.14 ms of guest-83 in perf_rotate (film-0027). Either fn 0x6aa520's cost depends on the
scene (grass on screen) or it is spread over callees/inlined helpers the survey counted apart; settle it with the sampler before
writing code.

## Root cause
Not a defect: lifted code cost (0057).

## Fix
xc1de-feature: (1) reconcile the cost with 0054 (sampler, Colony 9 field with grass in view, x1 and x1.5). (2) Read fn 0x6aa520's
lifted code; write a native replacement of the inner loop (entry hook as other features do), same float order where it matters
(sinf/cosf via the same library calls the lifted code uses, or a measured tolerance). (3) An A/B harness behind a debug key: run
both on the same input each frame for N frames and compare the output instance stream byte for byte (or within tolerance); 0
differences over a walk + turn in Colony 9 at x1 and x1.5. (4) Behind `[xc1de] native_grass_draw`, default on only after (3) passes
and a shot pair matches.

## Regression check
The A/B compare (fails if the replacement is altered, passes as shipped); before/after ms of the function at x1 and x1.5.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-14 22:10: new
- 2026-12-14 (main session): filed from 0057's findings; next: fix (xc1de-feature on Fable, tonight's grant), reconcile with 0054 first.
- 2026-12-14 22:10: status new -> triaged
- 2026-12-14 22:10: status triaged -> in-progress; branch  -> feature/grass-draw-native
