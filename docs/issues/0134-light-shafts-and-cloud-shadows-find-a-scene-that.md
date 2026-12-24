---
id: 0134
title: Light shafts and cloud shadows: find a scene that shows them, then list the options
type: feature
status: triaged
severity: S4
area: gfx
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
Both options reach the game since 0115, but no place was found where switching one changes the picture, so they stay out of the menus (`kGfxVerified`). Find a place for each.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence
- Tried without a difference (0115): Gaur Plain at night and 10:08; the Colony 9 lakeside at night and 17:10 to 17:51 in two directions.
- The user knows no place with either. They were in Satorl Marsh (`ma0501`) on 2026-12-24: next to try there, by day and by night. That it shows either one is a guess.
- Cloud shadows need an area with a cloud texture; which areas have one can be read from the map data instead of searched for in play.
- How each switch is read: [docs/re/render-settings.md](../re/render-settings.md).
- Fixture `satorl-vines` (2026-12-24) loads there: use it for the first try.

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
1. List the areas whose map data has a cloud texture or light shaft settings (read only, in `work\`).
2. A save there, then `tests/tt/live_slot.tt` with `compare.py` and `trace_diff.py` as in 0115.
3. A difference: add it to `kGfxVerified` and the launcher. None in any area: remove the option.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
1. In the place found, F1 > Advanced graphics, the option off and on: the picture changes as its text says.

## History
- 2026-12-24 10:18: new
- 2026-12-24 10:23: status new -> triaged
