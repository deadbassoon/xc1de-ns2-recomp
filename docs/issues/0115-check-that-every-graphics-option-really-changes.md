---
id: 0115
title: Check that every graphics option really changes the picture
type: bug
status: in-progress
severity: S2
area: gfx
found_in: dev@3a56b98
branch: feature/gfx-options-check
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
The user reports (2026-12-23) that some graphics options in the debug menu do not work, reflections for example. Check every option (F1 and dev panel) for a real change in the picture, at boot and live, and fix or drop the ones without one.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence
- The game's own lib_nx.ini has godray, AntiAliasing, ssr, tssao, bloom, shadowCloud and TransReduction on, so each option's other state should differ from the console's.
- [read in code] The live path only proves that bytes are written into the settings object and the post-effect slot (`gfx_ns2.cpp`, `write_switch`), not that the picture changes.
- [read in code] A script's `@config` calls `config_set` only (`tt_runner.cpp:490`), never `option_saved`: a scripted live change of ssr / god_rays / bloom / ambient_occlusion / post_aa does nothing.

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
1. (after the fix) F1 > Advanced graphics: each listed option changes the picture as its text says.
## History
- 2026-12-23 10:40: new
- 2026-12-23 10:43: status new -> in-progress; severity S3 -> S2; area  -> gfx; branch  -> feature/gfx-options-check
