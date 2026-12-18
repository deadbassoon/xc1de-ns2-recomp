---
id: 0092
title: agent-run: a game that exits at the -Seconds timeout makes Kill() throw, no summary.json
type: bug
status: resolved
severity: S4
area: tooling
found_in: dev@16d31b8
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
Found 2026-12-17 by the issue 0073 agent (vertex-form-b). Run F:\Games\XB\work\sandbox\vertex-form-b\runs\20261217-095526
(`-Seconds 250`, a script that ended at ~249 s with `nvn.mirror_capture=0`, ~74 fps): `WaitForExit(250000)` timed out, the game exited by
itself at about the same moment, and `$p.Kill()` (tools/dev/agent-run.ps1:298) threw "Access is denied" (Win32Exception on an exiting
process). agent-run stopped there: no strip scan, no summary.json, no verdict line; the game was gone (log complete, `SCENE end` at 248.8 s).
Fix: wrap the Kill in try/catch (if `$p.HasExited` afterwards, treat it as a normal exit) and carry on to the summary.

## Repro
1. Run `agent-run.ps1 -Seconds N` with a script (or a game) that ends by itself just as the N s limit runs out (run
   F:\Games\XB\work\sandbox\vertex-form-b\runs\20261217-095526: `-Seconds 250`, script ending at ~249 s).

## Expected / Actual
- Expected: the run goes on to the summary; a game that exited by itself at the limit is not a failure.
- Actual: `Kill()` throws, agent-run stops: no strip scan, no summary.json, no verdict line.

## Evidence

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->
`tools/dev/agent-run.ps1` (dev@2ef6034 :299): `if (-not $exited) { $p.Kill(); ... }`. `WaitForExit(ms)` returns false, the game exits in
the next instant, and `Process.Kill()` on a process that is exiting or has exited throws (Win32Exception "Access is denied" while it is
exiting, InvalidOperationException once it has exited). Nothing caught it, so the script ended there.

## Fix
feature/agent-run-hardening: the Kill is wrapped in try/catch; if `$p.HasExited` afterwards it was the game's own exit
(`exited_at_limit` in summary.json, a line in the output; a FAIL only if its exit code is not 0), otherwise the exception is
rethrown. Before `HasExited` is read the catch waits up to 5 s: "Access is denied" comes while the process is still exiting (review). Bundled with 0062 and
the obs64 guard of 0043 (all agent-run.ps1).

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->
The exact timing cannot be forced in a game run, so the check exercises the same call on a process that has exited (deterministic),
in PowerShell 5.1:
`$p = [Diagnostics.Process]::Start('cmd.exe','/c exit 3'); Start-Sleep -m 500; $p.Kill()`
- Before (the old line): throws (InvalidOperationException), as in the run above.
- After (the new block pasted with this `$p`): `Kill threw: InvalidOperationException`, then `stopped=False exitedAtLimit=True code=3`.
Smoke: `agent-run.ps1 -Seconds 40 -Build <dev>\build\rt` PASS, run 20261217-202551 (`exited_at_limit: false`, `stopped_by_script: true`).

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
None (tooling: no in-game step). Agents see `exited_at_limit` in summary.json when it happens.

## History
- 2026-12-17 10:00: new
- 2026-12-17: Issue review: agent-run / tt hardening bundle (0062, 0090, 0103).
- 2026-12-17 20:40: fix on feature/agent-run-hardening (main session): Kill wrapped, `exited_at_limit` in summary.json.
- 2026-12-17 20:27: status new -> fix-ready; branch  -> feature/agent-run-hardening
- 2026-12-17 20:57: status fix-ready -> verifying
- 2026-12-17 21:10: status verifying -> resolved
- 2026-12-17 (main session): resolved by the user.
