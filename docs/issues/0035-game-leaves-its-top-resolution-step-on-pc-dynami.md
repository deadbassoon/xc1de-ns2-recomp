---
id: 0035
title: Game leaves its top resolution step on PC; dynamic_res=off settles at 87.5%
type: bug
status: in-progress
severity: S2
area: graphics
found_in: next@bf09733
branch: feature/render-hold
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
XC1 DE NS2's own dynamic resolution steps the 3D size down (1280x720 -> 1216x684, 1120x632, 1024x576, 960x540) when its frame
timing says it is late. On PC at 120 fps with gfx.shadow_scale 4 it swings about once a second on an RTX 4090 that has headroom.
The runtime hides the steps by drawing them at the top step's size ([upscale] lock_render_size / any render_quality but console),
but it cannot lock 960x540 (same size and format as the game's half-size effect targets), so that step reaches DLSS at 1080p and
the picture softens briefly (issue 0022's remainder after the 0031 fix). Goal: the game holds its top step on PC, so the lock has
nothing to hide. The user asked for this (2026-12-13).

## Repro
1. 120 fps, shadow_scale 4, DLSS, render quality native; Colony 9 (fixture `field-0022`, script in issue 0022; or perf_rotate.tt).
2. Log: rung changes (the `DLSS: mode` / render-size lines; with the 0031 fix the mode no longer flips, so watch the render sizes).

## Expected / Actual
- Expected: one render size for the whole session (top step), with dynamic_res=off or a new switch.
- Actual: `[xc1de] dynamic_res = off` (sets red_Auto=off in lib_nx.ini) only partly helps: the swing runs ~17 s after the area
  entry, then settles on the 87.5% step (1120x632), not the top. `[upscale] pin_render_size` (experiment, HANDOVER 95) did not
  stop it either (issue 0022's runs).

## Evidence
- Issue 0022 (Root cause, runs with dynamic_res=off and pin_render_size=1) and 0031 (ladder lock, temporal_dlss mode rule).
- Code: xc1de/src/features/gfx_ns2.cpp (dynamic_res -> lib_nx.ini), RT/src/services/fs.cpp (pin_render_size, pin_scale_field,
  scan_render_size), RT/src/gfx/nvn/nvn_gpu_texture.cpp (ladder lock), config/keys.tsv rows for these keys.

## Questions for the investigation
1. What does red_Auto=off actually do in the game (which code reads it; why does it settle on 87.5% after ~17 s)? Are there more
   lib_nx.ini / game settings for the dynamic-resolution target (min/max scale, the frame-time target)?
2. What does the game's controller measure (CPU frame time, GPU timestamp queries the runtime answers, a vsync count)? At 120 fps
   is its budget 8.3 ms or still the console's 16.7/33.3 ms? A wrong answer from the runtime (e.g. a GPU-time query) may be the
   real cause.
3. The smallest reliable way to hold the top step: an ini value, a patched scale field, a hook on the controller, or answering
   its timing query honestly. Prefer what works for upstream too (upstream offers render_quality and console defaults).

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
next: investigate (xc1de-investigator), then fix. Base: feature/next-perf (0031 fix + Streamline in the sandbox).

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-13 10:57: new
- 2026-12-13 10:58: status new -> triaged
- 2026-12-13 10:58: status triaged -> in-progress; branch  -> feature/render-hold
