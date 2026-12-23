---
id: 0120
title: Films: pictures can repeat or go missing when the hardware decoder hands over to the CPU
type: bug
status: triaged
severity: S3
area: media
found_in: dev@3a56b98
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
When the hardware movie decoder fails in the middle of a film, the CPU decoder catches up from the last key frame (upstream dc2a5d3, in 0.0.4). Two gaps in that: some pictures can be shown a second time, and after a restart of the film on the same decoder pictures can be dropped. Better than before 0.0.4 (blocky pictures), so not a reason to hold the merge.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence
From the review of the 0.0.4 merge (0114), [read in code], `runtime/src/media/video_codec.cpp`; never seen in play:
- Line 798: only pictures that come out during the catch-up are compared with `hw_last_pts`. dav1d (`max_frame_delay = 0`, several threads) can hold the last
  ones back, and they come out unfiltered with the next packet.
- Line 307 and `flush_decoder` (1284): a flush does not reset `hw_last_pts` or the kept packets, so after a loop or a seek back every caught-up picture
  counts as already shown.

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
Proposed: keep the filter on for all CPU output until a newer picture arrives; reset `hw_last_pts` and the kept packets in `flush_decoder`. Upstream code: a candidate for a PR.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-23 12:24: new
- 2026-12-23 12:25: status new -> triaged
