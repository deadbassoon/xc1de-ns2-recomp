---
id: 0118
title: Transparent effects at full resolution lose the haze in the top left quarter
type: feature
status: triaged
severity: S4
area: gfx
found_in: dev@3a56b98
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
Transparent effects (haze, smoke, spray) are drawn at half the render width and height. The old option for full resolution changed nothing visible and was removed (issue 0115). The setting that does change their size, `trans_red_sclX` / `trans_red_sclY` = 1.0, works live but leaves the haze out of the top left quarter of the picture. Find out why, then bring the option back.

## Repro
1. `agent-run.ps1 -Headless -Save gaur-plain -Script tests\tt\live_slot1.tt -Set "xc1de.lib_nx=trans_red_sclX=1.0 | trans_red_sclY=1.0,..."`; compare the cliff left of the middle with a run at 0.5.

## Expected / Actual
- Expected: the same haze, with finer edges.
- Actual: no haze in the top left quarter, with a vertical seam in the middle of the screen.

## Evidence
- [measured, 0115, runs 20261223-113717 and 20261223-114246] at 1.0 the effects' targets go from 640x360 to 1280x720 (about 100 draws move over), set live or from the start, with TransReduction on (live and from the start) or off (live); the missing quarter is there in all three.
- [guess] something still works in the 640x360 rectangle (a quarter of 1280x720), such as a depth copy or a viewport; it can be the game's own limit or our replay.
- RE: docs/re/render-settings.md.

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
- 2026-12-23 11:51: new
