---
id: 0070
title: SEH __try guards in the runtime may not catch: a guarded read of unmapped memory crashed the game (0066); check cheats safe_read, tt_game guarded_copy, stackwalk, nvn_tex_edit, nvn_texprep
type: bug
status: in-progress
severity: S3
area: runtime
found_in: dev@34e3e61
branch: feature/seh-guards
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
Found by 0066 (feature/memory-partitions, History of review round 3): a `__try { memcpy } __except (EXCEPTION_EXECUTE_HANDLER)` around a
read of unmapped memory did not catch. Run `F:\Games\XB\work\sandbox\memory-partitions\runs\20261215-210539`: `HOST EXCEPTION
0xC0000005` inside the guarded copy, process killed, 0 frames. 0066 switched to `ReadProcessMemory(GetCurrentProcess())` instead.
Either the DLL's toolchain does not honour `__try` (a GNU-style target ignores it), or the runtime's vectored exception handler /
crash filter treats the access violation as fatal before SEH runs. The runtime uses the same pattern elsewhere, so those guards may
be inert too: `RT/src/core/cheats.cpp:130 safe_read`, `RT/src/testtools/tt_game.cpp:40 and :178 guarded_copy`,
`RT/src/diag/stackwalk.cpp:28`, `RT/src/gfx/nvn/nvn_tex_edit.cpp:75/:83`, `RT/src/gfx/nvn/nvn_texprep.cpp:87`.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
Investigate first (xc1de-investigator): which of the two causes (toolchain flags of build-dll, e.g. clang targeting -gnu vs -msvc;
or the VEH in RT/src/mem/memory.cpp heap_fault / the crash reporter not returning EXCEPTION_CONTINUE_SEARCH for foreign AVs). A unit
test that reads an unmapped page inside `__try` settles it in seconds. Then either make the guards work (one shared
`nxrt::mem::guarded_read/copy` helper, with the test) or replace them with ReadProcessMemory / VirtualQuery-based reads, as 0066 did.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-15 21:08: new
- 2026-12-15 21:08: status new -> triaged
- 2026-12-15 23:41: status triaged -> in-progress; branch  -> feature/seh-guards
