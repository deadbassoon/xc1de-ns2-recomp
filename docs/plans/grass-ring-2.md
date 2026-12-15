# grass-ring-2

Issue(s): docs/issues/0037-grass-distance-extends-only-the-sparse-far-tufts.md · Branch: `feature/grass-ring-2` · Worktree: `.claude/worktrees/grass-ring-2`

## Goal
The dense grass ring (grid group 0, kind 3, radius hard-coded 50 in fn 0x6a3ba0) grows with grass_distance, with cell-pool room for it, at a measured cost; x6 / x8 cheaper or dropped. Acceptance: the issue's Regression check.

## Context and pointers
All findings are in the issue (Evidence 8-16, Root cause, Fix). The investigation scripts below were scratch files; they are kept here so the next agent can commit them as tests.

### ring_0037.tt (same camera at a load-time factor: still shot, tilts, perf_rotate turns)
```
@timeout 0
@sleep 75000
press A for 12
@sleep 6000
press A for 12
@sleep 6000
press UP for 12
@sleep 1500
press A for 12
@sleep 6000
press A for 12
@log ring: load confirmed
@sleep 45000
@shot flat
@rate 60
stick right 0 1 for 90
@sleep 3000
@shot tilt_a
stick right 0 -1 for 180
@sleep 3000
@shot tilt_b
stick right 0 1 for 90
@sleep 2000
@rate 0
@log SCENE start rotate
@log PERF_WARMUP
stick right 1 0 for 1200
@log PERF_MEASURE
stick right 1 0 for 1200
stick right -1 0 for 1200
@log PERF_END
@shot end
@sleep 2000
@pass
```

### walk_0037.tt (walking perf: replace the part after `@sleep 45000` of ring_0037.tt with)
```
@shot loaded
@log SCENE start walk
@log PERF_WARMUP
stick left 0 1 for 720
stick left 0 -1 for 720
@log PERF_MEASURE
stick left 0 1 for 720
stick left 0 -1 for 720
stick left 0 1 for 720
stick left 0 -1 for 720
@log PERF_END
@shot end
@sleep 2000
@pass
```

### Poke test of finding 12 (debug mode, env XC1DE_GFX_POKE_FILE = a file written after the script logs POKE_NOW)
ring_0037.tt with `@log POKE_NOW` after the first shot, 30 s wait, a turn right/left at @rate 60, then shots. Poke file, with base = the chunk address of the log line `ma0101/bin at 0x... loaded` (0x23a5510000 in every sandbox run with this fixture), group 0 record = base + 0x3620:
```
0x23a5513620 u8 = 14
0x23a5513625 u8 = 1
0x23a5513628 f32 = 150
```

## Steps
1. Probe: pool free bytes (issue Fix step 0).
2. Dense group conversion at load + live radius (Fix step 1), log line.
3. Pool extension (Fix step 2) or a dense-factor cap from the probe.
4. Layer distance cap (Fix, perf a), measured walking with shadow_scale 4.

## Out of scope
Shader-side fade formula of the materials (why near blades are shorter at x4 / x8 than x1, finding 11): a follow-up if it shows after the ring fix.

## Diagnostics added
`[xc1de] grass_probe` free KiB / largest free node (kept, documented in key-docs.tsv).

## Status / Resume here
2026-12-14: investigation done (xc1de-investigator), cause found.
2026-12-14 13:00: steps 1, 2, 4 done and the sparse cap; step 3 = dense factor capped at 1.5 by the probe (no pool extension). fix-ready; numbers in the issue's Fix. Follow-ups: a pool extension for a larger ring; the shorter near grass at x4 (out of scope above).
