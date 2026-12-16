---
id: 0078
title: MT replay A1: Rec recorder for the draw path, inline and loopback modes (no threads)
type: feature
status: in-progress
severity: S3
area: fps
found_in: dev@75edcb6
branch: feature/rec-inline
plan: docs/plans/mt-replay.md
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
Step A1 of `docs/plans/mt-replay.md` (read "Design: Stage A", "Steps" A1-A2, "Gate G0 result" and the 2026-12-16 status line first;
0051 is the plan issue, 0076 the `[nvn] rec_hash` probe now in dev). Gate G0 said GO (driver share 35-38 % of the replay,
1.3-2.1 ms a frame, is what Stage A moves off the render thread).
Scope:
1. `Rec`: the object the replay records through instead of `vkCmdX(F->cb, ...)` for the draw path named in the plan (`begin_draw`,
   `ensure_pass`, `end_pass`, `set_dynamic_state`, `bind_sets`, the `do_draw_*` functions, clears) in
   `third_party/fefw-recomp/runtime/src/gfx/nvn/nvn_replay.cpp`. Fixed-layout records (id + arguments, pointer arguments copied
   behind them), the format A2's queue will carry.
2. `[nvn] replay_backend = inline | loopback` (default `inline`). `inline` forwards to `vkCmdX` at once: same calls, same order as
   today. `loopback` (debug key in `kDebugKeys`) encodes every record into a buffer and plays it from there on the same thread at
   once (or at the next sync point): it exercises the encoder/decoder with no threads. `thread` is A2, not here.
3. Unconverted sites stay direct; give `Rec` the `sync()` entry point (a no-op in these two modes) and call it at every site that
   touches `F->cb` directly, so A2 only has to make it real. List the sites in the issue.
Guards (0076 found no cross-run determinism, so no byte-equality across builds):
- In-run equality, loopback: hash each record's arguments at the `Rec` API boundary and compare with `[nvn] rec_hash`'s shim
  hash of what was played, per submission; 0 mismatches over `perf_rotate.tt` and `tests/tt/cutscene_glitch_0073.tt` (or
  `film_0027.tt`). A unit test per record type with poisoned source memory after encode (the plan's Risks table).
- `vk calls/frame` (rec_hash 10 s line) inline vs dev within 0.1 % in a steady window; rstats us/draw inline within +-0.05 of dev
  (quiet machine: no compiler running at the start).
- `@shot` pairs inline vs loopback at fixed times look identical; `gfx.validation=1` run clean of new VUIDs (the known
  geometry-shader ClipDistance one from 0063 is pre-existing).
Out of bounds: threads, descriptor allocation moves (A4), the present path, any change of call order. Mechanical commits per
group of sites so a regression bisects.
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
- 2026-12-16 01:49: new
- 2026-12-16 01:50: status new -> triaged
- 2026-12-16 01:50: status triaged -> in-progress; branch  -> feature/rec-inline
