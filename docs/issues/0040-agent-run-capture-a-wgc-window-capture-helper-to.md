---
id: 0040
title: agent-run -Capture: a WGC window-capture helper to reproduce capture-induced present stalls
type: chore
status: new
severity: S3
area: tooling
found_in: dev@ec43153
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
Issue 0038 showed that a Windows.Graphics.Capture (WGC) window capture of the game window (GSM's OBS, 3840x2160 at 30 fps,
replay buffer) makes the compositor hold our swapchain images for 50-75 ms at a time (200-300 frames over 2x the median
per 90 s on the title screen, 1% low ~25-37). Today that only reproduces when the user's GSM/OBS happens to be running, so
the 0038 regression check (`[gfx] present_decouple` off vs on) is manual and nothing gives a clean, repeatable condition.
Wanted: a tiny helper in tools/dev (WGC on the game window by its HWND / title, 30 fps frame pool with a copy per frame like
OBS, no encode or an optional cheap one), started and stopped by `agent-run.ps1 -Capture` around the run, and recorded in
`summary.json` (`capture: wgc`). Also an agent-run guard that notes in `summary.json` when an external OBS/GSM capture is
attached (obs64 running), so perf numbers taken under a capture are labelled as such.

## Repro
1. Without the helper: start GSM (it starts OBS with a Window Capture of the XC1 DE window), then
   `agent-run.ps1 -Seconds 110`: hitch lines of the 15-105 s windows show 200+ frames over 2x the median.

## Expected / Actual
- Expected: `agent-run.ps1 -Seconds 110 -Capture` reproduces the 0038 stall pattern without any user software.
- Actual: no such switch; the reproduction depends on the user's OBS.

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
- 2026-12-14 00:27: new
