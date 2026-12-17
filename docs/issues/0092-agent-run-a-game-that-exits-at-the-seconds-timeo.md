---
id: 0092
title: agent-run: a game that exits at the -Seconds timeout makes Kill() throw, no summary.json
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
Found 2026-12-17 by the issue 0073 agent (vertex-form-b). Run F:\Games\XB\work\sandbox\vertex-form-b\runs\20261217-095526
(`-Seconds 250`, a script that ended at ~249 s with `nvn.mirror_capture=0`, ~74 fps): `WaitForExit(250000)` timed out, the game exited by
itself at about the same moment, and `$p.Kill()` (tools/dev/agent-run.ps1:298) threw "Access is denied" (Win32Exception on an exiting
process). agent-run stopped there: no strip scan, no summary.json, no verdict line; the game was gone (log complete, `SCENE end` at 248.8 s).
Fix: wrap the Kill in try/catch (if `$p.HasExited` afterwards, treat it as a normal exit) and carry on to the summary.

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
- 2026-12-17 10:00: new
- 2026-12-17: Issue review: agent-run / tt hardening bundle (0062, 0090, 0103).
