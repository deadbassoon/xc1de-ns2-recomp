---
id: 0128
title: INSTALLED.txt keeps saying a re-lift is needed after Set up has run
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
`install.ps1` writes `relift_needed=True` into `F:\Games\XB\INSTALLED.txt` when the hook tables changed. Set up never clears it, so the file says a re-lift is waiting
long after it was done. On 2026-12-23 Claude read it that way and told the user the 0110 fix was still waiting for Set up; it had been active since 2026-12-18.

## Repro
1. Install a build whose hook tables changed; run Set up in the launcher; read `INSTALLED.txt`.

## Expected / Actual
- Expected: after Set up nothing says a re-lift is needed.
- Actual: `relift_needed=True` stays.

## Evidence
- 2026-12-24: installed 10:03:49 with `relift_needed=True`; Set up finished 10:07:31 (`setup\setup.log`: `STEP: done`), `xc1de_boot.exe` 10:07; the file still says True.
- The same after the install of 2026-12-18 22:02: Set up ran at 22:08.
- Until this is fixed: compare the date of `xc1de_boot.exe` with `installed=`, or read the end of `setup\setup.log`.

## Root cause
`tools/dev/install.ps1:103` is the only writer. The value is true at install time only and is then read as the current state.

## Fix
Proposed: do not store a state that something else changes. Write `relift_needed_at_install`, and let `issue.ps1 show`/the dev panel ask the engine's read-only check
(`--check-manifest`, as `install.ps1:79` does) or compare the two dates.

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
