---
id: 0119
title: Mods do not reach files that the Switch 2 add-on also has
type: bug
status: triaged
severity: S3
area: runtime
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
Mods in `[fs] mods` are laid over the base game's RomFS only. The Switch 2 upgrade add-on (0100ff500e34b001) brings an asset set of its own, and the game prefers it: a mod that replaces a file the add-on also has changes nothing. Found in issue 0115, where our own generated `lib_nx.ini` was ignored for this reason. Probably also so upstream.

## Repro
1. A mod with `romfs/monolib/shader/lib_nx.ini` that sets `bloom=off`: the game still draws bloom. (Not run with a user mod yet; measured with the generated layer.)

## Expected / Actual
- Expected: the mod's file is the one the game reads.
- Actual: the add-on's file is.

## Evidence
- [measured, 0115] A generated layer over the base RomFS with seven switches off: all seven still on in memory. The same file over the add-on's RomFS: all seven off.
- [read in code] `apply_mods` (`runtime/src/services/fs_romfs.cpp`) returns before `apply_user_mods` for every RomFS that is not the base game's.
- Open: a mod packaged for the add-on's title id is also laid over the base RomFS (`mod_romfs` fallback), so both cases need a rule; archives (`bf2.arh`) of the add-on are not looked at.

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
1.

## History
- 2026-12-23 11:51: new
