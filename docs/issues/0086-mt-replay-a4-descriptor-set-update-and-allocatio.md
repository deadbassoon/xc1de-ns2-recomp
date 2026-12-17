---
id: 0086
title: MT replay A4: descriptor set update (and allocation) on the back end
type: feature
status: fix-ready
severity: S3
area: fps
found_in: dev@75edcb6
branch: feature/rec-a4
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
Step A4 of docs/plans/mt-replay.md (after A1 0078, A2 0081, placement 0082, A3 0083, all on dev). With `[nvn] replay_backend = thread`
the front (render thread) still allocates and writes every descriptor set a draw binds; R2 (0047) measured the alloc + update share at
~0.31 us/draw. A4 moves that work to `nvn-vk` so the front only computes the set's key and records. The default stays `inline` (its call
stream must not change); `replay_backend` stays a debug key (the default flip is plan A5 / gate G1, the user's call).

## Pointers (main session, dev @ 915f59a; recheck line numbers)
- Hot path: `nvn_replay.cpp` ~:3800-3866 (bind of a stage's set): `g_set_cache.find(key)` hit -> bind; miss -> `F->alloc_set(pl.sets[set])`
  + `vkUpdateDescriptorSetWithTemplate(vkdev(), ds, pl.templates[set], tpl_slots)` (template path) or `vkUpdateDescriptorSets` (writes path,
  :3860-3866), then `g_set_cache.put(key, ds)`. `SetCache` :187-218 (open addressing, `gen` cleared per submission). rstats zone `kRsSets`
  (:797, mark at :5652), counters `set_hits`.
- `Frame::alloc_set` `nvn_gpu.cpp` :688 (per-slot descriptor pools `s.dpools`, grows on OUT_OF_POOL / FRAGMENTED, device-lost aware).
  Pools are per slot and reset when the slot is reused: a pool must only be touched by one thread at a time (Vulkan external sync).
- Other alloc/update sites (cold or DLSS; leave them on the front unless they show in the profile): `nvn_replay.cpp` :4915 (ezm), `api_dlss_replay.cpp`
  :745/:787/:803/:1008, `nvn_pipeline.cpp` :1782/:1822/:2008, `nvn_gpu_texture.cpp` :1951/:2043, `nvn_present_pass.cpp`.
- Recorder: `nvn_rec.{h,cpp}` (records with pointer payloads copied behind the header; `Rec::cmd<>`), pattern of A3 leg 1 (0083 Fix).
- Design options (the plan's line: "the front hands out a set index of the submission, the back end allocates and updates before the bind that
  uses it"): (a) the update only moves: the front allocates (or pre-allocates handles in bulk per layout), a record carries the template's slot
  data and runs `vkUpdateDescriptorSetWithTemplate` on nvn-vk before the bind; the cache stays on the front keyed by handle. (b) alloc + update on
  nvn-vk: the bind record names a per-submission set index resolved on the back end. (a) is simpler and keeps the pool single-threaded; measure
  which share is the update before choosing. Write the choice and why into Fix.
- Out of bounds: the inline backend's call stream (rec_hash inline unchanged); `[sched]` placement (0082); the submission end (0083); the
  default of `replay_backend`.

## Machine notes
- The user plays on this machine with OBS / GameSentenceMiner capturing: CPU-side numbers only (us/draw, front ms, `sets` zone), A B A B
  interleaved. `agent-run.ps1` refuses while the user's game runs: keep working on code and unit tests and retry later (never stop the
  user's game). `tools\dev\sandbox-prune.ps1` now runs before every agent-run (0085).

## Repro
1. perf_rotate, `-DebugMode -Save film-0027 -Set xc1de.fps=120,nvn.replay_stats=600,nvn.replay_backend=thread`: rstats `sets` zone and
   us/draw (front) on the `backend thread:` lines.

## Expected / Actual
- Expected: thread mode's `sets` zone falls by the alloc + update share (~0.31 us/draw in R2), front us/draw falls with it.
- Actual: the front does it (dev after 0083).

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
- 2026-12-16 10:35: new
- 2026-12-16 10:35: status new -> triaged
- 2026-12-17 15:07: status triaged -> fix-ready; branch  -> feature/rec-a4
- 2026-12-17: Issue review: branch feature/rec-a4 holds the finished fix (12 commits, +0.035 ms/frame, thread mode only); fix-ready but parked unmerged until the user decides replay_backend's default (plan gate G1).
