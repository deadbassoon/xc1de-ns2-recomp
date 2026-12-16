---
id: 0072
title: install.ps1 copies only the DLL: the install's hook site lists (app\xc1de\sites) go stale, so Set up never offers the re-lift new sites need
type: bug
status: in-progress
severity: S3
area: tooling
found_in: dev@75edcb6
branch: feature/install-sites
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
`tools/dev/install.ps1` copies `xc1de_rt.dll` (app\runtime and beside the exe) and runs the manifest check, but never refreshes the
install's source copy that Set up lifts from (`F:\Games\XB\app`, laid out by `tools/build/make-package.ps1:248`). Its
`app\xc1de\sites\sites-main.txt` was from 2026-12-10: no `entryhook 71006aa520` (0060) and none of 0064's three sites. Set up
hashes the lift inputs from that copy (`tools/setup/xc1de_setup.py` ~1400, `lift_inputs_hash`), so it reported nothing stale, and a
re-lift would have produced an exe without the new sites. 0060's and 0064's verify steps ("re-lift with Set up") could not work.
Worked around 2026-12-15 21:30 (main session, user's request): dev's `sites-main.txt` copied into `F:\Games\XB\app\xc1de\sites\`;
the manifest check then reported `stale_steps: [lift, link]`, "hook tables or exefs changed (main)". sites-rtld/sdk differ only in
comments and were left alone (a comment change would re-lift those modules too).

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
Proposed: install.ps1 also syncs `xc1de\sites\*.txt` from the checkout into `<Install>\app\xc1de\sites` when their entry lines
differ (compare the non-comment lines, so a comment-only change does not force a re-lift), prints "re-lift needed: Set up" when the
manifest check then reports `lift` stale, and says so in INSTALLED.txt. Check whether other lift/link inputs in app\ drift the same
way (app\xc1de\src\xc1de_stub.cpp, app\runtime\xc1de_rt.lib, the engine): sync what Set up reads, or document why not.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-15 21:43: new
- 2026-12-15 21:43: status new -> triaged
- 2026-12-15 23:41: status triaged -> in-progress; branch  -> feature/install-sites
