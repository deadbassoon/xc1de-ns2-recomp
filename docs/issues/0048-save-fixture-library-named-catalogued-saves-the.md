---
id: 0048
title: Save-fixture library: named, catalogued saves the tests swap in, not the user's current saves
type: feature
status: in-progress
severity: S3
area: tooling
found_in: dev@55194a0
branch: feature/save-fixtures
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
The user, 2026-12-14: build a repository of save files the tests can assemble and swap in, instead of relying on the user's
current saves. Today `agent-run -Save <name>` copies `F:\Games\XB\work\fixtures\<name>\save` into the sandbox (agent-run.ps1:198-206);
the three fixtures (film-0027, field-0022, tephra-0038) are each a whole copy of the user's save folder at some moment, with no
record of which slot is where, what map / time of day / progress each slot holds, or which test needs which. Tests pick slots by
menu position in their .tt scripts, so a fixture that changes breaks them silently.

## Repro
1. `Get-ChildItem F:\Games\XB\work\fixtures`: 3 folders, no manifest. 2. 0039 / 0011 / 0046 legs: no fixture for Gaur Plain or a
   waterfall (the 0011 fix could not show the mist case), tests reach locations through the user's own slots.

## Expected / Actual
- Expected: a catalogue of named fixtures, each one known slot with known content, that a test names and gets.
- Actual: ad-hoc copies of the user's saves.

## Evidence
Invariants: save fixtures are user data, never committed (docs/TESTING.md:47, docs/INVARIANTS.md); never touch `save_backups\`;
the user's `F:\Games\XB\save` is read only for agents. Related: 0007 (scenario regression tests, golden images) builds on this.

## Root cause
Not a defect: missing tooling.

## Fix
Phase 1 (xc1de-feature, tooling):
1. A committed manifest (e.g. `tests/fixtures.tsv`: name, source slot file(s), map id, area / landmark, time of day, party / chapter,
   what it is for, which tests use it, date captured) and a doc section in docs/TESTING.md. The save bytes stay in
   `F:\Games\XB\work\fixtures\<name>\`, never in git.
2. `tools/dev/fixture.ps1 capture <name> -Slot N [-From <save dir>]`: copies one slot (and the files the game needs beside it: the
   system/option files, its picture) from the user's save folder (read only) into a fixture whose layout puts it in a fixed slot
   (slot 1), so scripts load 'slot 1' always; writes the manifest row from what it can read (map id from the save if the format
   allows, else the user's description). `fixture.ps1 list` / `check` (every manifest row has its folder, every test's -Save exists).
   Work out the save folder layout first (bfsgame/bfssys files, .tmb pictures) by reading the existing fixtures.
3. Optional composition: a fixture built from several named single-slot fixtures (e.g. the 0011 load-screen test wants 3-4 slots).
4. Migrate the existing three fixtures and the tests that use them (`rg -n -- '-Save' tests docs tools`) to manifest names; check
   the .tt scripts' slot choices still match.
Phase 2 (investigate later, separate leg): can a fixture be compiled rather than captured, by editing a save's map id / position /
time of day (XC1 DE save format), so tests reach places the user's playthrough has not (Gaur Plain, a waterfall)? Until then
the gaps list in the manifest says which places need the user to save there.
Out of bounds: the user's save folder and save_backups (read only / untouched), the install outside work\, committing any save bytes.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-14 12:11: new
- 2026-12-14 (main session): filed at the user's request; next: fix (xc1de-feature), phase 1.
- 2026-12-14 12:11: status new -> triaged
- 2026-12-14 12:11: status triaged -> in-progress; branch  -> feature/save-fixtures
