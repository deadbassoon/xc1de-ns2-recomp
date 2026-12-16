---
id: 0079
title: Lift at -O3 (and other codegen flags): measure the frame builder and workers against -O2 (0014 item 2)
type: chore
status: in-progress
severity: S3
area: fps
found_in: dev@75edcb6
branch: feature/lift-o3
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
Split from 0014 ("Plan Next" item 2, `docs/plans/xc1de-perf.md` "Resume here" and line ~148). The lifted game code is compiled at
`-O2 -mcpu=<build machine>` (`tools/setup/xc1de_setup.py` `zig_opt()`, `build_cpu()`; `XC1DE_ZIG_OPT` overrides). `-O3` was never
measured. The frame builder chain bounds the frame in normal unpinned play (0051 Gate G0: builder leads the render thread by
+1.6..2.8 ms) and is ~77 % lifted code (0054); the workers' pass C (0077, `docs/re/frame-jobs.md`) is lifted code too.
Investigate (xc1de-investigator, measurement only, no change to the setup's default):
1. Build a test exe with `-O3` (same cpu) into `F:\Games\XB\work\measure\o3\` the way 0060/0064 built test exes
   (`F:\Games\XB\work\measure\grass-pool\build.py`: compile the lifted c_*.cpp + relink; ~3 min on 22 jobs), run with
   `agent-run -Exe`. Same for any other cheap flag worth one try (e.g. `-fno-semantic-interposition`, `-mllvm -inline-threshold`):
   at most two variants beyond O3. Record exe size per variant.
2. Measure against the installed `-O2` exe with the same DLL (dev build), interleaved A B A B, `tests/tt/perf_rotate.tt`
   `-Save film-0027`, `xc1de.fps=120`, `-DebugMode -Set debug.enabled=1,xc1de.main_probe=600`, sampler `prof.sample_hz=500`:
   builder (guest-83) busy ms/frame, main's render gap and `wait@9b4ad8`, worker busy ms, top lifted functions' self ms.
   Also once on the `gaur-plain` fixture.
3. Verdict: keep O2, or propose switching `zig_opt()` (that change would be a feature issue + the user's re-lift).
Note: native_blend (0075) may land meanwhile; measure with it off (default) so the comparison is about codegen only.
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
- 2026-12-16 02:26: new
- 2026-12-16 02:26: status new -> triaged
- 2026-12-16 02:26: status triaged -> in-progress; branch  -> feature/lift-o3
