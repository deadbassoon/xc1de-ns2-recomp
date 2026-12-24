---
id: 0131
title: Record one frame of graphics commands and replay it offline
type: feature
status: triaged
severity: S4
area: tooling
found_in: dev@7dcdf92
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
Dolphin's FifoCI replays recorded graphics commands for every change and shows which pictures differ. The same for us: record one frame's NVN command lists with the memory
they read, and replay it in `nxrt_gfx_tests` without the game. A rendering change could then be checked on many scenes in seconds, with no game timing in the result.
Later work: start with a spike, after 0007 has its scenes and references.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence
- Pieces that exist: the F9 frame trace, `[nvn] rec_hash` (a hash of every Vulkan command, compares two runs), `tools/test/compare.py`, `tools/test/trace_diff.py`.
- Recordings hold game data: they stay in `F:\Games\XB\work\`, never in git.
- https://dolphin-emu.org/blog/1X

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
Spike: one title-screen frame. Which memory must be saved, how big is the recording, and does replaying it twice give the same picture? Those three answers decide the rest.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-24 10:18: new
- 2026-12-24 10:23: status new -> triaged
