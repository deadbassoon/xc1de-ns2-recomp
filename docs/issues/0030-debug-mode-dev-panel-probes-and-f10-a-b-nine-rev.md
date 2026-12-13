---
id: 0030
title: Debug-mode dev panel, probes and F10 A/B: nine review findings carried from dev
type: bug
status: triaged
severity: S3
area: tooling
found_in: dev@9c39afc
branch:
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
`/code-review medium` of `next`'s carry layer (8981421, a663b28; issue 0028 leg 6) found nine bugs. All are in debug-mode-only
code carried unchanged from dev (dev panel F1, the film / texture / gfx probes, the F10 UI-lerp A/B), so none is a regression
of the realign and none blocks `next`. Positions are on `next` (a3ecd8a).

## Repro
1. See each finding below; most need `[debug] enabled = 1` and the F3 strip.

## Expected / Actual
- Expected: debug tools do not leak input into the game, do not fight play-mode keys, and saves keep what the player chose.
- Actual: the nine findings below.

## Evidence
1. `xc1de/src/features/input.cpp` ~262 (keyboard ~317, touch ~403): LiveInput reads keys and the left button with
   GetAsyncKeyState, so clicks and typing in the dev panel strip reach the game (a touch under the panel, WASD/Enter in a text
   field moves or confirms). Only the mouse capture (~302) is gated. Fix: a runtime query "pointer over strip / text field active".
2. `xc1de/src/features/debug_keys.cpp` ~111: the F10 UI-lerp A/B is polled with GetAsyncKeyState, and play mode's `[fps]` key is
   also F10 (play_types.h ~235), so one press toggles both and saves fps.show to controls.ini. Fix: another key, or skip when it
   equals the [fps] key.
3. `RT/src/gfx/play/play.cpp` ~803: the dev panel A/B key (F6) is handled before the overlay, so it flips a pinned row under an
   open F1 page; the page's next Apply writes its stale value back. Fix: only when the overlay is hidden and no text field is active.
4. `RT/src/gfx/play/play_ui.cpp` ~257: a game option set unsaved from the dev panel counts as saved in F1 (load_game_options reads
   the in-memory config), so keeping it and pressing Apply & Save writes nothing. Fix: read the saved index from the ini, or
   remember the file value on unsaved applies.
5. `RT/src/gfx/play/play_rows.cpp` ~143: for_save puts the saved choice back for a row noted as unsaved, so a value first set
   unsaved in the dev panel and then kept on purpose in F1 is reverted in controls.ini. Fix: clear the row from UnsavedRows when a
   saved apply carries it.
6. `RT/src/gfx/nvn/api_cmd_state.cpp` ~105 and `nvn_replay.cpp` ~387: the film probe hashes 8 MB at an unvalidated bound address
   (access violation possible with `[nvn] film_slot_trace = 1`). Fix: nxrt::mem::is_mapped before hash_y.
7. `RT/src/gfx/nvn/nvn_replay.cpp` ~394: film_probe_flush reads the readback buffer without device().invalidate_buffer(rb)
   (flush_rt_cpu_readback does): wrong "DIFF" on non-coherent readback memory, misleading tools/dev/film_slots.py.
8. `RT/src/gfx/play/dev_panel.cpp` ~283: section_debug_keys calls config_peek for ~100 keys every frame even when collapsed
   (getenv, mutex, a recorded [debug] enabled read each). Fix: count only for open sections or cache per config_generation().
9. `xc1de/src/features/gfx_ns2.cpp` ~511 and ~652: `XC1DE_GFX_POKE_FILE` / `XC1DE_GFX_FADE_PROBE` are raw getenv (CLAUDE.md:
   no new raw getenv). Fix: `[xc1de] gfx_poke_file` / `gfx_fade_probe` through config_get_*, in kDebugKeys, drop the
   allow-getenv.txt lines.

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->
Per finding above (file:line given); all predate issue 0028 (dev has them).

## Fix
After `next` replaces dev. One xc1de-feature leg (Sonnet): the findings are the brief. Out of bounds: the PR branches
(pr/*): this is carry-layer code only.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-13 04:48: new
- 2026-12-13 04:49: status new -> triaged
