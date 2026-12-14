---
id: 0041
title: 8 runtime unit-test groups (play_*, launcher_*) assume the MPR game vocabulary, not fefw
type: chore
status: in-progress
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

## Fix

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-14 00:18: new
- 2026-12-14 02:07: status new -> triaged; severity S4 -> S4; area tooling -> tooling
- 2026-12-14 02:10: triaged (xc1de-triage): no duplicate (0040 is the parent, resolved). S4 tooling: the suite is green only through the known-failures list, so these groups guard nothing today (play_* covers our F1 / bindings code). Repro from 0040's run, not re-run. Entry points: runtime CMakeLists.txt:42-44 / :127-137, play_types.h:350-380, the 8 test files.
- next: fix (xc1de-feature: a test-only vocabulary/defaults fixture registered by the play_* / launcher_* groups, pad capture by id; unit-tests.ps1 green with known-unit-failures.txt emptied of these 8 lines).
- 2026-12-14 02:25: status triaged -> in-progress; branch  -> feature/unit-vocab
