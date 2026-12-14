---
id: 0040
title: 16 runtime unit-test groups fail on this machine (svc, gfx, play, launcher)
type: chore
status: in-progress
severity: S2
area: tooling
found_in: dev@ec43153
branch: feature/unit-tests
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
Issue 0015 (2026-12-14): the runtime tests build and start again, but `ctest -j4` in third_party/fefw-recomp/runtime/build/release
(configured -DNXRT_BUILD_LIFT_TESTS=OFF -DNXRT_ASTC2BC7=OFF) gives 144 of 160 pass, 16 fail. A red suite hides regressions: our
own changes (e.g. 0031's test_nvn_texgpu edit, also in upstream PR #16) are only checked if their group is green.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence
Failing: svc_misc (AOC upgrade-pack count 3, expected 2); gfx_overlay (mouse); gfx_nvn_scene_clear, gfx_nvn_scene_state
(present_and_capture); gfx_nvn_tex_edit, gfx_nvn_texdata, gfx_nvn_texgpu (no ASTC transcoder: ASTC2BC7=OFF build); gfx_platform;
play_config, play_engine, play_pad, play_pad_live, play_ui; launcher_bindings_edit, launcher_pad_capture, launcher_tweaks.
A known-fail list from an earlier session (scratchpad kf.txt, lost) covered the same families.
Build quirk: runtime/scripts/build.ps1 fails with "vswhere.exe is not recognized" unless NX_VCVARS is set
(C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat).

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
Next: fix (xc1de-feature). For each group: rerun alone, read the failure, classify as (a) environment (no window/GPU in a
headless run, missing data, ASTC off: build ASTC on), (b) a stale test after an intended change (update the test, say which
commit changed the behaviour), (c) a real bug (fix it if small, else file an issue). Do not weaken a test to make it pass.
Also: make build.ps1 find vswhere (or document NX_VCVARS), add a committed known-environment-failure list only for (a) with
the reason per entry, and a `check.ps1 -Full` (or a separate script) that runs the suite against that list. No game runs.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-14 00:00: new
- 2026-12-14 00:00: status triaged -> in-progress; branch  -> feature/unit-tests
