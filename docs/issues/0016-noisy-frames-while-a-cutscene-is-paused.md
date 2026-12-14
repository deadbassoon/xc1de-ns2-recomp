---
id: 0016
title: Noisy, shimmering frames while a cutscene is paused
type: bug
status: in-progress
severity: S3
area: gfx
found_in: dev@2b8dbda
branch: feature/paused-shimmer
plan:
reports: []
soak:
---

## Summary
Seen 2026-12-09 at 60 and 120 fps alike (TODO-XC1DE.md known issues): with a cutscene paused, the frozen background
shimmers and pulses, distant areas turn noisy, textures flicker on random background polygons.

## Repro
1. Play a real-time cutscene, pause it, watch the background.

## Expected / Actual
- Expected: a still picture.
- Actual: shimmer, noise, flicker.

## Evidence
Swapping `[dlss] upscaler` live (`dlss`, `taau`, `bilinear` through `[dlss] hot_file`) shows it is in the game's
rendered frames: `bilinear` (no history) is the noisiest; the temporal upscalers only hide part of it.

## Root cause
Unknown. Suspects: per-frame noise / dither / jitter that should freeze while paused; the GPU reading data the game is
already rewriting (`[nvn] present_ahead` / `mirror_capture`).

## Fix

## Regression check
A testtools scenario (0007) pausing a cutscene and comparing two shots 60 frames apart (should be near-identical).

## Diagnostics added

## Verify steps
1. Pause a cutscene: the picture stays still.

## History
- 2026-12-09: noted in TODO-XC1DE.md
- 2026-12-11 10:50: converted to an issue (triaged); next action: investigate
- 2026-12-14 00:53: status triaged -> in-progress; branch  -> feature/paused-shimmer
