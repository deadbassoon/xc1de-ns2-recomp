---
id: 0129
title: HDR when streaming to a virtual display: the graphics driver lists no HDR format
type: feature
status: triaged
severity: S4
area: gfx
found_in: dev@7dcdf92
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
NVIDIA's Vulkan driver lists no HDR format for a window on a virtual display, although Windows has HDR on for it, and accepts an HDR10 picture when asked for one.
Our automatic HDR goes by the list, so a player who streams to a handheld through Apollo's virtual display probably gets SDR. `[hdr] assume_offered` (0127, off by default,
made for test runs) asks anyway and goes back to SDR when refused. Decide whether it becomes the default, a player setting, or stays a test switch.

## Repro
1. Stream to an HDR client through Apollo with its virtual display, HDR on in Windows for that display, the game's HDR on automatic; read `wanted output` in the log.

## Expected / Actual
- Expected: HDR10 on a virtual display that has HDR on.
- Actual: SDR in our own virtual-display runs. **Not tried on a real stream.**

## Evidence
- Without the switch: run virtual-display 20261224-094440, SDR, no HDR format listed. With it: 20261224-094907 and -095256, HDR10 swapchain on the virtual display.
- Nobody has looked at that HDR picture yet, and the way back to SDR when a driver refuses is written but was never taken.
- The virtual display reports a peak of 3806 nits (the user's screen: 1015): the client's real peak has to come from somewhere, `[hdr] peak_nits` for now.

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
1. The user streams once with the default and once with `[hdr] assume_offered = 1`, and says what the handheld shows.
2. If it helps: on by default when Windows says HDR is on for the monitor. Needs a run on AMD or Intel, or a guard for NVIDIA only.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
1. Stream to the handheld with HDR on: the log says `wanted output hdr10` and bright areas are brighter than white text.

## History
- 2026-12-24 10:18: new
- 2026-12-24 10:23: status new -> triaged
