---
id: 0135
title: Satorl Marsh: climbable vines flicker, and a faint box pattern in their shadows while climbing
type: bug
status: triaged
severity: S3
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
User, 2026-12-24, installed dev 7dcdf92: in Satorl Marsh, in front of climbable vines, **the vines flicker**, and while climbing them there is **a weird, rather subtle box effect in the
shadows of the vines**. Two symptoms, perhaps two causes. Saved on the spot as fixture `satorl-vines`.

## Repro
1. `agent-run.ps1 -Save satorl-vines -Script tests\tt\fixture_slot1.tt -UserIni -Seconds 150`: loads in front of the vines (not run yet: the user was playing).
2. Look at the vines standing still: flicker.
3. Walk forward to climb: boxes in the vines' shadows.

## Expected / Actual
- Expected: steady vines; shadows with soft, even edges.
- Actual: the vines flicker; a faint pattern of boxes in their shadows, seen while climbing.

## Evidence
- Fixture: load-menu slot 3 (`bfsgame02`, saved 10:20:13), checked byte for byte against the save; map `ma0501`. In the fixture it is slot 1.
- User's settings: 3840x2160, 120 fps, DLSS preset K, `[gfx] shadow_scale = 4`, `grass_distance = 4`, `grass_dense_max = 2.5`, ambient occlusion, reflections and bloom as the console.
- Log `work\logs\play-1798135677.log`: no error; steady (mean 116 fps, presented 1% low 114.8) in the last 10 s window before the save, so it is not a frame-rate problem.
- The rules that adapt shadow filters to larger maps are active in that session (`tex_scale_floats: patched fs a299a459..., 477de85c..., ef5a5055...`; 0046, 0061). About 16 other shaders that
  read the shadow maps were left out on purpose (docs/re/misc.md); whether one of them draws the vines is not known.
- Not known: whether it was there before today's build, and whether the console has it.

## Root cause
Unknown. Guesses to separate, most likely first:
- Boxes: (a) a vine or character shader that filters the 4x shadow maps with console constants (as 0046 and 0061 were); (b) ambient occlusion, drawn at a lower resolution; (c) the console's own look.
- Flicker: (a) thin cut-out leaves that move, handled badly by DLSS (no or wrong motion vectors); (b) the vines' shadows on themselves switching on and off (0046: foliage);
  (c) the picture size or DLSS mode changing (0022, 0068): the log would show it.

## Fix
Next, all windowless and from the fixture:
1. Standing still, `-Strip 1`: does the scan count the flicker, and does the log show a DLSS mode change?
2. One change at a time, with a repeat of the first state as the control (`live_slot1.tt`, `live.py`, `compare.py`): ambient occlusion off, reflections off, grass x1; in runs of their own
   `gfx.shadow_scale=1`, another upscaler, 60 fps.
3. A script that walks into the vines and climbs, with shots; the same steps for the boxes.
4. If shadow_scale 1 removes the boxes: a frame trace, find the shader that draws the vines and compare its constants with the rows in `kShadowResolveRules` (`xc1de/src/features/gfx_ns2.cpp:2075`).
5. If nothing of ours removes them: the same place in Lichii (0117) tells whether the game does it by itself.

## Regression check
To be written with the fix: the flicker count of the strip at a standstill, and the box pattern in a climbing shot, before and after.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
1. Load the save in Satorl Marsh in front of the vines: they stand steady.
2. Climb them: no boxes in their shadows.

## History
- 2026-12-24 10:22: new
- 2026-12-24 10:23: status new -> triaged
