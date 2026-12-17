---
id: 0103
title: Unit test gfx_scene is flaky: capture_scene fails in random subtests
type: bug
status: new
severity: S4
area: tooling
found_in: dev@16d31b8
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
Found by issue 0073 (vertex-form-b, 2026-12-17): `tools\ci\unit-tests.ps1` 170/171, `gfx_scene` failed (`overlay_shows_through_the_key_and_changes_the_picture`, test_gfx_scene.cpp:164 `capture_scene` required). A direct rerun (`nxrt_gfx_tests.exe gfx_scene` from build\release) failed 3 other subtests (`environment_switches_force_headless_and_capture` w/h 0, `headless_screenshot_matches_the_reference` :75 capture_scene). Different subtests each time: flaky, not a code change (0073 touched only nvn_replay, which this synthetic SDL/Vulkan scene does not use). The machine was otherwise idle (no game running). Not in known-unit-failures.txt.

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
- 2026-12-17 12:42: new
- 2026-12-17: Issue review: agent-run / tt hardening bundle. The 2026-12-16 handoff also saw gfx_pacing flake (OBS sharing the GPU); fold into this one.
