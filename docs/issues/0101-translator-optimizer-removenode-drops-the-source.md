---
id: 0101
title: Translator: Optimizer.RemoveNode drops the sources of an atomic/call with an unused result (NS1 xc3 patch 0002)
type: bug
status: in-progress
severity: S4
area: gfx
found_in: dev@76f238b
branch: feature/translator-removenode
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
From the upstream scan of 2026-12-17 (docs/plans/upstream-scan-2026-12-17.md, section A6). The user asked (2026-12-17) for each to be confirmed
first and implemented only where it benefits XC1DE.

oakosb `bab9a7a` ports the Switch 1 xc3-recomp translator patch 0002: `Optimizer.RemoveNode` must not strip the sources of
a side-effecting call/atomic whose result is unused. Ours has no such guard (tools/shaders/harness/translator/
ampere-no-bindless-to-array.patch). We have xc2 #15's `CanPropagate` and an equivalent of 0006 (`spirv_init_outputs`).

Next action (confirm, then fix):
1. Confirm without re-translating the cache: does any XC1DE shader have an atomic or call with an unused result? (Scan
   the guest shader binaries / translator IR dump in a scratch copy; never write into F:\Games\XB\shader_cache.)
2. If any: port the guard; new translations only (the cache is append-only), decide with the user how affected entries are
   replaced. If none: wontfix with the scan.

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
- 2026-12-17 10:17: status triaged -> in-progress; branch  -> feature/translator-removenode
