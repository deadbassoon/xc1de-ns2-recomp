---
id: 0116
title: Headless runs: prove DLSS, shots and scripts, then make them the default for picture checks
type: feature
status: in-progress
severity: S3
area: tooling
found_in: dev@3a56b98
branch: feature/gfx-options-check
plan: docs/plans/program-2026-12.md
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
`agent-run.ps1 -Headless` makes no window, so it needs no monitor and does not cover the desktop. Prove that DLSS, `@shot`, scripts and frame traces work in it, then make it the default for picture and smoke runs.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence
- No headless run among the runs kept in work\sandbox before 2026-12-23.
- 2026-12-23: 20 of 23 headless runs (issues 0114, 0115) passed; the 3 failures were the test's setup (a frame trace that wrote every target, an idle
  live session under the watchdog, a time limit shorter than the script). DLSS works (its passes are in the traces and the shots are DLSS output), `@shot` writes
  3840x2160, scripts, live sessions and frame traces work, 60.0 fps with the limiter.
- Found on the way: an idle live session needs `[diag] watchdog_seconds = 0`; a frame trace that also writes its targets takes over 10 s, so
  `[nvn] trace_targets = 1`. One Streamline error per run ("presentCommon() was not observed"): expected without a swapchain, memory over a long run not checked.
- Open: a run with the monitors off, `-Strip`, then the default.
- Not covered by a headless run: swapchain, vsync, automatic HDR, frame generation, OBS capture.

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
n/a (tooling)
## History
- 2026-12-23 10:40: new
- 2026-12-23 10:43: status new -> in-progress; type bug -> feature; area  -> tooling; branch  -> feature/gfx-options-check
