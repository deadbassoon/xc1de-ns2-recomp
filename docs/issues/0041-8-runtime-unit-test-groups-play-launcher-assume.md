---
id: 0041
title: 8 runtime unit-test groups (play_*, launcher_*) assume the MPR game vocabulary, not fefw
type: chore
status: resolved
severity: S4
area: tooling
found_in: dev@ec43153
branch: feature/unit-vocab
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
Found by issue 0040. Eight ctest groups (play_config, play_engine, play_pad, play_pad_live, play_ui, launcher_bindings_edit, launcher_tweaks, launcher_pad_capture) assert the MPR game's vocabulary (act names fire/missile/jump, [tweaks], 26 key rows, SOUTH = Switch A by default). The runtime registers fefw as the test game (NXRT_TEST_GAME, games/fefw), which has other names, so ~100 checks fail (play_config alone: 39 cases). They are listed in tools/ci/known-unit-failures.txt. Fix: rewrite the expectations against the fefw vocabulary (or a test-only vocabulary), or register a test vocabulary in the tests. launcher_pad_capture also fails because a real controller is attached on this machine (opened before the virtual pad). Upstream-owned tests: a rewrite diverges from upstream.

## Repro
1. `powershell -File tools\ci\unit-tests.ps1` (runtime build in `third_party/fefw-recomp/runtime/build/release`, issue
   0040's configuration): the 8 groups fail and the script passes only because each is listed in
   `tools/ci/known-unit-failures.txt`. Not re-run in triage (evidence from issue 0040's run of 2026-12-14; no game needed).
2. One group alone: `ctest -R play_config --output-on-failure` in that build folder: ~39 failed cases naming fire /
   missile / `[tweaks]`.

## Expected / Actual
- Expected: the 8 groups pass on this build and their lines leave known-unit-failures.txt (the file may only shrink).
- Actual: they assert Metroid Prime Remastered's vocabulary while the tests register fefw; launcher_pad_capture also
  sees this machine's real controller before the virtual pad.

## Evidence
- Test game: `third_party/fefw-recomp/runtime/CMakeLists.txt:42-44` (`NXRT_TEST_GAME` default `fefw`), `:127-137`
  (`NXRT_TEST_GAME_REGISTER`, called by `tests/test_main.cpp` before the first test). `games/` has fefw and xc1dens2, no mpr.
- Vocabulary API: `RT/src/gfx/play/play_types.h:11` (points at `games/mpr/mpr_vocabulary.cpp`, absent here), `:350`
  (`Info::play_defaults->vocabulary`), `:358-380` (`GameVocabulary`, `game_vocabulary()`).
- Tests: `RT/tests/gfx/test_play_config.cpp`, `test_play_engine.cpp`, `test_play_pad.cpp`, `test_play_pad_live.cpp`,
  `test_play_ui.cpp`; `RT/tests/launcher/test_bindings_edit.cpp`, `test_tweaks.cpp`, `test_pad_capture.cpp`. Identical to
  upstream `origin/main` except `test_play_config.cpp` (+11 lines ours), so upstream fails the same way.
- launcher_pad_capture: the same class as 0040's gfx_platform fix (`RT/tests/gfx/test_platform.cpp` ~273: find the
  virtual pad by id / GamepadAdded, not by count).
- Proposed fix (smallest divergence, upstreamable): a test-only defaults fixture with the words the tests assert (acts
  fire / missile / jump, a `[tweaks]` section, the 26 key rows, SOUTH = Switch A) registered by these groups instead of
  the `NXRT_TEST_GAME`'s, so the test bodies stay as upstream has them; launcher_pad_capture identifies the virtual pad by
  id. Delete each group's line from known-unit-failures.txt as it turns green (`tools/ci/unit-tests.ps1` fails on a
  listed group that passes). RT changes into `MODIFICATIONS.md`; a candidate for 0028's upstream PR set
  (`docs/plans/upstream-pr-texts.md`).
- Related: 0040 (resolved: found these, made the list), 0015, 0028.

## Root cause

<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->
The 8 groups were written against the MPR game module (factory controls.ini, acts fire / missile / jump, 26 launcher rows, [tweaks]), which this tree does not have; the registered test game (fefw) carries no play defaults at all. On top of that the fork's runtime moved on without these tests: fps key F10 and the rev 1-3 value migrations, 40 ms wheel pulse, hdr/upscale words and the [upscale] quality key, fps detail 0..3, the category-button settings page (no tab bar), and pad_capture / pad_live saw this machine's real controller.

