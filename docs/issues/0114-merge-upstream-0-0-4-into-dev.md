---
id: 0114
title: Merge upstream 0.0.4 into dev
type: chore
status: in-progress
severity: S3
area: runtime
found_in: dev@3a56b98
branch: feature/upstream-004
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
Upstream released 0.0.4 (2de47f0): dev is 8 commits behind. Merge it into dev.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence
- `git merge-tree`: two conflicts, `temporal_dlss.cpp` (member list) and `xc1de/src/xc1de_boot.cpp` (deleted on dev, changed by our own #18).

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
1. Films, DLSS and the launcher's Play button behave as before; the button prompts show Y / plus on the Xbox and PlayStation tabs (#26).
## History
- 2026-12-23 10:40: new
- 2026-12-23 10:43: status new -> in-progress; type bug -> chore; area  -> runtime; branch  -> feature/upstream-004
