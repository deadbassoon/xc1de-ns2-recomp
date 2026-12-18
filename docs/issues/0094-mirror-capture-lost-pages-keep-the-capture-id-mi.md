---
id: 0094
title: Mirror capture: lost pages keep the capture id; mirror_destroy purges g_cap_wr/g_cap_wb (hardening, Cybermoon14 port)
type: chore
status: wontfix
severity: S4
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
From the upstream scan of 2026-12-17 (docs/plans/upstream-scan-2026-12-17.md, section A7). The user asked (2026-12-17) for each to be confirmed
first and implemented only where it benefits XC1DE.

Cybermoon14 `85f6c55`. Ours: the lost-page check `mirror_alive(l.first, l.first->cap_id)` (RT/src/gfx/nvn/nvn_gpu_pool.cpp:2094)
reads the id through the pointer it is validating (a reused address passes, a freed one is read); `lost`
(nvn_gpu_pool.cpp:1960-1966) does not store the id, `CapRun` does. `mirror_destroy` (nvn_gpu_pool.cpp:2645-2674) does not
erase `g_cap_wr`/`g_cap_wb` entries of the mirror. The scan found no live path to a wrong result (destroys deferred past the
reserved serial, `capord::excluded` keeps `serial > done`, nvn_capture_order.h:37-41).

Next action (confirm, then fix):
1. Confirm by reading: can a destroyed mirror's address be reused while a `lost` entry or a g_cap_wr/wb entry for it is
   alive? Write the answer with file:line.
2. Implement: store the cap id in `lost` and compare against it; purge the maps in `mirror_destroy`. Small, unit-testable.
   Lands after the 0073 form B leg (same file).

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
- 2026-12-17: Issue review: upstream-scan confirm leg; same subsystem as 0073.
- 2026-12-17 (main session): **confirm step 1 done by reading (dev@91bdbd1): no live path; wontfix.**
  - `mirror_destroy` (nvn_gpu_pool.cpp:2645) has one caller, `pool_gpu_destroy` (:608), reached through `gpu::destroy_pool_gpu`
    (nvn_gpu.cpp:1631-1634) = `defer_destroy`: off the render thread it records the reserved serial (nvn_gpu.cpp:741-748);
    `drain_pending_destroy` re-keys it to max(that, the serial being recorded) (:188-196), and `retire` runs it only once the GPU
    has completed that serial (:204-208), on the render thread.
  - `lost` (nvn_gpu_pool.cpp:2093-2094): a capture is completed when its submission is recorded, which is before the destroy can
    run, so `l.first` is never a deleted mirror when it is read; the id-through-the-pointer read has no live path.
  - `g_cap_wr` (render thread): at destroy time every entry of the mirror has serial <= done; `capord::excluded` keeps only
    `serial > done` (nvn_capture_order.h:36-41), and a later capture's `done` is at least that, so a stale entry cannot exclude
    bytes of a new mirror at the same address. `g_cap_wb` is cleared at every submission's end (nvn_gpu_pool.cpp:2195).
  - The only immediate destroys are `!g` and pool_shutdown (nvn_gpu_pool.cpp:588): no capture is in flight then.
  - Porting it would add fork diff with no behaviour change. Reopen if destroys stop being deferred past GPU completion.
- 2026-12-17 21:23: status triaged -> wontfix
