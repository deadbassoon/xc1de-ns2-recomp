---
id: 0124
title: merge-feature.ps1 merges, sets the status and removes the worktree; check.ps1 fails on stale statuses
type: chore
status: triaged
severity: S4
area: tooling
found_in: dev@3a56b98
branch:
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
Merged issues kept their old status for days (8 on 2026-12-18). A script does the merge, the status and the worktree removal (after a clean `git status`), and `check.ps1` fails when an issue says in-progress or fix-ready while its branch is already in dev.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence
- 2026-12-23: 0114 and 0115 still needed five manual steps after their merges.
- 2026-12-24: three more slips of the same kind: `INSTALLED.txt` (0128); empty worktree folders left behind (0133); 0110 and 0106 listed as fix-ready for days after their merge.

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
- 2026-12-23 12:30: new
- 2026-12-23 12:31: status new -> triaged
