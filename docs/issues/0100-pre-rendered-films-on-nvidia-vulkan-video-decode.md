---
id: 0100
title: Pre-rendered films on NVIDIA: Vulkan Video decode can give garbled frames (xc2 #206); cuda as fallback
type: bug
status: wontfix
severity: S3
area: media
found_in: dev@76f238b
branch:
plan: docs/plans/upstream-scan-2026-12-17.md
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
From the upstream scan of 2026-12-17 (docs/plans/upstream-scan-2026-12-17.md, section D (xc2 #206)). The user asked (2026-12-17) for each to be confirmed
first and implemented only where it benefits XC1DE.

weile10000/xc2-ns2-recomp issue #206: garbled pre-rendered films on NVIDIA with `hwdec_backend = vulkan`; corrupt frames,
not a crash, so the hwdec guard does not catch them; workaround `[media] hwdec_backend = cuda`. Ours tries Vulkan Video
first on NVIDIA (RT/src/media/video_ffmpeg.cpp:40-60). The user's GPU is an RTX 4090.

Next action (confirm, then fix):
1. Confirm: play the Event Theater film(s) in the sandbox (fixture film-0027) with the default and with
   `media.hwdec_backend=cuda`; compare frames (strip or shots) and decode time; check the user's logs for the backend used.
2. If Vulkan decode shows corrupt frames or no benefit over cuda: make cuda the NVIDIA default (keep vulkan selectable).
   Else wontfix with the comparison. Related: 0027.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence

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
- 2026-12-17: filed from the upstream scan, triaged (confirm before implementing)
- 2026-12-17: Issue review: the film oracle (0008) is the natural check for this (decode the same file with ffmpeg, compare with what the NVIDIA Vulkan Video path presents).
- 2026-12-17 (main session): **confirm step done: no corruption on the RTX 4090; wontfix.** The user's play logs decode the films
  as AV1 on Vulkan Video (`auto` ladder). Two runs of the Event Theater film (fixture film-0027, `tests\tt\film_0027.tt -Seconds 440
  -DebugMode -Set xc1de.fps=120,nvn.film_slot_trace=1,media.hwdec_backend=<auto|cuda>`, dev c8c6679 DLL; runs
  F:\Games\XB\work\sandbox\film-0100\runs\20261217-213022 Vulkan Video, 20261217-213635 CUDA/NVDEC): the Y-plane hash of every decoded
  picture (`nvn.film read #k`) is equal in order for all 883 frames both runs hashed (818 distinct; the CUDA run hashed 2 more at the
  end). AV1 decode is bit-exact, so any garbling in the Vulkan path would have shown as a differing hash. First picture 201 ms
  (Vulkan) vs 187 ms (CUDA) after the first packet; no hitch line during the film in either run. Keep `vulkan` first on NVIDIA; the
  xc2 #206 report may be another driver or GPU: reopen with a log if a film garbles here. This hash comparison is a cheap oracle for
  issue 0008 (film oracle) on any later decoder change.
- 2026-12-17 21:44: status triaged -> wontfix
