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

### Step 1: reconciled with 0054 (xc1de-feature, 2026-12-14 night; existing profiles, no new run)
Inclusive samples of `f_71006aa520` on guest-83 per window, from the folded sampler profiles both issues used:

| profile | scene | window | fn 0x6aa520 incl. / all samples | ms per frame |
|---|---|---|---|---|
| 0054 `frame-builder-survey\a120.folded` (perf_rotate.tt, film-0027 slot 1: commercial district at night, x1) | town, little grass | t160 | 34 / 4970 (0.7 %) | 0.06 |
| 0037 `grass-ring-2\runs\20261214-121652` (walk_grass.tt, slot 2: grass field by day, x1, radius 50) | grass field | walk | 1221 / 10990 (11.1 %; 26 % of busy 4745) | 1.0 |
| 0037 `...-124757` (same, x8 d=1.5, radius 75) | grass field | walk | 2770 / 11170 (24.8 %; 41 % of busy 6777) | 2.1-2.3 |

Both are right: **the cost follows the grass in view**. 0054's survey scene has almost none (the function is 0.06 ms there, under its
1.6 % line); in a grass field the one function is a quarter of the frame builder at x1 and two fifths at x1.5. Nothing is spread over
callees: of the 2272 inclusive samples of run 121652 (all windows) 1880 are the function's own lifted code, 340 `host_import`
(sinf / cosf / sqrtf), 51 `f_7100675bb0`. So a replacement is worth it where grass is on screen and does nothing for perf_rotate.

Two facts the brief did not have [read in code]:
- fn 0x6aa520 is reached by direct calls only (`bl` at 0x6a0170 and a tail `b` at 0x6a04ac, both in fn 0x6a00c0, itself direct from
  0x69f75c): `fn_register` cannot wrap it. It needs **`entryhook 71006aa520` in `xc1de/sites/sites-main.txt` and a re-lift of main**
  (Set up, once), as 0037's chunk decompressors did. On an exe without the site the hook never fires and the lifted code runs.
- It is 2088 instructions: four loops (list x4 or list x5, each with the list unsplit or split over 32 buckets when bit 2 of
  u16 [x1+0x22] is set), seven inlined copies of the per-instance body. The whole function is replaced, not one loop.
Test exe for this branch: the install's lift with the one hook line added to `c_001a.cpp`, compiled and linked with setup's flags
(`F:\Games\XB\work\measure\grass-draw\build.py` -> `xc1de_boot.exe` there; run with `agent-run.ps1 -Exe`).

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
