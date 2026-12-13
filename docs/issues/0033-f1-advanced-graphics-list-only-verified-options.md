---
id: 0033
title: F1 Advanced graphics: list only verified options, rename the section
type: chore
status: resolved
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
All 11 options were listed regardless of whether they were confirmed to work (gfx_ns2.cpp kGfxOptions); the section title was a placeholder.

## Fix
`xc1de/src/features/gfx_ns2.cpp`: `kGfxVerified[]` (one flag per option, same order); `game_play_table()` hands the F1 page only the verified ones (only shadow_scale). Title: en "Advanced graphics", zh "高级画面". The options stay in the table and their ini keys still work (unverified; set the flag to true once confirmed). Launcher: `UNVERIFIED` list in `launcher/src/pages/settings.js` filters the fields of the graphics section; section title in `locales/en.js` is "Advanced graphics". Port to pr/xc1de-graphics-options and pr/xc1de-map-distances is a later step (note for issue 0028).

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->
`tools/ci/check.ps1` section 6: the options flagged true in `kGfxVerified` must equal the launcher's non-`UNVERIFIED` ids. Before/after: with the launcher filter but ssr flagged true the check printed `FAIL: gfx options: F1 page lists [shadow_scale, ssr] but the launcher lists [shadow_scale]`; with the fix `check: ok`. (The check did not exist before the change; the F1 page count itself is visual: manual-checklist gfx row.)

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->
None.

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1. Install, press F1 -> Graphics: the section is called "Advanced graphics" and lists only Shadow resolution.
2. Open the launcher Settings: the Advanced graphics card lists only Shadow resolution.

## History
- 2026-12-13 09:05: new
- 2026-12-13 09:06: status new -> triaged
- 2026-12-13 09:06: status triaged -> in-progress; branch  -> feature/gfx-options-verified
- 2026-12-13: implemented on feature/gfx-options-verified; port to pr/xc1de-graphics-options and pr/xc1de-map-distances later (note in 0028)
- 2026-12-13: build + check.ps1 pass; the 60 s agent-run smoke is pending: the user's game was running (agent-run refused for ~10 min). Run it, then set fix-ready.
- 2026-12-13 11:15: status in-progress -> fix-ready
- 2026-12-13: smoke PASS at 136c7bc (F:\Games\XB\work\sandbox\gfx-options-verified\runs\20261213-111412: 116.0 fps, 0 errors); fix-ready.
- 2026-12-13: the user verified bloom and ambient occlusion in game: both are listed in F1 Advanced graphics and the launcher (kGfxVerified, UNVERIFIED).
- 2026-12-13: user verified on the installed build next @ 70be97c (INSTALLED.txt): "Looks good" (120 fps steady, no grass/background pulse, F1 Advanced graphics). Resolved by the user.
- 2026-12-13 12:42: status fix-ready -> resolved
