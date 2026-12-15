---
id: 0066
title: Memory partitions: survey the game's allocators (size, creation site, peak use) and one way to grow them behind [memory] settings
type: feature
status: in-progress
severity: S3
area: runtime
found_in: dev@19a74e9
branch: feature/memory-partitions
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
The game carves fixed-size allocator partitions sized for the console's budget. Features that push past console limits keep hitting
them one at a time: the fx arena (0037, extra blocks linked from the runtime's kernel region), the grass cell pool (0057 -> 0064,
pool sets), the grass instance stream (0064, 6 -> 24 MiB, storage from the game heap fn 0x9bc9a0). Future work (more or longer
effects, draw distance, game-side higher-res assets) will hit more. The host has room: SetHeapSize grants several GiB lazily
committed (RT/src/mem/memory.cpp:195), and the runtime's own kernel region (4 GiB) is ~2% used. Not every limit is memory: count
fields (the grass list's u16), fixed arrays and handle limits need their own fixes.

Two parts:
1. **Survey (investigation)**: list the game's allocators/partitions: creation site, size, what lives in them, and peak use in play
   (title, Colony 9, a full field such as Gaur Plain, a busy battle, a cutscene). Output: a table in Evidence, ranked by how close
   to full each one runs, plus a probe (debug key) that logs each partition's high-water mark.
2. **One mechanism** to grow a partition behind `[memory]` settings: raise its size where the game creates it, or extend it from the
   kernel region (as fx_arena does), chosen per partition from the survey; features gate on what was reserved, so a lower-RAM target
   (Steam Deck) can choose smaller numbers. 0064's reservation (`[memory] grass_extra_mb` or its final name) is the first user and
   moves onto the mechanism; the fx arena follows.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
Start with part 1 (xc1de-investigator). Higher-res textures are expected to be swapped host-side (Vulkan images), which costs VRAM,
not guest memory: confirm when that work starts, it does not depend on this issue.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-15 14:14: new
- 2026-12-15 14:15: status new -> triaged
- 2026-12-15 14:26: status triaged -> in-progress; branch  -> feature/memory-partitions
