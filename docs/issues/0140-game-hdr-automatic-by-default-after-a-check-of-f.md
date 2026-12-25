---
id: 0140
title: Game HDR automatic by default, after a check of films and a real HDR screen
type: feature
status: new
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
`[hdr] mode` is off by default because cutscene frames once came out green (2026-11-21, `extras_state.cpp:51`). With it off, Windows Auto HDR stretches the SDR picture; the game's own HDR reads the real light above white (0136, Evidence 6).

## Repro
1.

## Expected / Actual
- Expected: a player with Windows HDR on gets the game's HDR without a setting.
- Actual: off until set in F1 or the launcher, and turning it on needs a restart.

## Evidence
- 0136's run 20261224-205216 (Event Theater, opening cutscene, HDR, no window): the pictures looked at are correct, no green frames. One cutscene, no real HDR screen.
- 0136, Evidence 8: the green frames may have been undecoded video frames, since fixed [guess].

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
1. The user looks at a film (video), a cutscene and the field with HDR mode Auto on their screen.
2. If all is well: `auto` as the default, launcher and F1 texts.

## Regression check
Film and cutscene pictures in HDR without a green frame (`film_0027.tt`, `event_theater_0026.tt` with `[hdr] mode=on`).
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-24 21:09: new
