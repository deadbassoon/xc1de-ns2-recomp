---
id: 0020
title: Dead SDL pump helper in features/input.cpp
type: chore
status: resolved
severity: S4
area: input
found_in: dev@75e561f
branch: feature/sdl-pump-dead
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
Found while splitting xc1de_boot.cpp (issue 0003, moved unchanged): `pump_platform_events()` and the
`extern "C" void SDL_UpdateGamepads(void)` declaration in `xc1de/src/features/input.cpp` have no caller. Their comments
say the live source pumps SDL's queue, but play mode pumps it on the main thread instead (see the gamepad comment in
`LiveInput::live`). The helper still reads `XC1DE_NO_SDL_PUMP` (an allow-getenv.txt entry), so removing it also shrinks
that list. The LiveInput comment block ("refreshed here with SDL_UpdateGamepads") is stale the same way.

## Repro
1. `git grep -n "pump_platform_events\|SDL_UpdateGamepads" xc1de/src`: only the definitions and a comment.

## Expected / Actual
- Expected: no dead code, comments describe what pumps SDL.
- Actual: an unused helper, an unused declaration, a dead switch (`XC1DE_NO_SDL_PUMP`).

## Evidence
`xc1de/src/features/input.cpp` (after 0003 merges): the helper near the top of the anonymous namespace.

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->
Dead code left from before play mode pumped SDL on the main thread: `pump_platform_events()` and the
`SDL_UpdateGamepads` declaration in `xc1de/src/features/input.cpp` (~208-228 before the fix) had no caller (`rg
pump_platform_events` found only the definition), and the LiveInput comments still described the old pump.

## Fix
Removed the helper, the declaration and the `XC1DE_NO_SDL_PUMP` entry in `tools/ci/allow-getenv.txt`; rewrote the
LiveInput header and keyboard-focus comments. Commit 94f9605 on feature/sdl-pump-dead.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->
Not applicable: removing uncalled code has no behaviour to regress. The build (an unresolved caller would fail to link)
and check.ps1 (the getenv allow list shrinks to 25) are the check; smoke F:/Games/XB/work/sandbox/sdl-pump-dead/runs/20261214-012137 PASS.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
None (no user-visible change).

## History
- 2026-12-11 14:31: new
- 2026-12-14 (main session): removed pump_platform_events, the SDL_UpdateGamepads declaration and the allow-getenv entry for XC1DE_NO_SDL_PUMP; rewrote the LiveInput header and focus comments (play mode pumps SDL on the main thread). Proof: build-dll, check.ps1, smoke below.
- 2026-12-14 (main session): smoke F:/Games/XB/work/sandbox/sdl-pump-dead/runs/20261214-012137 PASS (0 errors); review low clean. Merged into dev; resolved (no user-visible change).
- 2026-12-14 01:26: status fix-ready -> resolved
