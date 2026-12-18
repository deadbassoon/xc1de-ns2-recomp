---
id: 0062
title: agent-run: summary.json names the commit read before -Wait, the DLL is copied after it
type: chore
status: resolved
severity: S4
area: tooling
found_in: dev@477f590
branch: feature/agent-run-hardening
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
`tools/dev/agent-run.ps1` (dev@2ef6034) read `$info = Get-BuildInfo $Build` once at :65, before the `-Wait` loop, and copied the DLL at
:188 after it; the summary (:398) and the start line used the early read. `summary.json` was written with `Set-Content -Encoding utf8`,
which in PowerShell 5.1 adds a BOM; `last_hitch` held Get-Content lines, strings with PSPath/PSChildName note properties that
ConvertTo-Json writes out as objects.

## Fix
feature/agent-run-hardening:
- build-info.txt is read again right after the DLL is copied; summary `commit` / `dirty` name the DLL that ran. New `head`: the build
  tree's HEAD at that moment. A warning when the DLL's commit is behind HEAD by changes outside docs\ (docs-only commits do not make a
  DLL stale), and when the build was dirty.
- summary.json is written UTF-8 without a BOM (`[IO.File]::WriteAllText` with `UTF8Encoding($false)`); `last_hitch` holds plain
  strings and is always a list.
- Issue 0026's regression command uses current keys (draw/LOD distance were removed in 08b1816, the arena probe is gone); the old runs'
  settings are kept as a note.
- Also on the branch: 0092 (Kill at the limit) and 0043's obs64 guard (`external_capture` in summary.json plus a warning line when
  obs64 / obs32 / GameSentenceMiner runs at the start or end of the run).

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->
`agent-run.ps1 -Seconds 40 -Build C:\Users\user\source\xc1de-ns2-recomp\build\rt` (DLL c8c6679, dev HEAD 2ef6034), run 20261217-202551:
- Before (dev@2ef6034): `py -3 -c "import json; json.load(open(r'<run>\summary.json'))"` fails ("Expecting value: line 1 column 1",
  the BOM), `last_hitch` entries are objects.
- After: `json.load` works; `commit: c8c6679, head: 2ef6034, last_hitch: [two strings], external_capture: []`.
The rebuild-during-`-Wait` case itself is not forced (it needs a build during a wait); the read now sits after the copy, in the code.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
None (tooling: no in-game step).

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
- 2026-12-17 20:45: fix on feature/agent-run-hardening (main session), with 0092 and the 0043 obs guard.
- 2026-12-17 20:27: status triaged -> fix-ready; branch  -> feature/agent-run-hardening
- 2026-12-17 20:57: status fix-ready -> verifying
- 2026-12-17 21:10: status verifying -> resolved
- 2026-12-17 (main session): resolved by the user.
