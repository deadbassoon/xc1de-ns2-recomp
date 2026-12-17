---
id: 0014
title: Perf next steps - O3, host_import fast path measured in game, hitches
type: chore
status: triaged
severity: S3
area: fps
found_in: dev@8a37830
branch: feature/xc1de-perf
plan: docs/plans/xc1de-perf.md
reports: []
soak:
---

## Summary
The perf branch is merged (-O2 znver4 lift, sampler, named frames). Its "Next" list is open; Colony 9 runs 113-116 fps at
the 120 cap with dips. This issue tracks that list; split an item into its own issue when someone works on it.

## Repro
Colony 9 at `[xc1de] fps = 120`, camera spins: mean 113-116 fps, 10 frames over 25 ms in 490 s.

## Expected / Actual
- Expected: a steady 120 in town.
- Actual: as above.

## Evidence
Plan sections "Town profile", "Measured in game", "The dips at 113-116 fps".

## Root cause
Several (plan): import dispatch overhead, wake latency, stale helper headers (fixed), hitches.

## Fix
Plan "Next":
1. User: launcher "Finish upgrade" so the exe is rebuilt at `-O2 znver4` through the real setup path; manifest check clean.
2. Try `-O3` (`XC1DE_ZIG_OPT=O3`); keep only if the lows improve.
3. `host_import` fast path is in the code (test `nxmodule.host_import_fast_path_follows_registrations`): measure in game.
4. Name lifted functions in profiles (exe map), look for host-replacement candidates.
5. Hitches: test fullscreen; remaining 1% lows with `[prof] stall_ms`.
6. `tools/build/build-release.ps1` still compiles the lift at `-O1` with portable `-mcpu` sets.

## Regression check
`agent-run.ps1` hitch summary at 120 fps on the same scenario before/after (tier 3 `field-walk` once 0007 exists).

## Diagnostics added
Sampler window labels and named frames (kept; documented in the plan).

## Verify steps
1. After a change: Colony 9 at 120 fps, F10 HUD: compare mean and 1% low with the numbers above.

## History
- 2026-12-09: plan written, branch merged into dev
- 2026-12-11 10:50: "Next" list converted to an issue (triaged)
- 2026-12-17: Issue review: remaining items after 0079 (O3, answered: keep -O2): host_import fast path measured in game, hitches. Split them into own issues when worked, then close this umbrella. Branch feature/xc1de-perf predates the 0028 realign; its merge state is not comparable with git.
