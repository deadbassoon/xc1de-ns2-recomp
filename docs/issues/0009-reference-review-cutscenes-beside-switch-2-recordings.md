---
id: 0009
title: Reference review - our cutscene frames beside existing Switch 2 recordings
type: feature
status: triaged
severity: S4
area: gfx
found_in: dev@8a37830
branch:
plan:
reports: []
soak:
---

## Summary
Tier 4b of [docs/TESTING.md](../TESTING.md): a **review aid, never a pass/fail**. There is no capture card; references
are existing recordings (cutscene compilations) the user keeps locally: compressed, edited, at unknown settings. The
tool puts our frames next to the console's, worst-looking first, so the user can spot and file problems that are not
obvious from playing (missing effects, tone mapping, LOD, UI layout). Polish priority: after 0007 (determinism,
probes) and 0006 (the Report/issue flow its "file issue" links feed).

## Repro
n/a.

## Expected / Actual
- Expected: `tools/test/ref-review.ps1 <cutscene>` writes an HTML page of frame pairs ranked by difference.
- Actual: comparison by eye against videos.

## Evidence
- Real-time cutscene flag: `main+0xedf1a0` bit 0 (logged as "real-time cutscene starts/ends").
- Getting to a cutscene: no scene jump exists; check whether the game has a cutscene replay mode, else save fixtures
  just before chosen cutscenes + a script trigger (0007's tooling).
- `F:\Games\XB\work\refs\` for the user's recordings (never committed).

## Root cause
n/a.

## Fix
1. Our side: a debug key that, during a real-time cutscene, saves every Nth presented frame with its time since the
   cutscene started, under a console-reference preset (`-Set` of console resolution, LOD/grass/draw distance 1, shadows
   1x, effects `console`, cutscene fps 30): no screen-capture noise.
2. Alignment: scene-cut detection on both sequences (ffmpeg `scdet` or frame differences), match the cut sequences,
   then sample frames inside each shot by relative time; resize both to 640x360, crop letterboxing.
3. Scores, kept separate: structure (SSIM / edge maps on normalised luma) and colour (histogram distance, mean/contrast
   difference, loose).
4. HTML page (local file): pairs sorted by score, both scores shown, a "file issue" link per pair that pre-fills
   `issue.ps1 new -Area gfx` with both frames' paths.
5. Prototype on 2 cutscenes the user picks; report in this issue what it catches and what is noise.

## Regression check
n/a (review tool). Its own check: a frame pair with an effect forced off ranks above unchanged pairs.

## Diagnostics added
The cutscene frame-dump key (debug key, documented).

## Verify steps
1. Run it on one cutscene; the page loads; the top-ranked pairs are worth a look.

## History
- 2026-12-11 10:50: new (user request 2026-12-11; no capture card, so a polish/review step, not correctness); triaged
