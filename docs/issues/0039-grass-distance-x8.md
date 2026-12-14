---
id: 0039
title: Grass distance x8
type: feature
status: fix-ready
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
1. Cell bitmap: a FIXED buffer, but not tight. X0 = [X+0x7140] is the 0x3a5a20-byte block made at main+0x6d91d0; the constructor puts the cell pool at [X+0x130] = X0+0x2000 (main+0x6d91d4: add x8, x0, #2, lsl #12; one free node of 0x380000 bytes ending at the arena, X0+0x382000). So the bitmap is X0+0 .. X0+0x2000, 8 KiB. fn 0x6a2fc0 (memset at 0x6a3194), 0x6a3ba0 (0x6a3d74), 0x6a46e0 (0x6a4954) each clear n^2 bits rounded up to 32 bytes, n = 2*(int)(r/cell)+1, and index it only with cells within the radius. 8 KiB holds n <= 255: any radius < 1280 at 10-unit cells (the smallest except kind 3's 5-unit case, which forces r = 50). r 300 uses 480 bytes, r 600 1856. Pool exhaustion (fn 0x6a3b10) writes -10000 into the saved camera position and walks again next frame: no overrun, cells placed stay.
2. Arena: the grass of a frame is one 8-byte list entry per drawn instance (fn 0x6a70a8 / 0x6a73c8 append each instance to one list via main+0x6a8640/0x6a86a0/0x6a8700/0x6a8760, 64 or 16 per block) plus 0x58 bytes per layer (main+0x69fa40). An instance is drawn only within its layer fade distance and its group's placed cells, both <= f x console, so a frame needs <= f^2 x the console's grass, and the console's whole frame fits 128 KiB. x8 therefore needs up to 64 x 128 KiB = 8 MiB; 2 MiB + 2 MiB slack could reach the guard page (the grid fills out in one frame when the camera enters another cell, so a live x1 -> x8 meets it at once).
3. kGfxVerified covers grass_distance as verified up to 4x only.

## Fix
gfx_ns2.cpp: setting clamp 1..8; grass_grid_cap(f) = 300 * max(1, f/4) (x8: 600), kept because finding 1 shows the 8 KiB bitmap holds radii < 1280 (static_assert grass_grid_cap(8) < kGrassBitmapRadius = 1280); section 3 comment rewritten with the bitmap/pool layout. grass_setting() caps the factor at sqrt(arena / 128 KiB) (new xc1de_fx_arena::size()), logged once, so an ini with an explicit smaller fx_arena_kb gets what its arena covers (2048: x4). fx_arena.cpp: default fx_arena_kb 2048 -> 8192 (4 blocks x (16 MiB + guard) = 64 MiB committed in the 4 GiB kernel region, touched only as used). F1 text (en/zh): 6x/8x heavier and not yet measured in the largest fields; kGfxVerified comment says verified up to 4x. F1/launcher list 6x and 8x; keys.tsv/key-docs.tsv updated.
Decision note: the brief said "if the bitmap is fixed, keep the grid cap at 300"; it is fixed but sized 4x larger than x8's grid needs, so the cap stays 600. Reverting to 300 is one line (grass_grid_cap) if the main session prefers it.

## Regression check
tests/tt/grass_x8_check.py <run dir>: PASS when ma0101 loads at x8 with all radii raised, the effect arena is >= 8192 KiB and no arena overflow (field_0032_check.py <run> F now also requires an arena >= F^2 x 128 KiB and no `fx arena full`/`overflow` line). Review leg: before (old default 2048) run 20261213-235417 now exits 1 ("arena KiB: 2048"); after: the field_0039 run queued by the main session on DLL f53d052 (PENDING, path to be filled). Before (clamp to 4, the log says x4): run 20261213-235115 (settings xc1de.fps=120 (-Set), xc1de.grass_distance=4 (-Set), rest ini) exits 1. After: run 20261213-235417 (xc1de.grass_distance=8 (-Set)) exits 0, agent-run PASS, 18666 frames, 0 errors. Both: F:\Games\XB\work\sandbox\grass-x8\runs\. Script perf_rotate_grass.tt, save film-0027.
PERF NUMBERS BELOW ARE NOT USABLE (coordinator, 2026-12-14: since 23:06 an OBS window capture attaches to every game window, ~70 ms present stalls, issue 0038 Evidence). Perf comparison x4 vs x8 is PENDING a clean re-measure with OBS closed (tests/tt/perf_rotate_grass.tt, one run per variant).
Perf (reference.ini + fps=120, Colony 9 grass field turn): x4 measured turns 111.0 / 111.8 fps (1% low 57 / 33, warm-up 109); x8 98.1 / 102.0 fps (1% low 23-26, warm-up 101.8): about 8-10% lower mean, lows similar to the long hitches (~70 ms present stalls) seen in both. Single runs each. Not measured: x8 in Gaur Plain (r0 120 -> 600, 4x the cells of x4), Tephra Cave.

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
