---
id: 0062
title: agent-run: summary.json names the commit read before -Wait, the DLL is copied after it
type: chore
status: triaged
severity: S4
area: tooling
found_in: dev@477f590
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
`tools/dev/agent-run.ps1` reads the branch's commit when it is called, then may wait (`-Wait`) for the game slot, and copies
`build/rt/xc1de_rt.dll` only when the run starts. A rebuild during the wait is what runs, but `summary.json` (`commit`, `dirty`)
and the run folder's stamp name the earlier state (issue 0050: runs `20261214-215834` and `220933` say 8da478c / 8c421e6, the
DLL was fd86c78). Wanted: take `commit` / `dirty` from `build-info.txt` beside the DLL at copy time (and say so when it differs
from HEAD). Also seen on the way: issue 0026's regression command names `xc1de.draw_distance` and `xc1de.lod_distance`, which
are not in `config/keys.tsv` any more (agent-run refuses the run); its text needs the current keys.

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
- 2026-12-15 02:43: new
- 2026-12-15 02:46: type bug -> chore; area  -> tooling; severity S3 -> S4
- 2026-12-15 (main session): moved from feature/write-watch-split (filed there as 0056, a number dev had taken).
- 2026-12-15 03:37: status new -> triaged
- 2026-12-15 (main session): related: `summary.json` is written with a UTF-8 BOM, so `json.load(open(p))` fails ("Expecting value:
  line 1 column 1") and two agents reported the file as empty (0064 run 20261215-182128, 0066 runs). Readers need
  `encoding='utf-8-sig'`; better, write it without a BOM (PowerShell 5.1 `Out-File -Encoding utf8` adds one; use
  `[IO.File]::WriteAllText(p, s, (New-Object Text.UTF8Encoding $false))`). Also `last_hitch` is an object list with PSPath noise.
- 2026-12-17: Issue review: agent-run / tt hardening bundle (0090, 0092, 0103); also records the obs64 guard 0043 wants.
