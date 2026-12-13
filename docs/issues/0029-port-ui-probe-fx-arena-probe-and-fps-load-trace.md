---
id: 0029
title: Port ui_probe, fx_arena_probe and fps_load_trace onto the reviewed feature code
type: chore
status: new
severity: S4
area: tooling
found_in: dev@9c39afc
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
Found in issue 0028 leg 6 (the integration branch `next`). Three debug-mode probes that dev has were not carried onto `next`,
because the code they live in was redesigned by the PR reviews and dev's hunks no longer fit:
- `[xc1de] ui_probe` (dev's `xc1de/src/features/ui_lerp.cpp`, namespace `ui_probe`: UI update / draw and ring-index rates, its summary
  thread and counters). `next`'s ui_lerp is E4's reviewed version (`ui_lerp_state.h`, armed only above 60 fps); F10 A/B is carried.
- `[xc1de] fx_arena_probe` (dev's `fx_arena.cpp` `probe_frame`: arena use per second). `next` has E9's fixed-pool design.
- `[xc1de] fps_load_trace` / `XC1DE_LOAD_TRACE` (dev's `framerate.cpp`: every loader init / destruction, backtraces, arming at 60 fps).
  `next` has E2's guard with the review's unmap-epoch fix.
Their keys were taken out of `kDebugKeys` and `config/key-docs.tsv` on `next` (nothing reads them). Port each onto `next`'s code
(debug mode only, listed in kDebugKeys), using dev's version (tag `dev-pre-0028` once made) as the reference.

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
- 2026-12-13 04:10: new
