---
id: 0036
title: Agent runs inherit the user's ini: tests run with unintended settings
type: chore
status: fix-ready
severity: S3
area: tooling
found_in: next@70be97c
branch: feature/sandbox-ini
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
agent-run.ps1 copied the install nxrt.ini (DLSS, 4K, fps=120, Japanese, user tuning) into every sandbox, so smoke and perf runs measured the user's settings.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence

## Root cause
agent-run.ps1 (Copy-Item of the install nxrt.ini into the sandbox) inherited all user keys.
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
Sandbox nxrt.ini is now an empty baseline (built-in defaults; paths via env, tweaks via -Set). New -UserIni switch copies the install ini. summary.json gets ini / ini_keys; a baseline run with keys in its ini FAILs.

## Regression check
- Before (old script): sandbox ini had the user keys: F:\Games\XB\work\sandbox\sandbox-ini\runs\20261213-202514 (log: file nxrt.ini with 39 user keys; no ini_keys check existed).
- After: summary.json ini=baseline ini_keys=0 PASS: ...\runs\20261213-203012; -UserIni: ini=user ini_keys=39 PASS: ...\runs\20261213-203059. The ini_keys assertion FAILs any baseline run with keys.
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
none (summary.json fields ini, ini_keys are permanent).
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1. Nothing in game; run `tools\dev\agent-run.ps1 -Seconds 45` and see ini = baseline in summary.json.

## History
- 2026-12-13 20:23: new
- 2026-12-13 20:23: status new -> in-progress; branch  -> feature/sandbox-ini
- 2026-12-13 20:32: implemented on feature/sandbox-ini (runs used main build\rt DLL: script-only change)
- 2026-12-13 20:32: status in-progress -> fix-ready
