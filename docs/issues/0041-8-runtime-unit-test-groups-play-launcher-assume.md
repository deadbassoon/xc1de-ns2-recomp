---
id: 0041
title: 8 runtime unit-test groups (play_*, launcher_*) assume the MPR game vocabulary, not fefw
type: chore
status: new
severity: S4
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
Found by issue 0040. Eight ctest groups (play_config, play_engine, play_pad, play_pad_live, play_ui, launcher_bindings_edit, launcher_tweaks, launcher_pad_capture) assert the MPR game's vocabulary (act names fire/missile/jump, [tweaks], 26 key rows, SOUTH = Switch A by default). The runtime registers fefw as the test game (NXRT_TEST_GAME, games/fefw), which has other names, so ~100 checks fail (play_config alone: 39 cases). They are listed in tools/ci/known-unit-failures.txt. Fix: rewrite the expectations against the fefw vocabulary (or a test-only vocabulary), or register a test vocabulary in the tests. launcher_pad_capture also fails because a real controller is attached on this machine (opened before the virtual pad). Upstream-owned tests: a rewrite diverges from upstream.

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
- 2026-12-14 00:18: new
