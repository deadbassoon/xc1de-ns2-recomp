---
id: 0087
title: Shadows alias heavily and vanish while walking (Colony 9, Armu)
type: bug
status: new
severity: S2
area: gfx
found_in: dev@480e7f8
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
User, 2026-12-16 ~11:05, installed dev@480e7f8 on defaults (own ini: `[gfx] shadow_scale = 4`, DLSS preset K, 3840x2160, 120 fps):
"still seeing some heavy aliasing and instability in some shadows. It's not the offset issue." Saved in Colony 9 with some Armu on the
right; walking forward shows the aliasing and a shadow disappearing. Related, not assumed the same: 0046 (shadow flicker / alias, the
resolve pass' half-texel terracing at shadow_scale 2/4, fix-ready) and 0061 (forward shaders that sample the cascades directly still use
console-size constants at shadow_scale 2/4, triaged). First split: does it show at `shadow_scale = 1`? Then 0061 vs a cascade / culling
cause (a shadow that vanishes is not aliasing).

## Repro
1. Fixture `shadow-armu-c9` (user's slot 3 = `bfsgame02`, captured 11:1x; slot 1 in the sandbox load menu): load, walk forward toward the
   Armu on the right. `agent-run.ps1 -Save shadow-armu-c9 -UserIni` (the user's shadow_scale 4), then `-Set gfx.shadow_scale=1` for the split.

## Expected / Actual
- Expected:
- Actual:

## Evidence

- [upstream scan 2026-12-17, docs/plans/upstream-scan-2026-12-17.md §C1] xc2 `92f85e0` hooks XC2's shadow cache manager
  (cascade resolution, splits, per-cascade bias) and its character shadow object (live RT resize, far range), and in replay adds
  slope/constant depth bias scaled by `1024 / extent` for square D16 depth-only passes when the cascades are scaled. We scale
  the textures (shadow_scale) but do not adapt the depth bias. XC2's addresses do not carry over; the design does: a candidate
  for the blocky edge at scale 2/4 and for widening the character shadow range (with 0061).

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
- 2026-12-16 11:11: new
- 2026-12-16 21:25: user: shadow resolution "console" (debug menu) + reload did not change the glitches nor the shadow behaviour; on 16d31b8 vertex explosions near the Armu too (issue 0089, suspected regression). Which shadow (Armu or other) still to answer.
- 2026-12-16 21:35: user: the shadow that is jagged and vanishes is the Armu's (matches the investigation: character-shadow map near the party, far Armu in the gap)
- 2026-12-17: upstream design reference added (xc2 92f85e0, depth bias scaled with the shadow map size)
- 2026-12-17: Issue review: part of group GFX-SHADOW with 0046 (part 1, resolve pass, merged) and 0061 (forward shaders at shadow_scale 2/4, first suspect). Scan C1 (xc2 live CSM / per-cascade bias / depth bias scaled by map size) and C2 (NVIDIA depth bias) have no issue yet: treat as a checklist here once the shadow_scale = 1 split is answered.
- 2026-12-18 (main session): first suspect 0061 cleared (wontfix): the one forward shader comparing against the cascades (fs 90c5f2462fd81f4f) has no map-size constants.
