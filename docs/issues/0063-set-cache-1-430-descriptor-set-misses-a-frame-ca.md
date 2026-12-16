---
id: 0063
title: Set cache: ~1,430 descriptor set misses a frame (cache emptied per submission, uniform offsets in the key)
type: feature
status: in-progress
severity: S3
area: fps
found_in: dev@477f590
branch: feature/set-cache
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
Found by issue 0059 (runs of feature/set-skip @ 96fa12f, perf_rotate, film-0027, 120 fps, ~1,850 draws/frame, `[nvn] replay_stats`).
The descriptor-set time of the replay is not in the repeats 0059 skipped (those are cheap) but in the misses: of ~2,660 set builds a
frame ~1,430 miss the set cache and ~90 more miss with the inputs of their layout's last build; `alloc+update` is 0.20-0.22 us/draw
(~0.4 ms/frame of the 1.24 ms sets zone, unpinned). Two causes are visible in the counters:
- the set cache is emptied during the frame (`g_set_cache.clear()` at the start of each submission, `nvn_replay.cpp`): 256 texture
  sets a frame are built again only because of that (line `texture sets built/frame by what changed: ... set cache emptied 256`);
- uniform buffer sets carry the buffer offset in their key (0052's `miss_uboofs` class): a set per offset. Almost no program pushes
  set 0 here (`sets/frame` 2,660 vs 2,600 cached-path builds), so `[nvn] push_uniforms` does not apply to them: find out why
  (device limit, a binding that is not a buffer), or use dynamic offsets.
Also ~400 hit+same builds a frame are sets with buffers or storage images (0059 does not cover them: building them has effects).
Next: an investigator reads why push_set0 is off for most layouts and whether sets can outlive a submission.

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
- 2026-12-15 04:56: new
- 2026-12-15 (main session): moved from feature/set-skip (filed there as 0060, a number dev had taken).
- 2026-12-15 07:42: status new -> triaged
- 2026-12-15 (main session): 0059 closed wontfix; its replay_stats counter of why texture sets are built lives on feature/set-skip (nvn_replay.cpp, nvn_set_skip.h) for reuse here.
- 2026-12-15 23:41: status triaged -> in-progress; branch  -> feature/set-cache
