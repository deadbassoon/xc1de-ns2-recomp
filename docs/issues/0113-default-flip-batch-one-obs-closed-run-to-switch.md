---
id: 0113
title: Default-flip batch: one OBS-closed run to switch on the verified speed-ups
type: chore
status: new
severity: S3
area: fps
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
Several speed-ups are verified in play but still default off; the decision (pending-user-decisions, 2026-12-17) is to switch them on
together in one OBS-closed A/B run, not one by one, once the user has room to test. This issue tracks that batch so the default flip
survives the closing of the issues that built them.

Candidates (each: the issue, its key, its state):
- 0050 `[memory] ww_hot_cold`, `vamm_run_reserve`: verified in play 2026-12-21 (5.9 h), resolved.
- 0108 `[xc1de] native_grass_cull`: verified in play 2026-12-21, resolved.
- 0075 `[xc1de] native_blend`: on in the user's ini for 5.9 h without trouble, but its `native_blend_check` run (0 calls differ) is still open.
- 0053 `[xc1de] job_wait`, `limiter_wait`; 0081/0083 `[nvn] replay_backend = thread` (0086 waits on it); `rec_async_end`; `XC1DE_ZIG_LEAN`:
  not yet verified in play.

Method: 0055's matrix (OBS and GameSentenceMiner closed, displays at the usual refresh): defaults vs all flipped, same route, 1% low and
hitch counts; then a one-line default change per key (code + `config/key-docs.tsv`) on one branch.

## Evidence
- Agreed 2026-12-23: the speed-ups that pass go **on by default, with an off switch for one release; then the switch is removed**. None of them is a menu item.
- The batch: pose blend, grass culling, memory tracking (`ww_hot_cold`, `vamm_run_reserve`), job waits; the threaded renderer stays a question of its own. The proof needs alternating runs (A/B/A/B), not one of each.
- Needs the user: OBS and GameSentenceMiner closed, about one sitting.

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
- 2026-12-21 16:28: new
