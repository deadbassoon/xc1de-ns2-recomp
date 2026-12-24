---
id: 0117
title: Lichii as a second renderer for accuracy comparisons
type: feature
status: in-progress
severity: S3
area: tooling
found_in: dev@3a56b98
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
A portable Lichii (Switch 2 emulator) under `F:\Games\XB\work\tools\lichii-731` as an independent renderer: the same save and place, compared by eye and ranked by difference. A review aid, never pass/fail.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence
- 2026-12-23: starts hidden (`tools/test/lichii_ref.py`) and draws its first 7 frames; then the game aborts with 2002-6905 in `nn::fs::GetEntryType`
  (called from `main+0x3bd28`). At that point our runtime serves the Switch 2 add-on 0100ff500e34b001 (`aoc: OpenDataStorageByDataId`), which Lichii does
  not have: it takes add-ons from an installed package, not from a loose folder. Without the add-on the game does not start, and its
  render settings and assets come from there (docs/re/render-settings.md).
- 2026-12-24: started on the user's original package (`XC1DE_LICHII_GAME`, read in place, nothing installed) it runs at 59-60 fps, over 13,000 frames. `shot` gets
  no frame while its window is hidden, so `start` shows it on the virtual display (0127): title screen pictures work. It is muted at every start (Windows' meter for
  its process: 0). Open: the same save and place as our runs, then `compare.py`.
- build-731 (stable, 2026-12-20), sha256 checked against the release. Own `user\` folder: neither `%APPDATA%\lichii` nor the `eden` profile is used.
- Lichii has open bugs in this game (textures, temporal AA), so a difference is not proof that ours is wrong.
- 2026-12-24, state for the next session: `$env:XC1DE_LICHII_GAME` = the user's package, then `lichii_ref.py start | shot | press | stop` (window on the virtual display, so batch it with other
  runs that need one). Not done: a save. Copy a fixture's slot (`F:\Games\XB\work\fixtures\`) into the portable copy's own `user\` folder and see whether the game lists it; first scene Colony 9
  (`colony9-shadow-tree`), then the same shot from our build with the same settings (no shadow, grass or distance extras, 60 fps).

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
n/a (tooling)
## History
- 2026-12-23 10:40: new
- 2026-12-23 10:43: status new -> in-progress; type bug -> feature; area  -> tooling
