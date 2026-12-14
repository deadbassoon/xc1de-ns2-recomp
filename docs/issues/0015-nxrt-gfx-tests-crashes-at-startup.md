---
id: 0015
title: nxrt_gfx_tests crashes at startup on this machine
type: bug
status: resolved
severity: S2
area: tooling
found_in: dev@8a37830
branch: feature/gfx-tests
plan:
reports: []
soak:
---

## Summary
`nxrt_gfx_tests.exe` crashes at startup on this machine, even with `--list` (graphics plan, 2026-12-10), so tier 1 has
no graphics unit tests: `shadow_scale_targets` had to be checked in a standalone build. Also `NXRT_TEST_GAME` defaults
to `fefw`, not xc1dens2.

## Repro
1. Build the runtime tests (`RT/README.md`: `runtime/scripts/build.ps1 -Test` or `scripts/t.ps1`).
2. Run `nxrt_gfx_tests.exe --list`: crash.

## Expected / Actual
- Expected: the test list, then the tests run.
- Actual: crash before main output.

## Evidence
`docs/plans/xc1de-graphics.md` (Status 2026-12-10). Commit b99d8b5 ("freeze-dump report registry built on first use
(static initialisation order)") may already be the fix: check first.

## Root cause
Unknown; static initialisation order is the first suspect (see b99d8b5).

## Fix

## Regression check
`nxrt_gfx_tests --list` and the full run in tier 1; add it to `tools/ci/check.ps1 -Full`.

## Diagnostics added

## Verify steps
1. None for the user (tooling).

## History
- 2026-12-10: seen during the graphics work
- 2026-12-11 10:50: converted to an issue (triaged); next action: investigate
- 2026-12-13 23:51: status triaged -> in-progress; branch  -> feature/gfx-tests
- 2026-12-13 23:59: status in-progress -> fix-ready
- 2026-12-14 00:00: status fix-ready -> resolved
