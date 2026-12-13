---
id: 0022
title: Distant backgrounds and grass flicker as if re-rendered constantly
type: bug
status: resolved
severity: S2
area: gfx
found_in: dev @ 9fbcffa
branch: feature/next-perf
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
Reported by the user 2026-12-11 on dev @ 9fbcffa: far-away backgrounds and grass look like they are re-rendered constantly, giving a flicker. Seen before this install ("still"), so not a regression of the 0001-0005 wave.

## Repro
Field, look at distant terrain/props and grass; most visible while still or panning slowly.

## Expected / Actual
- Expected: distant geometry is stable, like the Switch 2.
- Actual: shimmer/flicker on distant backgrounds and grass.

## Evidence
User settings at report (F:\Games\XB\nxrt.ini): 120 fps, DLSS preset K, sharpness 0.65, render_quality native, draw_distance 4, grass_distance 4, ssr console, post_aa console.
Hypotheses to separate with the dev panel A/B pin (F6), one at a time:
1. LOD swapping or dithered LOD fades at the scaled distances ([xc1de] draw_distance / lod_distance / grass_distance = 4, features/gfx_ns2.cpp section 5): try 1.
2. Temporal instability of DLSS on dithered fades / alpha-tested grass: try upscaler off (or FSR), and preset change.
3. 120 fps pacing vs the game's 30/60 Hz LOD or animation updates: try fps 60.
4. Depth precision at far range (z-fighting): check whether flicker is between two surfaces.
5. Pool mirror / texture re-upload of far LOD textures (nvn tex events): trace_tex_events in the region.

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
Next action: xc1de-investigator. Start from a save fixture in a field with distant terrain; agent-run screenshots at fixed frames (@shot) with each A/B setting and compare frame-to-frame differences in the distant region.

Fixed on feature/next-perf with issue 0031 (same root cause, found on feature/grass-flicker 04f5b8c): the ladder lock no longer
makes 1120x632 3840x2167, so the rung swing at 120 fps + shadow_scale 4 no longer re-creates DLSS (no ~30 ms frame, no history
reset). Measured with this issue's check (field-0022): 58 -> 0 mode changes in the steady window, 18-24 -> 0-1 long frames per 10 s
(0031's Regression check). Not done: locking the 960x540 rung (fix 2): it is told apart from the 1080p half-res targets only by the
creating call site (0031 Fix); the input is still 1920x1080 while the game sits on that rung. Verify decides if that still shows.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
1. Same spot as reported: distant backgrounds and grass are stable while standing still and panning.

## History
- 2026-12-11 15:41: new
- 2026-12-13: the user, on next @ bf09733: still present; must be understood before the upstream PRs are offered.
- 2026-12-13 10:44: status triaged -> fix-ready; branch  -> feature/next-perf
- 2026-12-13: user verified on the installed build next @ 70be97c (INSTALLED.txt): "Looks good" (120 fps steady, no grass/background pulse, F1 Advanced graphics). Resolved by the user.
- 2026-12-13 12:42: status fix-ready -> resolved
