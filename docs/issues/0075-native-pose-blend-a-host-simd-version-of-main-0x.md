---
id: 0075
title: Native pose blend: a host SIMD version of main+0x19e20 (0047 item 9, 4-core track)
type: feature
status: in-progress
severity: S3
area: fps
found_in: dev@75edcb6
branch: feature/pose-blend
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
0047 ranked item 9: the pose blend `f_7100019e20` (main+0x19e20, called under `f_7100019b80`; two bone arrays blended per bone:
quaternion -> matrix, matrix products, slerp; imports `sinf` id 46 x9, `acosf` id 49 x3; reads main+0xa07490 = (0,0,0,1)) is still
~1.4 ms of worker time a frame at 120 fps after the helper-header fix of 2026-12-09 (5.3 -> 0.74 us a bone; history in
`docs/plans/xc1de-perf.md` "The blend bench", `docs/plans/upstream-realign.md` B2). No chain gain on 6+ free cores, but on the
4-core track (stand-in `sched.host_cpus=ff000`, 0054) the workers are short and this is the largest single lifted function.
A native SSE/AVX2 version registered over the lifted one (as 0060 did for the grass draw `0x6aa520`, `xc1de/src/features/`)
could take it to ~0.1-0.2 us a bone.
Steps:
1. Investigate (RE, no code on dev paths): re-measure its share now (sampler `prof.sample_hz=500` on `perf_rotate.tt` and on the
   `gaur-plain` fixture, unpinned and `ff000`); read the ARM code / lift and write down the exact semantics (inputs, outputs,
   struct layouts, the edge cases: equal / opposite / nearly equal quaternions, t = 0 / 1, NaN, the floor) in a `docs/re/` page
   (animation) + `xc1de/re/symbols.tsv` names. Decide whether bit-exact output is achievable (sinf/acosf come from imports: the
   native version must call the same host functions or prove its tolerance is invisible).
2. Implement behind `[xc1de] native_blend` (default 0) with a no-game bench/equivalence unit test (random poses incl. the edge
   cases, every output byte compared against the lifted function, as the 2026-12-09 bench did) and a debug key that runs both in
   game and counts mismatches (`[xc1de] native_blend_check`).
Out of bounds: the job system, other animation functions. Precedent for a host replacement: 0060 (`grass_draw` feature, its
rules test `xc1de/tests/grass_draw_rules_test.cpp`).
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
- 2026-12-15 23:46: new
- 2026-12-15 23:46: status new -> triaged
- 2026-12-15 23:46: status triaged -> in-progress; branch  -> feature/pose-blend
