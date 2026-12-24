---
id: 0007
title: Scenario regression tests - determinism spike, xc1de probes, golden images
type: feature
status: triaged
severity: S2
area: tooling
found_in: dev@8a37830
branch:
plan:
reports: []
soak:
---

## Summary
Tier 3 of [docs/TESTING.md](../TESTING.md): scripted scenarios that catch regressions against a known-good build. Start
with a spike that measures how deterministic a scripted run is; its answer decides how strict the comparisons can be.
Can start any time (tests/ and tools/test/; a small probe table in `xc1de/src` best after 0003).

## Repro
n/a.

## Expected / Actual
- Expected: `tests/tt/*.tt` scenarios + `tools/test/run-suite.ps1` that runs them through `agent-run.ps1` and compares
  shots with golden images; a PASS/FAIL per scenario.
- Actual: testtools exists and works for xc1de with `frame_source=tick`; no scenarios, no golden store, no comparison.

## Evidence
- testtools: `RT/src/testtools/tt_*.cpp`, script grammar `RT/include/nxrt/tt_script.h:3-60` (waits, press/hold/release,
  key, stick, `@frame`, `@shot`, `@hash`, `@log`, `@timeout`, `@pass`/`@fail`); `[test]` keys in `tt_core.cpp:367-401`
  (`deterministic`, `seed`, `clock_step_ticks`, `frame_source`, `max_frames`, `wall_timeout_s`, `require_shots`, ...);
  `result.json` verdict and exit codes (0 pass, 1 fail, 2 error, 4 crash, 5 freeze, 124 timeout).
- xc1dens2 has no `probes` table (`RT/games/xc1dens2/xc1dens2_core.cpp`; `Info::probes`, `RT/include/nxrt/game.h:71`):
  `@area`, `@world`, `@pos`, `@assert`, `@warp` ... do nothing for it.
- `agent-run.ps1 -Script x.tt` sets `NXRT_TEST_SCRIPT`, `frame_source=tick`, `NXRT_TEST_OUT` and the shot dir.
- Determinism risk: two identical `XC1DE_PRESS` runs ended thousands of draws apart (comment near `xc1de_boot.cpp`
  ~4572; wall-clock timing). The xc1de frame-rate hooks have their own timing (`[time]` keys do nothing for xc1de).
- 2026-12-24, what exists now: `compare.py` (changed 8 x 8 blocks against the scene's own noise), `trace_diff.py` (GPU passes), `live.py` with `live_slot.tt` (settings changed inside one run),
  windowless runs as the default (0116). Missing: scenes, references, `run-suite.ps1`, the probe table.
- **Two runs of one build already differ by about 13 % of the blocks** (characters, clouds, time of day). A stored reference is therefore useless until the spike makes runs repeatable;
  comparisons inside one run work today.
- Method for the noise (Longshot's parity gates): play main, the branch, then main again. What differs between the two main runs is noise; only a difference above it counts.
- Agreed scenes (plan of 2026-12-23): title, Colony 9, Gaur Plain, one cutscene. The suite must fail on a deliberately broken build before it is trusted.

## Root cause
n/a (new capability).

## Fix
1. **Spike**: one script (boot, title, start a fixed save fixture, walk forward 10 s, `@shot` every 120 frames) run 3x
   with `[test] deterministic = 1`; report frame-count drift, `@hash` drift and per-shot image difference. Write the
   numbers into this issue.
2. **xc1de probes**: a minimal probe table so scripts can wait on state instead of frame counts: real-time cutscene
   flag (`main+0xedf1a0` bit 0), film playing, map chunk loaded, title screen reached (find a marker).
3. **Comparison**: `tools/test/compare.py` (numpy/PIL: SSIM on luma + mean colour difference, masks per scenario for
   the HUD / clock / particles) with thresholds from the spike; `F:\Games\XB\work\golden\<scenario>\` (outside the repo:
   game images) and `tools/test/bless.ps1 <scenario> <run>` that the user runs after looking at the shots.
4. **Scenarios** (save fixtures in `F:\Games\XB\work\fixtures\`, the user provides the saves): `title` (boot to title),
   `load-120` (load a save at 120 fps: the load guard), `field-walk` (Colony 9 walk + camera turn).
5. `tools/test/run-suite.ps1`: runs all scenarios for a build, prints a table, exit 1 on any FAIL.

## Regression check
The suite itself; it must PASS three times in a row on dev before it is used as a gate.

## Diagnostics added
The probe table (permanent, documented).

## Verify steps
1. Bless the golden images of the three scenarios after looking at them.
2. A deliberately broken build (e.g. `-Set xc1de.ambient_occlusion=off` against goldens with it on) makes `field-walk`
   FAIL with a sensible diff image.

## History
- 2026-12-11 10:50: new (user request 2026-12-11: analyse and automate testing); triaged
- 2026-12-24: approved plan of 2026-12-23 and what this session measured added (docs/plans/program-2026-12.md).
