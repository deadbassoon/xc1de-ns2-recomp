---
id: 0116
title: Headless runs: prove DLSS, shots and scripts, then make them the default for picture checks
type: feature
status: verifying
severity: S3
area: tooling
found_in: dev@3a56b98
branch: feature/headless-default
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
1. Before: `agent-run.ps1 -Headless -Strip 4` left no `strip\` folder.

## Expected / Actual
- Expected: smoke, picture and accuracy runs need no window and no monitor, with every picture tool working.
- Actual (before): a window on the desktop by default; the frame strip silently recorded nothing without one.

## Evidence
- No headless run among the runs kept in work\sandbox before 2026-12-23.
- 2026-12-23: 20 of 23 headless runs (issues 0114, 0115) passed; the 3 failures were the test's setup (a frame trace that wrote every target, an idle
  live session under the watchdog, a time limit shorter than the script). DLSS works (its passes are in the traces and the shots are DLSS output), `@shot` writes
  3840x2160, scripts, live sessions and frame traces work, 60.0 fps with the limiter.
- Found on the way: an idle live session needs `[diag] watchdog_seconds = 0`; a frame trace that also writes its targets takes over 10 s, so
  `[nvn] trace_targets = 1`. One Streamline error per run ("presentCommon() was not observed"): expected without a swapchain, memory over a long run not checked.
- The frame strip recorded nothing without a window (run dev 20261223-124800); fixed here.
- With a window the Streamline error is gone (0 errors, run 20261223-125340): it belongs to headless runs only.
- Open: a run with the monitors really off. Nothing in a headless run asks for a display (no window, surface or swapchain), so no difference is expected.
- Not covered by a headless run: swapchain, vsync, automatic HDR, frame generation, OBS capture.

## Root cause
`runtime/src/gfx/vk_renderer.cpp`, end of frame: the strip was recorded in the `else if (!headless)` branch.

## Fix
- The strip records in both modes; only the steps that hand the image to the screen stay windowed.
- `agent-run.ps1`: no window unless `-Window`, `-Windowed`, `-Hdr` or a script with a `# needs: window` line (the perf and overlay scripts); printed, and `display` in
  summary.json. `-Headless` still works and refuses the first three.

## Regression check
Same build, `-Strip 4`, 75 s: without a window PASS, 1036 strip frames (20261223-125214; before the fix none, 20261223-124800); with `-Window` PASS, 1049 strip frames (20261223-125340). Both flag
the same one-frame changes (447 and 419 pixels).

## Diagnostics added
None.

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
n/a (tooling)

## History
- 2026-12-23 10:40: new
- 2026-12-23 10:43: status new -> in-progress; type bug -> feature; area  -> tooling; branch  -> feature/gfx-options-check
- 2026-12-23 13:01: status in-progress -> verifying
