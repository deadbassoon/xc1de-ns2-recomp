---
id: 0121
title: Hand-run shader cache tools leave the next preload pack behind, which hides a repaired shader
type: bug
status: triaged
severity: S4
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
The runtime writes the next preload pack as `spirv.preload.pack.new` and renames it at the next start. Tools that replace shaders in the cache delete only `spirv.preload.pack` or nothing, so an older `.new` can bring the replaced shader back. Only when such a tool is run by hand: the launcher's own fill step adds shaders and replaces none.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence
From the review of the 0.0.4 merge (0114), [read in code]:
- `tools/run/fill-cache.ps1:77`, `tools/run/play.ps1:124` and `tools/shader/cache/build_cache.py:415` delete the pack only; `patch_ds_samplers.py` deletes neither.
- `drop_preload_pack` in `tools/setup/xc1de_setup.py:1346` deletes both: the rule to copy.
- Before 0.0.4 the launcher deleted both at every start, which hid this.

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
- 2026-12-23 12:24: new
- 2026-12-23 12:25: status new -> triaged
