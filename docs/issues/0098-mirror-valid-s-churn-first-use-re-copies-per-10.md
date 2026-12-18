---
id: 0098
title: mirror_valid_s churn: first-use re-copies per 10 s at the default 60 s (Cybermoon14 a30afe6)
type: chore
status: wontfix
severity: S4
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
From the upstream scan of 2026-12-17 (docs/plans/upstream-scan-2026-12-17.md, section B3). The user asked (2026-12-17) for each to be confirmed
first and implemented only where it benefits XC1DE.

Cybermoon14/xc3-ns2-recomp `a30afe6`, `c972e69`: `mirror_valid_s = 20` caused 3-78 MiB of first-use re-copies per 10 s
on XC3; raised to 120. Ours defaults to 60 (RT/src/gfx/nvn/nvn_gpu_pool.cpp:1207-1217). Their write-watch gap change
(`ww_gap_words` 256 -> 4) does not apply: our span coalescing already uses gaps <= 1 word (RT/src/mem/write_watch.cpp:533-540).

Next action (confirm, then fix):
1. Confirm from logs, no build: the `mirror_capture diag: first-use pages copied again` lines in the user's recent play
   logs (F:\Games\XB\work\logs\play-*.log): MiB per 10 s, and whether spikes line up with hitch lines.
2. If re-copies are material (more than a few MiB per 10 s, or on hitch frames): A/B 60 vs 120 on the perf route and
   change the default. Else wontfix with the numbers.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence
1. [log, 2026-12-17, main session] `mirror_capture diag: first-use pages copied again` per 10 s line, summed:
   - 2026-12-16/17 sessions (dev 16d31b8 / 480e7f8, 3-6 min each): play-1797524279 0.1 MiB total; play-1797523829 1.3 MiB
     (max 1.3 per 10 s); play-1797487379 2.1 MiB (max 1.2); play-1797484167 1.3 MiB (max 1.3).
   - 2026-12-09 long sessions (older build): play-1796883317 ~19 min, **716 MiB** total, max 11.8 MiB per 10 s;
     play-1796880581 ~35 min, **773 MiB** total, max 4.7 MiB per 10 s.
   Short recent sessions churn little; the long ones churn about XC3's range (3-78 MiB per 10 s). The re-copy cost shows only
   once pages age past 60 s, so a long-session measure on the current build is needed before deciding.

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
- 2026-12-17: log check: material churn in the 2026-12-09 long sessions (evidence 1)
- 2026-12-17: Issue review: upstream-scan confirm leg; same subsystem as 0073.
- 2026-12-17 (main session): **confirm step done from logs, no build** (all 1036 min of F:\Games\XB\work\logs\play-*.log with
  `first-use pages copied again` lines, capture on in all):
  - up to 2026-12-12 (10 long sessions, 15-245 min): 3.6-6.1 MiB per 10 s, nearly every 10 s window >= 4 MiB (6.2 GiB over the
    245 min session). Hitch lines mostly fell in such windows, but so did almost every window, so that says nothing.
  - from 2026-12-13 12:02 on (16-60 min sessions, 2026-12-13 .. 12-17): 0.01-0.05 MiB per 10 s (1.4-4.4 MiB per session), no 10 s
    window over 4 MiB except one, no hitch line in one.
  - The drop matches 6bd8727 (2026-12-13 11:16, issue 0035: `[xc1de] dynamic_res` holds the game's dynamic-resolution controller at
    its top rung). Probably the cause: the controller resizing render targets brought first-use copies of the pages behind them.
    Not proven by an A/B; `dynamic_res = console` would bring it back if so.
  - Raising `mirror_valid_s` 60 -> 120 has nothing left to save at today's defaults (~2 MiB per hour). **wontfix**; reopen if
    `dynamic_res = console` becomes a default or the re-copy lines climb again.
- 2026-12-17 21:15: status triaged -> wontfix
