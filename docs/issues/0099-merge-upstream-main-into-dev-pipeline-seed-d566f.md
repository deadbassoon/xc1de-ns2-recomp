---
id: 0099
title: Merge upstream main into dev: pipeline seed (d566fdf) and the two merged upstream PRs
type: chore
status: triaged
severity: S4
area: setup
found_in: dev@76f238b
branch:
plan: docs/plans/upstream-scan-2026-12-17.md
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
From the upstream scan of 2026-12-17 (docs/plans/upstream-scan-2026-12-17.md, section B4). The user asked (2026-12-17) for each to be confirmed
first and implemented only where it benefits XC1DE.

`git log main..origin/main`: `d566fdf` (ships `config/pipeline_keys.seed` so a new install prewarms the opening and first
areas), `56773aa` (PR #16: locked rung inside 16:9) and `5b7e938` (PR #17: prompt style for a Bluetooth Switch pad). None
are in dev. Also in MorpheusCode117/xc3-ns2-recomp, not in ours: `dd2b43b` `[nvn] live_translate` (missing shaders
translated during play; upstream xc1de #5 "Reyn has no face" is that class), `3363b3e` `[nvn] pipe_skip`, `5da8a2a`
(small effect textures stay 1x when the scene is scaled).

Next action (confirm, then fix):
1. Fast-forward `main` to origin/main, merge into dev on a branch (docs/plans/upstream-realign.md for the method);
   resolve conflicts, build, smoke.
2. Confirm each xc3 item's benefit before porting: does our log ever show a missing translated shader (live_translate),
   and would 5da8a2a change anything at our render scale 3? File what is worth it as its own issue.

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
- 2026-12-17: filed from the upstream scan, triaged (confirm before implementing)
- 2026-12-17: Issue review: do first among the upstream items: dev is 686 commits ahead of origin/main and 3 behind; upstream #16 (rung inside top 16:9 rung) overlaps 0017 / 0035, check on merge.