## Fix
Test only, no runtime change. `tests/play_test_game.h` (new, shared) builds a test-only copy of the registered game's Info with play_defaults (vocabulary, factory text, additions/changes); `NXTEST_GROUP_SETUP(fn)` (test_framework.h / test_main.cpp) runs it before each case of the 8 groups and test_main restores the registered game after. Expectations updated to this runtime where it differs (see MODIFICATIONS.md row); play_ui drives the category buttons by mouse; pad_capture waits for the virtual pad by id; pad_live ignores other controllers (SDL ignore-except 045E:028E) and uses the fixture's frame hook site. known-unit-failures.txt is now empty. Also (coordinator request): fixed %TEMP% names made unique per process in test_watchdog, test_audio_sink_opts, test_cheats, test_hdr_capture, test_hdr_tonemap_patch, test_hdr_tonemap_scene, test_nvn_shaderint, test_nvn_shaders, test_play_config, test_play_pad_live (parallel unit-test runs collided).

## Regression check

<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->
Before: `tools\ci\unit-tests.ps1` ok only through the 8 known failures (160 groups, 8 failing). After, with the file emptied: `100% tests passed, 0 tests failed out of 160`, `unit-tests: ok (0 known ...)`; `tools\ci\check.ps1` ok. (The lines left in the file make the script fail "listed as a known failure but passes", which is the guard.)

## Diagnostics added

<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->
None (temporary debug prints removed).

## Verify steps

<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1. Nothing to check in game (test-only); run `powershell -File tools\ci\unit-tests.ps1`: expect 0 known failures.

## History
- 2026-12-14 00:18: new
- 2026-12-14 02:07: status new -> triaged; severity S4 -> S4; area tooling -> tooling
- 2026-12-14 02:10: triaged (xc1de-triage): no duplicate (0040 is the parent, resolved). S4 tooling: the suite is green only through the known-failures list, so these groups guard nothing today (play_* covers our F1 / bindings code). Repro from 0040's run, not re-run. Entry points: runtime CMakeLists.txt:42-44 / :127-137, play_types.h:350-380, the 8 test files.
- next: fix (xc1de-feature: a test-only vocabulary/defaults fixture registered by the play_* / launcher_* groups, pad capture by id; unit-tests.ps1 green with known-unit-failures.txt emptied of these 8 lines).
- 2026-12-14 02:25: status triaged -> in-progress; branch  -> feature/unit-vocab
- 2026-12-14: fix-ready (xc1de-feature). Candidate for 0028 upstream set: test_framework/test_main hook + play_test_game.h; the expectation updates are fork-specific.
- 2026-12-14 02:52: status in-progress -> fix-ready
- 2026-12-14 (main session): review (dev...feature/unit-vocab), four findings, all test-only; next leg fresh (the first leg passed ~100 turns). Decisions:
  1. test_play_ui.cpp ~305 gamepad nav: do not lean on the tab left by earlier cases (draw_settings_page keeps a static Page). Put the page on a known tab first (click category 0 / L1 until Display), then the exact R1 count the comment names. Must pass both in the group and alone (`nxrt_gfx_tests play_ui.gamepad_dpad_nav_stays_in_rows_pane`): run both.
  2. test_play_ui.cpp ~402 draw_all_tabs / click_category_tab: confirm each click opened the tab (active tab id, or a tab-specific widget) and return false (CHECK) when not, also when the window is not found.
  3. test_play_pad_live.cpp ~313: set the device filter through SDL_SetHint(SDL_HINT_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT) (not _putenv_s, which SDL may never see once it started), and reset it when the group ends. Make sure the PadKind probe pads (054C:0CE6, 045E:02EA) stay visible: virtual joysticks may be exempt; if not, add their ids. Prove it with `nxrt_gfx_tests --all` (SDL started by earlier groups) as well as ctest.
- 2026-12-14 (xc1de-feature, second leg): the three review decisions done, test-only. (1) gamepad nav test: `active_tab_of(window)` reads the selected category button from the window's draw list (gold outline; the page's tab is a static); the test L1s back to Display first and checks tab 1 / tab 5 after the R1s. The old "3 more R1" only worked from a leftover tab: from Display, Gameplay (tab 4) has fewer than 8 cards, so four more R1 (Overlay) are used. (2) `click_category_tab` returns whether the clicked button became selected (needs 2 frames after release: the page tests selection before handling the click); `draw_all_tabs` CHECKs it and returns false, also when the window is missing. (3) pad_live: `SDL_SetHint(..IGNORE_DEVICES_EXCEPT, "045E/028E,054C/0CE6,045E/02EA")` instead of _putenv_s (probe pads included); a last case `zz_the_device_filter_is_cleared...` resets it. Proof: unit-tests.ps1 100% (160 groups, 0 known); play_ui nav test alone and in group pass; `nxrt_gfx_tests --all`: all play_ui (7) and play_pad_live (10) OK, 7 gfx_nvn_* GPU-case failures unrelated to these files (scene_clear/scene_state/shaderint; not run on dev for comparison); check.ps1 ok.
- 2026-12-14 03:13: status fix-ready -> resolved
- 2026-12-14 (main session): review-fix leg reviewed clean (low); merged into dev; resolved (tooling, nothing in game).
