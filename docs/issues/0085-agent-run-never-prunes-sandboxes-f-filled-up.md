---
id: 0085
title: agent-run never prunes sandboxes: F: filled up
type: chore
status: verifying
severity: S2
area: tooling
found_in: dev@75edcb6
branch: feature/sandbox-prune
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
`agent-run.ps1` made a sandbox per topic (`F:\Games\XB\work\sandbox\<topic>`) and a run folder per run, and nothing ever removed
them: by 2026-12-16 09:57 `work\sandbox` held ~144 GB in 118 sandboxes (film runs with `shots` 2.1 GB each, texture dumps 6 GB, traces)
and F: had 0 bytes free: 0083's last run could not write its end shot, and the install's saves share the drive.

## Repro
1. Before: `work\sandbox` only grows (no code path deletes a run or a sandbox; `agent-run.ps1` creates them).

## Expected / Actual
- Expected:
- Actual:

## Evidence

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->
No retention: agent-run (`tools/dev/agent-run.ps1`, sandbox setup) never pruned, and no other tool did.

## Fix
- One-off (main session, user's go-ahead, 10:05): every sandbox whose newest run was before 2026-12-16 and every older run in the others
  (135 folders, reparse points checked first, `rmdir /s /q`): F: free 0 -> 126.3 GB; 13 sandboxes of tonight's runs left.
- `tools/dev/sandbox-prune.ps1`: runs older than `-KeepDays` (3) go, and whole sandboxes whose newest run is that old; while the drive has
  under `-MinFreeGB` (60) free the oldest runs go, never one younger than `-MinAgeHours` (6). `-Except <topic>`, `-WhatIf`. Skips a folder
  holding a junction / symlink; touches nothing outside `work\sandbox`; does nothing while a sandbox game runs.
- `agent-run.ps1`: calls it before every run under the run lock (`-Except` its own topic) and refuses to start with under 10 GB free.
- CLAUDE.md command table row.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->
No automated check (it deletes on the real install drive). Runs:
1. `sandbox-prune.ps1 -WhatIf -KeepDays 0.25`: 7 sandboxes and 12 runs older than 6 h listed, nothing removed.
2. `-WhatIf -MinFreeGB 500 -MinAgeHours 2`: 129 runs listed oldest first, none younger than 2 h, warning that the rest is outside the sandboxes.
3. agent-run smoke `sandbox-prune\runs\20261216-101453` (60 s): `sandbox-prune: 0 runs and 0 sandboxes removed; F: free 126.3 -> 126.3 GB`,
   PASS. `tools\ci\check.ps1`: ok.
4. Review (`/code-review medium`): three findings, fixed: (1) a file in use made `rmdir` write to stderr, which throws under common.ps1's
   `Stop` in PS 5.1 and would have refused the run: rmdir runs under `Continue`, Test-Path judges, agent-run catches a prune failure as a
   warning; (2) the space step ignored `-Except`; (3) the space step could only delete runs: a sandbox with no young run now goes whole there
   too (dumps, traces), and the warning says how much `work\sandbox` still holds. Checks: a fake install on C: with a locked file in a
   10-day-old run: the sandbox is listed as skipped, exit 0; `-WhatIf -MinFreeGB 500 -MinAgeHours 2 -Except rec-a3`: 12 sandboxes, rec-a3
   untouched.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1. After the next agent runs: `F:\Games\XB\work\sandbox` has no runs older than 3 days, and F: keeps at least 60 GB free (or the
   prune's warning names the shortfall).

## History
- 2026-12-16 10:13: new
- 2026-12-16 10:16: status new -> fix-ready; branch  -> feature/sandbox-prune
- 2026-12-17 15:07: status fix-ready -> verifying
