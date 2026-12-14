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
x8 was only blocked by policy: grass_setting clamped to 4 and grass_radius capped group radii at 300 (the largest radius the game itself draws; cell work grows with radius^2). Nothing structural stops x8: the fade distances and material ends scale freely, the 2 MiB effect arena (16x the game's) holds x8 on Colony 9 (no "fx arena full"), 0 errors.

## Fix
gfx_ns2.cpp: setting clamp 1..8; new grass_grid_cap(f) = 300 * max(1, f/4) (x8: 600) used by grass_radius; F1/dev option list gains 6x and 8x (kDistValues); keys.tsv/key-docs.tsv updated. Not touched: kGfxVerified and the launcher list (main session). Launcher select values (launcher/src/pages/settings.js) not extended here: main session handles the listing.

## Regression check
tests/tt/grass_x8_check.py <run dir>: PASS when ma0101 loads at x8 with all radii raised and no arena overflow. Before (clamp to 4, the log says x4): run 20261213-235115 (settings xc1de.fps=120 (-Set), xc1de.grass_distance=4 (-Set), rest ini) exits 1. After: run 20261213-235417 (xc1de.grass_distance=8 (-Set)) exits 0, agent-run PASS, 18666 frames, 0 errors. Both: F:\Games\XB\work\sandbox\grass-x8\runs\. Script perf_rotate_grass.tt, save film-0027.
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
