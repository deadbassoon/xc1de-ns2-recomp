---
id: 0008
title: Film oracle - compare presented films with an ffmpeg decode of the same file
type: feature
status: triaged
severity: S3
area: media
found_in: dev@8a37830
branch:
plan:
reports: []
soak:
---

## Summary
Tier 4a of [docs/TESTING.md](../TESTING.md). The game's pre-rendered films are files in its data: decoding the same file
with ffmpeg gives an exact reference for what the runtime should present (frames and timing) without any footage.
Independent of the other waves.

## Repro
n/a.

## Expected / Actual
- Expected: `tools/test/film-oracle.ps1 <film>` plays one film in an `agent-run` and reports matching frames, dropped /
  repeated frames, worst frame difference and audio/video sync.
- Actual: films are checked by eye.

## Evidence
- Film decoding: `docs/MEDIA.md`; `RT/src/media/` (`movie_vdec.cpp`, `video_codec.cpp`, `video_ffmpeg.cpp`, dav1d AV1);
  `NXRT_FILM_HASH` already fingerprints each decoded frame (`video_codec.cpp:1016`; becomes `[media] film_hash` in 0002);
  `NXRT_FILM_DUMP` dumps frames; `is_movie_playing()` (`RT/include/nxrt/movie_vdec.h:39`).
- The film files live in the romfs (`F:\Games\XB\game\romfs`); find which film the intro plays (log `movie:` lines).

## Root cause
n/a.

## Fix
1. Decode-level check (no game run): the runtime's decoder path vs ffmpeg on the file, frame hashes equal.
2. Presentation-level check: during an `agent-run` of the intro film, `[media] film_hash` per presented frame with its
   present time; compare the sequence with ffmpeg's (dropped / doubled frames, cadence at 60 and 120 fps).
3. Audio sync: film audio start vs first frame (log timestamps), within a tolerance.

## Regression check
The oracle itself; run on dev (PASS expected; any difference found is a new issue).

## Diagnostics added
None beyond the existing film keys.

## Verify steps
1. Read the report for the intro film; it should say what it compared and that it matched.

## History
- 2026-12-11 10:50: new (foundation plan, T-2); triaged
- 2026-12-17: Issue review: also the check for 0100 (NVIDIA Vulkan Video garble).
