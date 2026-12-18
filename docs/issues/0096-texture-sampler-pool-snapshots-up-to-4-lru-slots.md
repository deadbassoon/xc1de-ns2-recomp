---
id: 0096
title: Texture/sampler pool snapshots: up to 4 LRU slots instead of one (xc3 dd560e1)
type: feature
status: wontfix
severity: S3
area: fps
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
From the upstream scan of 2026-12-17 (docs/plans/upstream-scan-2026-12-17.md, section B1). The user asked (2026-12-17) for each to be confirmed
first and implemented only where it benefits XC1DE.

MorpheusCode117/xc3-ns2-recomp `dd560e1` (from oakosb `8d09d1d`): XC3 switches texture pool about twice a frame, so the
single `TpoolSnap`/`SpoolSnap` slot re-copied ~21,500 entries each time. 4 LRU slots: full resyncs 14,893 -> 2, pool sync
14.2% -> 0.3% of the render thread, replay 14.75 -> 13.85 ms/frame. Ours: one slot (RT/src/gfx/nvn/nvn_replay.cpp:1786-1800).

Next action (confirm, then fix):
1. Confirm: count `TpoolSnap::sync` / `SpoolSnap::sync` full resyncs per 10 s (and their time) on the perf route
   (tests/tt/perf_rotate.tt, Colony 9) and in a battle. If XC1DE does not alternate pools: wontfix with the numbers.
2. If it does: port the 4-slot LRU; A/B render-thread time with agent-run (OBS closed or noted).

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
- 2026-12-17 (main session): **confirm step done.** Counters on branch feature/upstream-confirm (not merged: a probe for these confirm steps only; [nvn] replay_stats lines `pool snaps/frame` and `confirm 0093/0095`). Runs at 116 fps, DLL 85899a3 + counters: Colony 9 perf route (`-Save film-0027 -Script tests\\tt\\perf_rotate.tt -Seconds 260 -DebugMode -Set xc1de.fps=120,nvn.replay_stats=1160`, run F:\\Games\\XB\\work\\sandbox\\upstream-confirm\\runs\\20261217-212325, 17 ten-second lines incl. the area load and PERF_MEASURE) and the Gaur Plain cutscene (`-Save cutscene-glitch -Script tests\\tt\\cutscene_glitch_0073.tt -Seconds 190`, run 20261217-212645, 14 lines).
  **Result: no pool switching in XC1DE.** Texture and sampler snapshots: one full copy at start (38 texture / 4 sampler entries), then 0.00 full resyncs and 0.00 pool switches per frame in every line of both runs; partial updates <= 1.5 per frame (<= 8 entries), <= 0.007 ms/frame. XC3's case (two texture pools alternating, ~21,500 entries per switch) does not occur. **wontfix.** Not covered: a battle (no battle script yet); reopen if a battle run shows pool switches.
- 2026-12-17 21:29: status triaged -> wontfix
