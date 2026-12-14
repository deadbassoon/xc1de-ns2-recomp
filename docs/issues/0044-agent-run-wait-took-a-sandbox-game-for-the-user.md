---
id: 0044
title: agent-run -Wait took a sandbox game for the user's game and refused
type: bug
status: verifying
severity: S4
area: tooling
found_in: dev@ec43153
branch: feature/wait-foreign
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
2026-12-14 01:02:54: `agent-run.ps1 -Seconds 60 -UserIni -Wait 1800` (worktree upstream-icons, after merging dev @ eef59f7)
refused at once with "xc1de_boot.exe is already running (not a sandbox run: the user's game)". The only game running was
issue 0016's sandbox run F:\Games\XB\work\sandbox\paused-shimmer (runs\20261214-010037, 01:00:37-01:04:41); the user's
game was not running (last play log 23:43). `Test-ForeignGame` (agent-run.ps1:92) counts a process as foreign when
`Get-Process ... .Path` is empty or does not start with the sandbox prefix. Fails safe (refuses), but it defeats -Wait.
Next: fix (small): find why .Path was empty or different for that process (Win32_Process.ExecutablePath as the fallback,
retry once after a short delay for a process still starting), and log the path it judged foreign.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence

## Root cause
Process.Path (agent-run.ps1 Test-ForeignGame) read empty transiently for a sandbox game; the old test counted empty as foreign with no retry. Paths themselves are fine (see History).
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
Retry + CIM fallback + logged path in Get-GamePath, fail-safe kept.

## Regression check
No automated check (needs a transient race). Functions exercised against a live sandbox game: see History.
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
None (the foreign-path message stays: a refusal names its reason).
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-14 01:05: new
- 2026-12-14 01:17: status triaged -> in-progress; branch  -> feature/wait-foreign
2026-12-14 agent (wait-foreign): live probe against issue 0016's sandbox game (pid 39716): Process.Path, Win32_Process.ExecutablePath and
MainModule.FileName all gave F:\Games\XB\work\sandbox\paused-shimmer\xc1de_boot.exe (hard link; no short-path/\\?\ form), so the
prefix compare is right. Only explanation left: Path read empty/failed transiently (process starting or exiting; Process.Path
returns null on access/race errors). Not reproducible on demand.
Fix: agent-run.ps1 Get-GamePath retries 4x/500 ms, falls back to Win32_Process, treats an exited process as gone, strips a \\?\ prefix;
a path unreadable after that is foreign (fail-safe); the judged path is printed. Test: dot-sourced functions vs the live sandbox game:
sandbox prefix -> not foreign; wrong prefix -> foreign + message. check.ps1 ok. No full -Wait run (no DLL in this worktree; cold build ~10 min).
- 2026-12-14 01:18: status in-progress -> fix-ready
- 2026-12-14 01:19: status fix-ready -> verifying
