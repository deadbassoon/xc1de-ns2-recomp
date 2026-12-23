---
id: 0072
title: install.ps1 copies only the DLL: the install's hook site lists (app\xc1de\sites) go stale, so Set up never offers the re-lift new sites need
type: bug
status: resolved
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
install.ps1 only copied the DLL (tools/dev/install.ps1); app\xc1de\{sites,src} are written once by make-package.ps1:248 and Set up hashes them (lift_inputs_hash, link_inputs_hash in xc1de_setup.py).
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
install.ps1 now syncs app\xc1de\sites\sites-*.txt when their non-comment lines differ (comment-only edits skipped, no needless re-lift) and xc1de_stub.cpp / xc1de_modules.h when bytes differ (both feed the link hash). It prints 'RE-LIFT NEEDED: run Set up' when the manifest check names lift in stale_steps, and records synced= and relift_needed= in INSTALLED.txt. Other app\ inputs (engine, nxrecomp, headers, runtime lib) are not synced: the lift tool hash covers nxrecomp/headers which change rarely; open decision: extend the sync to those if they drift (not verified).
Proposed: install.ps1 also syncs `xc1de\sites\*.txt` from the checkout into `<Install>\app\xc1de\sites` when their entry lines
differ (compare the non-comment lines, so a comment-only change does not force a re-lift), prints "re-lift needed: Set up" when the
manifest check then reports `lift` stale, and says so in INSTALLED.txt. Check whether other lift/link inputs in app\ drift the same
way (app\xc1de\src\xc1de_stub.cpp, app\runtime\xc1de_rt.lib, the engine): sync what Set up reads, or document why not.

## Regression check
Scripted against a scratch layout (work\fake, deleted after; install.ps1 -Install ... -SkipManifest -AllowNonDev): stale sites-main.txt -> run 1 synced sites\sites-main.txt, run 2 synced nothing, comment-only edit of sites-sdk.txt synced nothing. Before the fix none of this existed. The manifest/stale_steps branch was not exercised (no setup python in the scratch); regex checked by reading only. check.ps1: ok.
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
none
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
1. After installing, the install log line says 'synced lift/link inputs' only when sites/stub changed; if it says RE-LIFT NEEDED, run Set up and it re-lifts.
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-15 21:43: new
- 2026-12-15 21:43: status new -> triaged
- 2026-12-15 23:41: status triaged -> in-progress; branch  -> feature/install-sites
- 2026-12-15 23:50: fix-ready (install.ps1 sync)
- 2026-12-17 15:07: status fix-ready -> verifying
- 2026-12-17: Issue review: fix-ready -> verifying (merged, installed); the RE-LIFT NEEDED line is untested until the next real install.
- 2026-12-23: resolved by the main session (rule 7): the untested line ran at the install of 2026-12-18 (`relift_needed=True` in INSTALLED.txt).
- 2026-12-23 12:31: status verifying -> resolved
