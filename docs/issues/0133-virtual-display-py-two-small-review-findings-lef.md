---
id: 0133
title: virtual_display.py: two small review findings left open
type: bug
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
Two small points from the review of 0127 are not fixed. Neither changes a test result.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence
1. `tools/test/virtual_display.py:355`: the background owner is started without `cwd`, so it keeps the caller's folder open for up to 5 minutes after the last run. A
   `git worktree remove` in that time leaves an empty folder behind.
2. `:289`: every client that ends restarts the idle timer, also one that was refused. If the driver loses the display while the owner lives, retries less than 5 minutes
   apart keep that owner alive and keep failing until someone runs `stop`.

## Root cause
As above.

## Fix
1. `cwd=tempfile.gettempdir()` for the owner.
2. Restart the timer only when a lease ends; when the display is gone, end the owner. One more case in `tools/tests/test_virtual_display.py`.
Until then: `virtual_display.py stop` before removing a worktree.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
n/a (tooling)

## History
- 2026-12-24 10:18: new
- 2026-12-24 10:23: status new -> triaged
