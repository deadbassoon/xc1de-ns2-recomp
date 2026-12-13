---
id: 0017
title: A non-16:9 window or [xc1de] native_res turns off [upscale] render_quality
type: bug
status: new
severity: S3
area: gfx
found_in: dev@8f64d6b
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
Found while removing the XC2 leftovers (issue 0001). `xc1de_boot.cpp` sets `gfx::tuning().game_handles_render_quality`
("the game scales the 3D render itself, keep the NVN attachments at 1.0x") whenever `[xc1de] native_res > 0`, or when
`[xc1de] ultrawide` is not `off` and the window's aspect is outside 1.72..1.85 (21:9, 32:9, 16:10, ...). The code that
did that in-engine scaling was the XC2 port's `arm_native_res`, which hooked XC2's main and never armed on XC1 DE NS2
(issue 0001 deleted it). So on such a window `[upscale] render_quality` silently does nothing.

## Repro
1. `[gfx] window_width = 2560`, `window_height = 1080` (or a 16:10 size like 1920x1200), `[upscale] render_quality` set
   to anything but `console`.
2. Start: the log says `[upscale] render_quality handled in-engine by game module (NVN attachment scale 1.000)`; the 3D
   image is rendered at the full size whatever the quality.

## Expected / Actual
- Expected: render_quality scales the 3D render on any window shape (or the F1 page says it cannot).
- Actual: on a non-16:9 window (or with `native_res > 0`) the setting is ignored.

## Evidence
- `xc1de/src/xc1de_boot.cpp`: `xc1de_render_mode_claimed()` (kept by issue 0001 so its behaviour did not change in a
  cleanup) and the `game_handles_render_quality` store beside `resolve`/`install_backend` in `main`.
- `RT/src/gfx/nvn/nvn_gpu_texture.cpp` `quality_scales()`: returns 1.0 when the flag is set.
- `RT/src/gfx/play/play.cpp` ~437-503: the F1 page still writes `[xc1de] ultrawide`, `native_res` and `res_class`
  (runtime side of the same leftover).
- Proposed fix: drop `xc1de_render_mode_claimed()` and the store, and the F1/ini handling of `ultrawide` / `native_res`
  / `res_class` in play.cpp; check a 21:9 window's aspect is otherwise right (the XC2 port also patched the camera
  aspect there).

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
- 2026-12-11 11:18: new
