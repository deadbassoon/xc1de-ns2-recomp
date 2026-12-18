---
id: 0097
title: Mirror chunks and VMA blocks allocated inside the frame: pre-made chunks, dedicated allocations (xc3 f6c26fd)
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
From the upstream scan of 2026-12-17 (docs/plans/upstream-scan-2026-12-17.md, section B2). The user asked (2026-12-17) for each to be confirmed
first and implemented only where it benefits XC1DE.

MorpheusCode117/xc3-ns2-recomp `f6c26fd` (PR #22): `[gfx] vma_block_mb` 64 (from 256), pool-copy chunks as dedicated
allocations, `[nvn] mirror_reserve` = 2 chunks pre-made on a background thread. XC3 cutscene worst frame 121-216 ms ->
29-36 ms; the stack ended in `mirror_chunk -> vmaCreateBuffer -> vkAllocateMemory` (`pool_mirror_chunks_mb +44` on the
frame). Ours: adaptive VMA block size only (RT/src/gfx/vk_device.cpp:1049); no reserve, no dedicated chunks.

Next action (confirm, then fix):
1. Confirm: in the user's play logs and a cutscene run, do hitch frames coincide with mirror chunk growth or VMA block
   creation? (hitch log lines vs `pool_mirror_chunks_mb` / allocation counters; add a counter if none exists.)
2. If yes: port mirror_reserve + dedicated chunks (and test the 64 MiB block size); A/B worst frame and 1% low on a
   cutscene and Colony 9. If no hitch lines up: wontfix with the evidence. Related: 0038, 0055.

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
- 2026-12-17 (main session): **confirm step 1 from logs, no build**: the hitch lines' "during it" counters in the 34 play logs since
  2026-12-13 (570 frames over 50 ms; 371 with nothing tracked). `pool_mirror_chunks_mb` grew on 36 of them (median 83 ms, max 133 ms),
  and **every one of the 36 also had `pools_imported`, `texture_uploads` or `pipelines_created`**: loading moments (area loads, new
  models), never chunk growth alone. XC3's pattern (a cutscene frame of 121-216 ms whose only cost was `mirror_chunk ->
  vkAllocateMemory`) does not show in XC1DE. Top hitch causes here: texture uploads (142), pipeline creation (91), pool imports (74).
  A reserve could shave part of a few loading hitches at most; not worth the port on this evidence. **wontfix** (reopen if a hitch
  line shows `pool_mirror_chunks_mb` alone, or the 4K A/B of a cutscene says otherwise). The 64 MiB `vma_block_mb` question is open:
  the hitch lines have no VMA-block counter, so block creation is not visible there (it would show in the 4K A/B's worst frames).
- 2026-12-17 21:16: status triaged -> wontfix
