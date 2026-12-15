---
id: 0048
title: Save-fixture library: named, catalogued saves the tests swap in, not the user's current saves
type: feature
status: resolved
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
Not a defect: missing tooling. Save layout (read from the fixtures): `account\<uid>\bfsgame{00,00a,01,02}.sav` (1.39 MB) + `.tmb` (172 KB picture), `bfssystem.sav` (1.7 KB options), two `.meta` files; the map id is not decoded.

## Fix (phase 1 done)
Added `tools/dev/fixture.ps1` (list / check / capture / compose / add), `tests/fixtures.tsv` (4 rows: the 3 legacy whole fixtures + the new single-slot `colony9-commercial-1022`), `tests/tt/fixture_slot1.tt`, docs/TESTING.md "Save fixtures". A captured slot becomes bfsgame00, the only slot, so the load menu has one entry. Existing tests already use manifest names. Not done: map id read from the save, phase 2.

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
Phase 1 (tools): `fixture.ps1 check` fails when a `-Save <name>` has no manifest row (before: no manifest, no check; with film-0027's row removed: `FAIL -Save film-0027 is not in tests/fixtures.tsv`, exit 1; with the manifest: `OK (4 fixtures)`). Layout check in game: `tests/tt/fixture_slot1.tt` with a captured single-slot fixture, `agent-run -Save colony9-commercial-1022 -Script tests\tt\fixture_slot1.tt -Seconds 150` (dev DLL 55194a0, reference ini, no settings off default) PASS: `F:\Games\XB\work\sandbox\save-fixtures\runs\20261214-121359` (0 errors; log loads ma0101; shot `loaded` = Colony 9 commercial district 10:22). `compose` was exercised file-only (slots 00/01 written), not in game. Safety (review rounds 1-2): `powershell -File tests\fixture_safety_test.ps1` (scratch tree, scratch -Manifest): 25 checks ok, one per finding (real-path confinement incl. a junction above -Install and a protected save that is a junction, inner junction, -Force rename with a held handle, mixed accounts, ambiguous account, committed manifest unwritten). Before: the previous script wrote through a junction above -Install into the fake save (History, round 2).
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
None.
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1. Nothing to install (tooling only). Optional: `powershell -File tools\dev\fixture.ps1 list` shows the catalogue; to add a place (Gaur Plain, a waterfall), save there and tell an agent to `fixture.ps1 capture` that slot.

## History
- 2026-12-14 12:11: new
- 2026-12-14 (main session): filed at the user's request; next: fix (xc1de-feature), phase 1.
- 2026-12-14 12:11: status new -> triaged
- 2026-12-14 12:11: status triaged -> in-progress; branch  -> feature/save-fixtures
- 2026-12-14 12:32: status in-progress -> fix-ready

- 2026-12-14 (xc1de-feature, review round): coordinator's three findings fixed in tools/dev/fixture.ps1. (1) Writes are confined: every target is resolved to a full path, must lie under <Install>\work\fixtures and outside <Install>\save and \save_backups, and neither it nor a parent is a junction/symlink; an -Install that is or lies inside save / save_backups is refused. (2) compose validates every part (manifest row, kind, folder, files, part != target) before writing, builds in `.tmp-<name>-<id>` beside the target and renames into place; a failure removes the temp and keeps an old fixture under -Force; capture stages the same way. (3) compose writes all slots into part 0's account\<uid> with part 0's bfssystem and .meta. Check: `tests/fixture_safety_test.ps1` (scratch -Install under %TEMP% with fake saves): refusals for -Install inside save and save_backups, a junction target (save intact), a junction work\fixtures (target empty), compose with itself / unknown / incomplete part (nothing left but the other fixtures, no .tmp), good compose of uidA+uidB gives one account folder uidA with bfsgame00/01, failed compose with -Force keeps the old fixture; the manifest is restored. In game: `compose-2slots` (colony9-commercial-1022 + colony9-slot02, fixtures captured read-only from the user's slots 01 and 02) with `tests/tt/fixture_list.tt`, `agent-run -Wait 1800` PASS `F:\Games\XB\work\sandbox\save-fixtures\runs\20261214-123900` (dev 55194a0, no settings off default): the Load list shows 2 entries (Colony 9 Lv 12 chapter 2, and Lv 16 chapter 4) between two NO DATA rows. check.ps1 ok.
- 2026-12-14 (review round 2, all important; the user's saves must be impossible to damage, prefer a simple provable design):
  1. fixture.ps1:137 Publish-Stage `Remove-Item -Recurse` follows junctions / symlinks inside the tree in PS 5.1: never recurse-delete through a reparse point.
  2. fixture.ps1:126 -Force replace is not atomic (delete dst, then move tmp; a failed move loses both): rename dst to .old-<guid>, move tmp in, delete .old; roll back on failure.
  3. tests/fixture_safety_test.ps1:42 edits the committed tests/fixtures.tsv in place without try/finally: add `-Manifest`, the test uses a scratch copy.
  4. fixture.ps1:223 compose merges different account uids silently: refuse unless an explicit switch; record the uid(s) in the row.
  5. fixture.ps1:32 confinement is textual and stops at -Install (a junction above -Install or under another name escapes): compare real final paths (GetFinalPathNameByHandle) of install, fixtures root and every target with the real save / save_backups (default F:\Games\XB).
  6. fixture.ps1:85 capture picks the first account folder silently: throw on more than one unless `-Account <uid>`; record the uid.
  Safety test to get a case per finding (inner junction, junction above -Install, failed move during -Force replace with a held handle).
- 2026-12-14 (xc1de-feature, review round 2 fixed): fixture.ps1 safety rebuilt around three rules. (a) Confinement by real path:
  `Get-RealPath` = GetFinalPathNameByHandle (P/Invoke, links followed; a not-yet-existing tail is appended to the real path of its
  nearest existing ancestor). Every folder written, renamed or deleted (`Get-Target`) must resolve to exactly
  `<real Install>\work\fixtures\<leaf>` and neither lie inside nor contain the real `save` / `save_backups` of F:\Games\XB, -Install
  and `-Protect <dir>` (new; the test names its fake install); a real Install path with a save / save_backups segment is refused.
  (b) The only delete, `Remove-FixtureDir`: a confined folder, checked link-free, then deleted file by file with
  `[IO.Directory]::Delete(dir, $false)` (never recursive); `-Force` on a fixture holding a link is refused before anything is built.
  (c) `-Force` replace: dst -> `.old-<name>-<id>`, tmp -> dst (renames the old back on failure, else says where it is), then the
  old is deleted. Also `-Manifest <tsv>` (the test's scratch copy; the committed file is only hashed), `-Account <uid>` (capture
  throws on more than one account folder), `-MixAccounts` (compose refuses parts of different uids without it), a new manifest
  column `account` (header-based reading; the 6 rows carry their folder's uid; `check` compares it with the folder).
  Before (previous fixture.ps1 copied to a scratch repo, fake install): finding 5 reproduced, `capture -Install <junction to save>\x`
  wrote `inst\save\x\work\fixtures\fx-c` into the fake save; finding 1 did not reproduce with a junction on this PS 5.1 (Remove-Item
  -Recurse removed the link, fake save kept its 5 files); the new code refuses it regardless. After: `tests/fixture_safety_test.ps1`
  25 checks ok, `fixture.ps1 check` OK (6 fixtures, real folders read only), check.ps1 ok. No game run: capture / compose output
  bytes are unchanged (same files, same layout), only refusals and the manifest column are new.
- 2026-12-14 13:01: status fix-ready -> resolved
