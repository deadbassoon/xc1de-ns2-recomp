---
id: 0112
title: install.ps1 throws when a re-lift is needed (manifest ok false) before its RE-LIFT NEEDED branch
type: bug
status: resolved
severity: S3
area: tooling
found_in: dev@eb9897d
branch: feature/install-relift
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
`install.ps1` aborts after copying the DLL whenever the build needs a re-lift: the setup engine's `--check-manifest` reports
`"ok": false` with `stale_steps: ["lift", "link"]` in that case, and the script throws on `ok != true` (tools/dev/install.ps1:81)
before its own re-lift detection (line 82). INSTALLED.txt, installs.log and the verify queue are not written.

## Repro
1. Merge a change to `xc1de/sites/sites-main.txt` (0108, 0110) into dev, build, run `install.ps1`.

## Expected / Actual
- Expected: install completes, prints "RE-LIFT NEEDED", INSTALLED.txt has `relift_needed=True`.
- Actual: `manifest: {"ok": false, ... "stale_steps": ["lift", "link"], "upgrade_needed": true}` then "the manifest check did not
  report ok: true", exit 1 (2026-12-18, dev 3a56b98).

## Evidence

## Root cause
tools/dev/install.ps1:81 throws on any `ok` other than true; a stale lift/link is an expected outcome there (Set up fixes it), so the
throw must exclude it.
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
Compute `$relift` first; throw only when the check is not ok and no lift/link step is stale.

## Regression check
No automated check: the script writes into the install, which only a real install may do. The install of 3a56b98 on 2026-12-18 22:02 is the proof: it finished, printed RE-LIFT NEEDED and wrote `relift_needed=True` to INSTALLED.txt, where the script used to throw.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-18 22:02: new
- 2026-12-18 22:02: fixed on feature/install-relift (install.ps1: `$relift` before the throw; throw only when not ok and no lift
  step is stale). Verified: install of dev 3a56b98 completed, printed RE-LIFT NEEDED, INSTALLED.txt `relift_needed=True`.
- 2026-12-18 22:02: status new -> fix-ready; branch  -> feature/install-relift
- 2026-12-23 10:43: status fix-ready -> verifying
- 2026-12-23: resolved by the main session (rule 7): the install of 3a56b98 completed with a re-lift pending (`relift_needed=True` in INSTALLED.txt).
- 2026-12-23 12:25: status verifying -> resolved
