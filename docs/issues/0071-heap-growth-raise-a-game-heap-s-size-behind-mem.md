---
id: 0071
title: Heap growth: raise a game heap's size behind [memory] settings when a feature needs it (renderer block, G0 child)
type: feature
status: triaged
severity: S4
area: runtime
found_in: dev@19a74e9
branch:
plan:
reports: []
soak:
---

## Summary
Part 2 of issue 0066, split out. 0066's measurements (five scenes, `[memory] heap_probe`) show no heap near full in play, so this is
**build when a feature needs it**, not now. The mechanism, when needed: raise a type-1 heap's size where the game creates it, behind
`[memory] <name>_extra_mb`, so a lower-RAM target (Steam Deck) can keep 0.

## Repro
n/a (feature).

## Expected / Actual
- Expected: a feature that needs more of a hard heap can reserve it by a setting; features gate on what was granted.
- Actual: sizes are the console's immediates in the game's create calls; a full heap returns NULL silently.

## Evidence
Peaks from 0066 (title, cutscene, Colony 9, Gaur Plain d1/d4; full table in issue 0066), type-1 heaps, MiB (percent):
- **heap 37, renderer block, 30.25 MiB: 27 (88%) from boot in every scene.** Created by fn 0x675c50 (size immediate 0x1e40000 at 0x6762bc).
  The first to run out if renderer features grow (more lists, extra passes). Growing it needs the create-site entryhook on fn 0x9bb3c0 (0066
  Fix A): `entryhook 71009bb3c0` in xc1de/sites/sites-main.txt, i.e. **a re-lift by the user**; the hook adds `[memory] <name>_extra_mb` to x1
  by return address, records the granted size, and grows the parents (G0 / R_b) by the same amount (R_b's 0x60000000 is an immediate in fn 0x71c0).
- **heap 14, G0 child, 170 MiB: 105 (62%) constant.** Headroom for game-side assets through this heap. Five of its sizes (2/2/18/10/10 MiB,
  rodata main+0xa0e4f0..0xa0e500) are read at run time and can be raised by writing rodata before fn 0x75f2d0: **no re-lift**.
- heap 25 default heap 1024 MiB 41-45%; heap 16 114 MiB 11% (48 MiB = 42% in the cutscene; the GPU heap 0064's `grass_extra_mb` grows by 22 MiB);
  heap 15 1024 MiB 16-21%: comfortable, no work.
- Not partitions: soft heaps and the SDK malloc (~4.2 GiB of 10.5 GiB; `[memory] app_memory_mb`). The u16 grass count, fixed arrays and the
  512-entry heap table need their own fixes.

## Root cause
(Feature.) Sizes are immediates at the create sites (0066 survey, finding 4).

## Fix
Not started; trigger: a feature that measures a heap above ~80% with `heap_probe`. Order: (1) heap 14's rodata sizes (no re-lift) if game-side
assets need room; (2) the create-site entryhook (re-lift) for heap 37 and any other type-1 heap; (3) one shared helper
`xc1de_mem::reserve(name, bytes)` over the kernel region for in-object pools, with 0064's `grass_extra_mb` and fx_arena as users. The probe
checks it: with the key at 0 the heap table matches the console sizes byte for byte; with N the grown size shows and the peak is unchanged.

## Regression check
The probe's table in an agent-run (Colony 9 fixture, `-Set memory.<name>_extra_mb=N`), before and after.

## Diagnostics added
None yet (uses `[memory] heap_probe`, promoted in 0066).

## Verify steps
1.

## History
- 2026-12-15: split from 0066 part 2 (xc1de-feature), not numbered yet (the main session numbers it on merge).
- 2026-12-15 21:13: status new -> triaged
- 2026-12-17: Issue review: part 2 of 0066; build only when a feature needs it (parked in effect).
