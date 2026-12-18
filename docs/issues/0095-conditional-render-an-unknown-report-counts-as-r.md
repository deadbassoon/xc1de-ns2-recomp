---
id: 0095
title: Conditional render: an unknown report counts as "render"; the console counts it as 0 (check XC1DE use)
type: bug
status: wontfix
severity: S3
area: gfx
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
From the upstream scan of 2026-12-17 (docs/plans/upstream-scan-2026-12-17.md, section A8). The user asked (2026-12-17) for each to be confirmed
first and implemented only where it benefits XC1DE.

oakosb renderer audit §3.2-3.3 (XC3): `conditional_render_enabled` returns true when the counter word is unknown
(RT/src/gfx/nvn/nvn_replay.cpp:7247-7253); on the console a report from an unfinished submission reads as 0. XC3 gates clears
and draws with it: drawn/not-drawn flicker on alternate frames. Also samples-passed is written CPU-side as a placeholder (the
NS1 project's `61e8e00` writes it on the GPU). Possible link to 0073's "random black texture flickers".

Next action (confirm, then fix):
1. Confirm: does XC1DE use conditional render / SetRenderEnable at all, and how often is the counter unknown? A counter
   per 10 s in the log over a Colony 9 walk, a battle and the Gaur Plain cutscene.
2. If used with unknown counters: match the console (unknown = 0, or wait for the report) and A/B with the frame strip.
   If not used: wontfix with the counts.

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
  **Result: XC1DE does not use it.** Conditional render (SetRenderEnable with a report pair) 0 and plain render enable 0 in every 10 s line of both runs, so the unknown-counter question cannot arise, and 0073's black flickers do not come from here. **wontfix.**
- 2026-12-17 21:29: status triaged -> wontfix
