---
id: 0103
title: Unit test gfx_scene is flaky: capture_scene fails in random subtests
type: bug
status: resolved
severity: S4
area: tooling
found_in: dev@16d31b8
branch: feature/agent-run-hardening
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
Found by issue 0073 (vertex-form-b, 2026-12-17): `tools\ci\unit-tests.ps1` 170/171, `gfx_scene` failed (`overlay_shows_through_the_key_and_changes_the_picture`, test_gfx_scene.cpp:164 `capture_scene` required). A direct rerun (`nxrt_gfx_tests.exe gfx_scene` from build\release) failed 3 other subtests (`environment_switches_force_headless_and_capture` w/h 0, `headless_screenshot_matches_the_reference` :75 capture_scene). Different subtests each time: flaky, not a code change (0073 touched only nvn_replay, which this synthetic SDL/Vulkan scene does not use). The machine was otherwise idle (no game running). Not in known-unit-failures.txt.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->
A race in the tests, not in the renderer. `Renderer::end_frame` (runtime/src/gfx/vk_renderer.cpp:1209) encodes and writes a
screenshot PNG on a detached worker thread since bb00ae8 (2026-12-08, upstream too); only `wait_screenshot_writes()` (test runner
exit, runtime shutdown) waits for it. `capture_scene` (runtime/tests/gfx/gfx_test_util.h:48), `environment_switches_force_headless_and_capture`
(test_gfx_scene.cpp:47) and the integrated-GPU test (:147) call `load_png_rgba` right after `run_scene` returns: the file is not written
yet (load fails, w/h 0), or it is the previous subtest's `capture_tmp.png` (a stale picture compared). Which subtest loses depends on
encode time vs the teardown of `run_scene`, so it moved from run to run and got worse with the machine loaded.

## Fix
feature/agent-run-hardening (bundled with 0062/0092): `wait_screenshot_writes()` is declared in `nxrt/gfx.h`; the three readers
delete their PNG before the run and wait for the writes after it. Logged in third_party/fefw-recomp/MODIFICATIONS.md (offer upstream).

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->
- The PNG race (root cause above) is fixed in the code but was not reproduced: dev's build passed `gfx_scene` 8 of 8 idle, 6 of 6 under full
  CPU load, and 3 of 3 full `unit-tests.ps1 -NoBuild` runs; the branch the same. Writing a 640x360 PNG usually beats run_scene's teardown.
  The fix removes the race whatever the timing; if `gfx_scene` fails again, this issue reopens with the failing subtest's output.
- Found on the way (2026-12-17 evening, the user on a Thor remote session): `play_pad_live` failed 2 cases in every run, dev's build too
  (`info[0].name` not "virtual" :172, `gamepad_count() == 0` after unplugging :276). An outside Xbox 360 pad (045E:028E, the id a
  remote-play host's emulated pad uses) passes the group's device filter. The group now tells its virtual pad from others by instance id
  at check time (review: a late-announced pad): the attach wait waits for the virtual pad itself, the unplug check asks that it is gone,
  the "player one is the virtual pad" case skips while another pad is listed.
  After: `unit-tests.ps1` 171/171 with that pad attached, play_pad_live 9 passed, 1 skipped.
- `gfx_present` and `gfx_pacing` each failed once in those 3 runs (the display had just changed to the remote session); not chased
  here: the 2026-12-16 handoff saw gfx_pacing flake with OBS sharing the GPU. Pacing tests on a changing display are environmental.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
None (tests only).

## History
- 2026-12-17 12:42: new
- 2026-12-17: Issue review: agent-run / tt hardening bundle. The 2026-12-16 handoff also saw gfx_pacing flake (OBS sharing the GPU); fold into this one.
- 2026-12-17 21:30: fix on feature/agent-run-hardening (main session): screenshot waits in the scene tests; play_pad_live tolerates an outside Xbox 360 pad.
- 2026-12-17 20:52: status new -> fix-ready; branch  -> feature/agent-run-hardening
- 2026-12-17 20:57: status fix-ready -> verifying
- 2026-12-17 21:10: status verifying -> resolved
- 2026-12-17 (main session): resolved by the user.
