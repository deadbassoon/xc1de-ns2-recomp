---
id: 0029
title: Port ui_probe, fx_arena_probe and fps_load_trace onto the reviewed feature code
type: chore
status: triaged
severity: S4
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
Found in issue 0028 leg 6 (the integration branch `next`). Three debug-mode probes that dev has were not carried onto `next`,
because the code they live in was redesigned by the PR reviews and dev's hunks no longer fit:
- `[xc1de] ui_probe` (dev's `xc1de/src/features/ui_lerp.cpp`, namespace `ui_probe`: UI update / draw and ring-index rates, its summary
  thread and counters). `next`'s ui_lerp is E4's reviewed version (`ui_lerp_state.h`, armed only above 60 fps); F10 A/B is carried.
- `[xc1de] fx_arena_probe` (dev's `fx_arena.cpp` `probe_frame`: arena use per second). `next` has E9's fixed-pool design.
- `[xc1de] fps_load_trace` / `XC1DE_LOAD_TRACE` (dev's `framerate.cpp`: every loader init / destruction, backtraces, arming at 60 fps).
  `next` has E2's guard with the review's unmap-epoch fix.
Their keys were taken out of `kDebugKeys` and `config/key-docs.tsv` on `next` (nothing reads them). Port each onto `next`'s code
(debug mode only, listed in kDebugKeys), using dev's version (tag `dev-pre-0028` once made) as the reference.

## Repro
1. On dev: `rg -n "ui_probe|fx_arena_probe|fps_load_trace|XC1DE_LOAD_TRACE" xc1de/src third_party/fefw-recomp/runtime/src/diag/config.cpp config/keys.tsv`
   finds only the unrelated `[nvn] ui_probe_from`; the same search at tag `dev-pre-0028` finds the three probes in 9 files.
2. After the port: `agent-run.ps1 -DebugMode -Set xc1de.ui_probe=1` (title screen is enough) logs the `ui probe` lines;
   `-Set xc1de.fx_arena_probe=1` logs `fx arena:` once a second; `-Save film-0027 -Set xc1de.fps_load_trace=1` logs the
   load guard's inits / destructions on the area load. Without `-DebugMode` none of them arms.

## Expected / Actual
- Expected: the three debug-mode probes exist on dev's (formerly `next`'s) reviewed code, listed in `kDebugKeys` and the key tables.
- Actual: `next` became dev without them; their keys are gone, nothing reads them.

## Evidence
- `next` is now dev: `next` (65c0c0e) is an ancestor of dev@7d583f1, the reference tag `dev-pre-0028` (ad36ba5) is not.
  So the target is dev itself, the reference is the tag.
- Reference (at `dev-pre-0028`): ui_probe `xc1de/src/features/ui_lerp.cpp:28-441` (namespace `ui_probe`), `ui_lerp.h:7-14`,
  `boot.cpp:495` (install), `debug_keys.cpp:113` (F10); fx_arena_probe `fx_arena.cpp:112, 214-255` (`probe_frame`),
  `:312, :338`; fps_load_trace `framerate.cpp:106, 458-459`; keys `RT/src/diag/config.cpp:103`, `config/keys.tsv` 521 /
  526 / 540.
- Targets on dev: `xc1de/src/features/ui_lerp.cpp` (namespace `xc1de_ui_lerp`: `draw50` :67, `wrap` :95, `toggle_lerp`
  :109, `install` :119; state in `ui_lerp_state.h`, armed only above 60 fps); `fx_arena.cpp` (fixed pool,
  `fx_arena_rules.h`); `framerate.cpp` load guard with the unmap epoch (:270-381); `kDebugKeys` at
  `RT/src/diag/config.cpp:102`; `config/keys.tsv` (+ key-docs via `tools/ci/config_table.py`).
- Drop the `XC1DE_LOAD_TRACE` env on the way: config key only (CLAUDE.md: no new raw getenv).
- Use: ui_probe is the instrument for issue 0013 (battle HUD stepped above 60 fps); fx_arena_probe for effect-arena
  work (it came from 0026); fps_load_trace for the load guard (crashes on loads at 120 fps). Port ui_probe first, or
  together with 0013's dispatch.
- Related: 0028 (the realign, plan `docs/plans/upstream-realign.md`), 0030 (review findings in the same debug-mode
  carry layer: keep separate).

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
- 2026-12-13 04:10: new
- 2026-12-14 02:07: status new -> triaged; severity S4 -> S4; area tooling -> tooling
- 2026-12-14 02:10: triaged (xc1de-triage): no duplicate (0030 covers bugs in the carried debug code, not these three probes). S4 tooling. `next` has become dev, so the port target is dev and the reference is tag dev-pre-0028; positions of both written, check commands in Repro. Related: 0028, 0030, 0013 (needs ui_probe).
- next: fix (xc1de-feature: port the three probes from dev-pre-0028 onto dev's ui_lerp / fx_arena / framerate code, debug mode only, keys back in kDebugKeys and keys.tsv, env var dropped; one commit per probe, agent-run -DebugMode shows each one's lines).
