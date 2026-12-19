---
id: 0111
title: Texture-upload frames: 55-72 MB in one frame costs the render thread 14-21 ms (Gaur Plain cut at 143 s, area entries)
type: bug
status: in-progress
severity: S3
area: fps
found_in: dev@eb9897d
branch: feature/upload-burst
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
From the 0106 survey (ranked item 5) and the 0110 investigation. Some frames carry a burst of texture uploads that the render thread
does inline: 61 MB of texture uploads (14 ms) plus 44 MB of pool mirror in the Gaur Plain cutscene's cut frame at 143.35 s (0106 run R6;
the frame is 22-28 ms in every run, at grass distance 1 too, so it is not grass: 0110 runs R7 / R8), and 72 MB / 18 ms at area entry
(0106 runs R1 / R3). ~4.4 GB/s suggests the cost is a plain copy, not untiling. Existing knobs: `[nvn] tex_preupload_kb` 4096,
`tex_preupload_max` 12.
Next (investigate): what the render thread does with those bytes (copy into staging, untile/swizzle, format conversion, a GPU wait),
whether the data is ready earlier (the guest writes it frames before it is used?) so it could be staged off-thread or spread, and what
the pool mirror's 44 MB are. Evidence: `F:\Games\XB\work\sandbox\perf-round2\runs` (0106 R1, R3, R6), `...\cut-stall\runs` (0110 R7, R8),
profiles `F:\Games\XB\work\prof\r2-*`, `c110-*`. Repro script: `tests/tt/cutscene_perf.tt` on the cutscene-glitch fixture.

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
- 2026-12-18 18:06: new
- 2026-12-18 18:06: status new -> triaged
- 2026-12-18 18:27: status triaged -> in-progress; branch  -> feature/upload-burst
