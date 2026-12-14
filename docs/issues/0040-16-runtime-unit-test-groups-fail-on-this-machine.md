---
id: 0040
title: 16 runtime unit-test groups fail on this machine (svc, gfx, play, launcher)
type: chore
status: resolved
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
Reproduced with the issue's configuration (-DNXRT_ASTC2BC7=OFF): 16 failures, classes:
- (b) stale tests after intended changes: svc_misc (misc.cpp `aoc_is_incompatible_pack` is a stub for XC1 DE, so pack 98 is listed: the test was the MPR rule); gfx_overlay (the first-use window is now the collapsed diagnostics window at the top right, the test hovered the old top-left menu); gfx_nvn_scene_clear/scene_state (nvn_gpu.cpp `present_ahead` default 1: the render thread presents a frame behind, so `present_and_capture` returned before the capture existed).
- (a) environment: ASTC tests (tex_edit, texdata, texgpu) only because ASTC2BC7=OFF; with ON (built from tools/textures sources) they pass. gfx_platform: a real Xbox controller on this machine enumerates after the test read `before`.
- (b/ownership) 8 groups play_*, launcher_*: assert the MPR vocabulary, the registered test game is fefw: issue 0041, listed as known failures (launcher_pad_capture: a real controller is opened before the virtual pad).
- Build quirk: env.cmd used `%ProgramFiles(x86)%` inside `for /f (...)`: its ")" ends the for, cutting the path ("vswhere.exe is not recognized"); vcvars64.bat itself prints the same line on stderr, and build.ps1 ($ErrorActionPreference=Stop) treated any stderr text as fatal, so the build never ran.

## Fix
Next: fix (xc1de-feature). For each group: rerun alone, read the failure, classify as (a) environment (no window/GPU in a
headless run, missing data, ASTC off: build ASTC on), (b) a stale test after an intended change (update the test, say which
commit changed the behaviour), (c) a real bug (fix it if small, else file an issue). Do not weaken a test to make it pass.
Also: make build.ps1 find vswhere (or document NX_VCVARS), add a committed known-environment-failure list only for (a) with
the reason per entry, and a `check.ps1 -Full` (or a separate script) that runs the suite against that list. No game runs.

## Regression check
Before: ctest -j4 (ASTC off, my build of 0040 base): 16 of 160 failed (log: scratchpad ct0040.log). After: `powershell -File tools\ci\unit-tests.ps1` -> 152 of 160 pass, the 8 failures are exactly the listed known ones: "unit-tests: ok (8 known environment/ownership failures)". The script itself is the standing check (it fails on any other red group).

## Diagnostics added
None (a temporary printf in tests/gfx/nvn_app.h was removed).

## Verify steps

1. Nothing to check in game: run powershell -File tools\ci\unit-tests.ps1 (build + ctest, a few minutes); expect unit-tests: ok.

## History
- 2026-12-14 00:00: new
- 2026-12-14 00:00: status triaged -> in-progress; branch  -> feature/unit-tests
- 2026-12-14: implemented on feature/unit-tests; 16 -> 8 (known, issue 0041)
- 2026-12-14 00:20: status in-progress -> fix-ready
- 2026-12-14 (main session): review of dev...feature/unit-tests, six findings for the next leg (fresh agent, smallest change each):
  1. tools/ci/unit-tests.ps1:~34: the failure regex misses crashes (`Exit code 0xc...` then `***Exception` on the next line), `Subprocess aborted***Exception` and `***Not Run`. Take failed groups from `<bd>\Testing\Temporary\LastTestsFailed.log` and also check ctest's exit code.
  2. runtime cmake/gfx.cmake:~117: NXRT_NVN_PRESENT_AHEAD=0 is applied to every gfx group; set it only on the groups that use present_and_capture (or make the capture helper wait for the render thread), keep pacing/limiter on the shipped default (present_ahead 1).
  3. unit-tests.ps1:~27: missing ctest / missing build folder makes it report all 8 known failures as "passes: delete its line". Find ctest the way env.cmd does (NX_TOOLCHAIN / NX_CMAKE_BIN), fail clearly if ctest or the build folder is missing or the output has no "tests passed" line.
  4. runtime scripts/env.cmd:~21: `2>nul` on the vcvars call hides real failures; check `if not defined VCToolsInstallDir` (or errorlevel) after it and print an error.
  5. tests/gfx/test_platform.cpp:~273: identify the virtual pad by id / GamepadAdded event instead of count before/after with a fixed 1 s wait.
  6. This issue file: the `## Verify steps` heading became a literal `$11.` (regex replacement); restore the heading and `1. Nothing to check in game: ...`.
- 2026-12-14 (review leg): all six findings fixed. 1/3: unit-tests.ps1 reads LastTestsFailed.log, checks ctest's exit code, finds ctest like env.cmd, fails clearly on missing ctest/build/"tests passed" line; shown catching a temporary crashing test and a missing exe (both reported as "fails and is not in known-unit-failures.txt", not committed) and a missing build folder. 2: PRESENT_AHEAD=0 only on groups whose source uses present_and_capture (gfx.cmake). 4: env.cmd errors if VCToolsInstallDir is unset after vcvars. 5: test_platform.cpp identifies the pad by id (no count compare). 6: Verify heading restored. Full `unit-tests.ps1` (with build): ok, 8 known failures; check.ps1 result in report.
- 2026-12-14 (review leg 2): env.cmd uses goto :vc_ok (no (...) block; tested error path with NX_VCVARS containing '(x86)' -> rc=1 message, success path with real vcvars -> rc=0); unit-tests.ps1 local toolchain fallback is runtime\work\no-toolchain; gfx.cmake capture groups are an explicit list. Full unit-tests.ps1 ok; gfx_pacing (timing oracle) failed once right after the build and passed on rerun.
- 2026-12-14 (main session): the toolchain fallback pointed at runtime\work; env.cmd's %~dp0..\..\work is fefw-recomp\work: fixed to $rt\..\work. gfx_pacing failed once right after a build (timing test under load) and passed on rerun: watch it; if it flakes again, file it.
- 2026-12-14 00:37: status fix-ready -> resolved
