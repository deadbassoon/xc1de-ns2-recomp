---
id: 0046
title: Shadows flicker and alias (tree shadows, the player's shadow redraws) at some angles
type: bug
status: in-progress
severity: S3
area: gfx
found_in: dev@55194a0
branch: feature/shadow-flicker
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
User, 2026-12-14, dev@55194a0, own display only (cannot say whether it shows elsewhere): shadows flicker and alias. Seen on
tree shadows and on Shulk's own shadow standing in Colony 9 by day, which looks re-rendered, similar to issue 0022's flicker.
Not constant; more noticeable at certain camera angles.

## Repro
1. Colony 9, daytime, stand still near trees; turn the camera slowly through a few angles; watch the tree shadows and the
   player's shadow. User settings (nxrt.ini): `fps = 120`, `shadow_scale = 4`, `cloud_shadows = console`, `upscaler = dlss`,
   `[upscale] render_quality = native`, `lock_render_size = 1`, draw 4, grass 4.

## Expected / Actual
- Expected: stable shadow edges, as on the Switch 2.
- Actual: shadow edges shimmer / alias; the player's shadow seems redrawn now and then.

## Evidence
- 0022's cause was the game's dynamic-resolution swing at 120 fps + shadow_scale 4 turned into DLSS mode changes; fixed by the
  ladder lock (dev has 9c41a04). Is any of that swing left (log `gfx:` resolution / ladder lines), or is this the shadow map itself?
- Leads [guess]: shadow_scale 4 (E5, `[gfx] shadow_scale`, nvn_gpu_texture.cpp: square power-of-two depth targets scaled) without
  the matching texel-snapping / filter-radius scale the game expects (shadow edge crawl as the camera moves); cascade switching
  at angles; DLSS reacting to shadow edges without motion vectors for them; cloud shadows. A/B: shadow_scale 1 vs 4, fps 60 vs
  120, DLSS vs TAAU/bilinear, same camera.

## Root cause
Unknown.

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
- 2026-12-14 10:28: new
- 2026-12-14 (main session): filed from the user's report; status triaged, next: investigate (xc1de-investigator): reproduce in a
  sandbox (Colony 9 by day, shots/short capture while turning), A/B the leads in Evidence, find the cause, propose a fix with
  file:line. Consider perf cost of shadow_scale 4 at 120 fps while there.
- 2026-12-14 10:29: status new -> triaged
- 2026-12-14 10:29: status triaged -> in-progress; branch  -> feature/shadow-flicker
