---
id: 0033
title: F1 Advanced graphics: list only verified options, rename the section
type: chore
status: in-progress
severity: S3
area: ui
found_in: next@bf09733
branch: feature/gfx-options-verified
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
The user (2026-12-13): the F1 'Advanced graphics' page should only list options known to work. Known working: shadow resolution. Reported not working: screen-space reflections 'etc.', draw and grass distance (issue 0032). Rename the section: 'Xenoblade: beyond the console' is hacky; call it 'Advanced graphics'.

## Repro
1. F1 -> Graphics: the game's section lists 11 options under 'Xenoblade: beyond the console'.

## Expected / Actual
- Expected: a section 'Advanced graphics' with only verified options.
- Actual: all 11, some with no effect.

## Evidence
- Options (xc1de/src/features/gfx_ns2.cpp ~940-1020): shadow_scale, transparency_res, ambient_occlusion, ssr, bloom, god_rays, post_aa, draw_distance, lod_distance, grass_distance, cloud_shadows.
- Title: gfx_ns2.cpp:1046-1047 (zh/en); launcher/src/pages/settings.js:87 (comment) and the launcher's graphics section title/strings.

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
next: fix. Show only shadow_scale on the F1 page and in the launcher's graphics section; the others stay readable as ini keys (documented as unverified) so they can be tested and re-added one by one once the user confirms each. A single `verified` flag per option in the table, not deleted code. Title: en 'Advanced graphics', zh '高级画面'. Port the same change to pr/xc1de-graphics-options and pr/xc1de-map-distances later (they are held for upstream anyway); note that in issue 0028.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-13 09:05: new
- 2026-12-13 09:06: status new -> triaged
- 2026-12-13 09:06: status triaged -> in-progress; branch  -> feature/gfx-options-verified
