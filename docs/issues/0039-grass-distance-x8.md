---
id: 0039
title: Grass distance x8
type: feature
status: resolved
severity: S4
area: gfx
found_in: dev@ec43153
branch: feature/grass-x8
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
User, 2026-12-13: after 0032/0037 (grass distance live, dense ring), is x8 feasible? Today the option offers up to x4;
radii cap at kGrassGridMax (300) and material ends at max(end, 300) in gfx_ns2.cpp section 3.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence

## Root cause
x8 was blocked by policy: grass_setting clamped to 4 and grass_radius capped group radii at 300. Review questions, answered from main's code (2026-12-14, Opus RE leg):
1. Cell bitmap: a FIXED 8 KiB buffer, too small for 600. X0 = [X+0x7140] is the 0x3a5a20-byte block made at main+0x6d91d0; the constructor puts the cell pool at [X+0x130] = X0+0x2000 (main+0x6d91d4: add x8, x0, #2, lsl #12; one free node of 0x380000 bytes ending at the effect arena, X0+0x382000). So the bitmap is X0+0 .. X0+0x2000. Each cell function memsets and indexes it per group with n = 2*(int)(r/cell)+1: fn 0x6a2fc0 (memset at 0x6a3194) and 0x6a3ba0 (0x6a3d74) n^2 bits, but fn 0x6a46e0 (10-unit fine cells, memset at 0x6a4954) n^2 x k bits, k = 2 (r <= 60), 3-4 (r <= 100), 4-5 (above; 5 when level + bias > 6). At r = 600: 121^2 x 5 bits ~ 9150 bytes, ~960 past the bitmap into the pool's first free node; the set bits overwrite its free-list link. Confirmed by run 20261214-001745 (DLL f53d052, cap 600): the title map (ma0000) raised live x1 -> x8 at 79.9 s, then a host AV in fn 0x6a46e0 at 0x6a6370 (str x9, [x10, #0x30]) with x10 = [node+0x28] = 0x7f80000000 (bitmap bits). n^2 x 5 bits fit for n <= 113: r < 570. The earlier x8 runs passed only because Colony 9's radii (10/30 x8 = 80/240) never went past 300. Pool exhaustion (fn 0x6a3b10) is benign: it writes -10000 into the saved camera position and walks again next frame.
2. Arena: the grass of a frame is one 8-byte list entry per drawn instance (fn 0x6a70a8 / 0x6a73c8 append each instance to one list via main+0x6a8640/0x6a86a0/0x6a8700/0x6a8760, 64 or 16 per block) plus 0x58 bytes per layer (main+0x69fa40). An instance is drawn only within its layer fade distance and its group's placed cells, both <= f x console, so a frame needs <= f^2 x the console's grass, and the console's whole frame fits 128 KiB. x8 therefore needs up to 64 x 128 KiB = 8 MiB; 2 MiB + 2 MiB slack could reach the guard page (the grid fills out in one frame when the camera enters another cell, so a live x1 -> x8 meets it at once).
3. kGfxVerified covers grass_distance as verified up to 4x only.

## Fix
gfx_ns2.cpp: setting clamp 1..8; group radii stay capped at 300 at every factor (grass_radius, the only writer at load and live; static_assert kGrassGridMax < kGrassBitmapRadius = 570), so x6/x8 raise layer fades, material ends and the groups still below 300 (Colony 9: all four; Gaur Plain: the 10 and 30 x6 groups, the 100/120 ones stop at 300). The live hold path only lowers a radius (to 40). Section 3 comment carries the bitmap/pool layout and the per-function bitmap sizes. grass_setting() caps the factor at sqrt(arena / 128 KiB) (new xc1de_fx_arena::size()), logged once. fx_arena.cpp: default fx_arena_kb 2048 -> 8192 (4 blocks x (16 MiB + guard) = 64 MiB committed in the 4 GiB kernel region, touched only as used). F1 text (en/zh): 6x/8x heavier and not yet measured in the largest fields; kGfxVerified comment says verified up to 4x. keys.tsv/key-docs.tsv updated.

## Regression check
tests/tt/grass_x8_check.py <run dir>: PASS when ma0101 loads at x8 with all radii raised, the effect arena is >= 8192 KiB and no arena overflow; before (2048 default) run 20261213-235417 exits 1 ("arena KiB: 2048"). tests/tt/field_0032_check.py <run> 8 (with tests/tt/field_0039.tt: live x1 -> x8 on the title map and Colony 9) now also fails on a crash file, an arena < F^2 x 128 KiB, or an `fx arena full`/`overflow` line. Before (cap 600, DLL f53d052): run 20261214-001745 crashed in fn 0x6a46e0, check FAIL. After (cap 300; built from the 79e9e1f tree, agent-run labels it 5e5dc46, the HEAD at build time): run 20261214-002135, agent-run PASS, 17004 frames, 0 errors; field_0032_check.py 8 PASS (title map x1 -> x8 live survived, Colony 9 loaded at x8 with 4/4 radii, 8/8 fades, 6/6 material ends; live x8 -> x1 -> x8 on guest-83; arena 8192 KiB, 0 frames past it). Settings off their defaults (reference.ini): xc1de.fps=120 (-Set), grass_distance from the script (-Unset); fx_arena_kb at its new default 8192. Correctness only (OBS attached tonight). Runs: F:\Games\XB\work\sandbox\grass-x8\runs\. Earlier legs: x4-clamp before run 20261213-235115 exits 1; x8 after run 20261213-235417.
PERF NUMBERS BELOW ARE NOT USABLE (coordinator, 2026-12-14: since 23:06 an OBS window capture attaches to every game window, ~70 ms present stalls, issue 0038 Evidence). Perf comparison x4 vs x8 is PENDING a clean re-measure with OBS closed (tests/tt/perf_rotate_grass.tt, one run per variant).
Perf (reference.ini + fps=120, Colony 9 grass field turn): x4 measured turns 111.0 / 111.8 fps (1% low 57 / 33, warm-up 109); x8 98.1 / 102.0 fps (1% low 23-26, warm-up 101.8): about 8-10% lower mean, lows similar to the long hitches (~70 ms present stalls) seen in both. Single runs each. Not measured: x8 in Gaur Plain (r0 120 -> 300 as at x4, since the cap stays 300; its 10 / 30 groups go to 80 / 240), Tephra Cave.

## Diagnostics added
None (grass_probe pre-exists).

## Verify steps
1. F1 or the launcher > Grass distance: pick 8x (also 6x); look across a grass field (Colony 9 outskirts / Gaur Plain).
2. Grass reaches visibly farther than 4x; frame rate drops only slightly; no crash. In big grass fields (Gaur Plain) check for slowdown and say so if it is bad.

## History
- 2026-12-13 23:48: new
- 2026-12-13 23:49: status triaged -> in-progress; branch  -> feature/grass-x8
- 2026-12-14 00:06: launcher 6x/8x added (settings.js, en.js), tests/tt/field_0039.tt (live x1 -> x8 -> x1 plus area change) + `field_0032_check.py <run> 8` written and committed. The live x8 run is NOT done: agent-run kept refusing (another run, issue 0038's, holds the game lock). To run: `powershell -File tools\dev\agent-run.ps1 -Save film-0027 -Script tests\tt\field_0039.tt -Seconds 200 -Set xc1de.fps=120 -Unset xc1de.grass_distance` then `py -3 tests\tt\field_0032_check.py <run> 8` (correctness only; perf stays pending a re-measure with OBS closed).
- 2026-12-14 (main session): review of dev...feature/grass-x8 found three risks: (1) grid cap 600 breaks the "never a grid larger than console draws" rule (section 3 comment ~1160); is the cell bitmap behind fn 0x69fc60 / 0x6a46e0 sized from the radius or a fixed buffer? (2) fx_arena_kb 2048 was sized for x4; x8 covers 4x the area and the grass allocator (main+0x69fa40) does no end check, so a live x1->x8 jump in a dense field may run into the guard page within one frame; (3) kGfxVerified covers values only checked up to 4x. Next leg (Opus, RE): answer (1) and (2) from the code with addresses; if the bitmap is fixed, keep the grid cap at 300 (x8 then scales fades/materials and the groups still below 300); size the arena default from the largest factor (or prove the worst case fits); keep 6x/8x in F1 (the user verifies them) but say in the F1 text that 6x/8x are heavier and unmeasured in the biggest fields. Gaur Plain has no fixture (the user has not reached it this playthrough): reason from the data instead.
- 2026-12-14 (Opus RE leg): findings 1-3 answered in Root cause (bitmap fixed 8 KiB at X0, holds r < 1280: cap 600 kept; arena needs f^2 x 128 KiB: default 8192, factor capped by the arena). Commits f53d052 (code), e9d0ac3 (checks). Build + check.ps1 ok. Post-change run: the main session's queued field_0039 run (picks up this DLL).
- 2026-12-14 (Opus RE leg, cont.): run 20261214-001745 (cap 600) crashed in fn 0x6a46e0: its bitmap is n^2 x 5 bits, not n^2; 600 overruns the 8 KiB into the cell pool. Cap back to 300 at every factor (79e9e1f); field_0032_check fails on a crash file. Re-run field_0039: 20261214-002135.
- 2026-12-14: run 20261214-002135 PASS (see Regression check). Left: perf re-measure x4 vs x8 with OBS closed (tests/tt/perf_rotate_grass.tt); the user's in-game verify of 6x/8x.
- 2026-12-14 01:57: status fix-ready -> verifying
- 2026-12-14 (main session): user verify: 6x / 8x run (no crash reported) but cannot hold a stable 120 fps at max settings, and the
  dense ring is no farther than at console (issue 0037 reopened). Blocked on 0037: with the ring fixed, x4 may be enough and
  6x / 8x are re-measured afterwards (perf pending a clean run, OBS closed).
- 2026-12-14 10:29: status verifying -> reopened
- 2026-12-14 evening (user, dev @ 477f590): frames more stable at 8x this time; the ring extends at x4/x8 (0037). x8 stays an option for strong machines (the user's wish), even though x8 does not reach the horizon (the dense ring is capped at 1.5x by the grass cell pool, 0037). Resolved.
- 2026-12-14 21:58: status reopened -> resolved
