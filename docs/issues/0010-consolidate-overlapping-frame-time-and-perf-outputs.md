---
id: 0010
title: Consolidate the overlapping frame-time and perf outputs
type: chore
status: triaged
severity: S4
area: runtime
found_in: dev@8a37830
branch:
plan:
reports: []
soak:
---

## Summary
About ten outputs report frame time or performance, with two script families reading them. Decide which ones stay
(with the user) and remove or fold the rest. **Investigate first** (`xc1de-investigator`): which outputs were actually
used in the plans and logs of the last weeks, which overlap exactly. Later wave; after 0002.

## Repro
n/a.

## Expected / Actual
- Expected: one documented tool per perf question ([docs/DIAGNOSTICS.md](../DIAGNOSTICS.md) section 4).
- Actual: `[gfx] log_fps`, the F10 HUD, the Diagnostics window, `[nvn] replay_stats`, `[nvn] frame_csv`, `[time] csv` /
  `log_every`, `[latency] log_timings`, `[diag] hitch_log` (on by default) / `soak_csv`, `[prof] trace` / `sample_hz` /
  `gpu_passes`; scripts in `tools/perf/` and `RT/scripts/prof/` (`prof_run.py` and the oracle scripts drive `mpr.exe`, a
  different project's exe).

## Evidence
Usage in plans: `xc1de-perf.md` (sampler, `[kernel] wait_stats`, hitch summaries), `xc1de-ui-fps.md` (F10, `uicap.py`).

## Root cause
Each investigation added its own output.

## Fix
1. Investigator report in this issue: each output, what it answers, last used, overlap. Proposal: keep / fold / delete.
2. After the user decides: implement, update DIAGNOSTICS.md, delete the mpr-only scripts or fix them for xc1de.

## Regression check
`agent-run.ps1` PASS; the kept outputs still produce their lines/files (`-DebugMode -Set ...`).

## Diagnostics added
None.

## Verify steps
1. F10 HUD and the hitch summary still work as before.

## History
- 2026-12-11 10:50: new (foundation plan, wave 4); triaged
