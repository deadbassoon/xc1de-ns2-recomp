---
id: 0059
title: Skip rebuilding descriptor sets whose inputs did not change (0047 item 7)
type: feature
status: wontfix
severity: S3
area: fps
found_in: dev@477f590
branch: feature/set-skip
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
4-core track (user, 2026-12-14). Counts from issue 0052 (merged; read its findings: `[nvn] replay_stats=600` + `debug.enabled=1`
prints them): per frame 530 passes, 376 with one draw; replay 4.8 ms unpinned, 7.8 ms on the 4-core stand-in (process pinned to
0xFF000), draw setup 5.3 ms of it.
Set builds: 2690 per frame; 877 (33 %) are cache hits whose inputs equal the layout's last build, 3-4 % more miss with the same
inputs. Every draw resolves and hashes all bindings before the cache lookup (`build_set`, `bind_sets` in `nvn_replay.cpp`).

## Repro
1.

## Expected / Actual
- Expected: the repeats skip resolve + hash + lookup: ~-0.3 ms unpinned, more on 4 cores.
- Actual: rebuilt every draw.

## Evidence
All runs: DLL of feature/set-skip, `-Save film-0027 -Script tests\tt\perf_rotate.tt` unless said, ini `tests/ini/reference.ini`; folders under
`F:\Games\XB\work\sandbox\set-skip\runs\`. Measured turns, sampled frames, unpinned.

| run | settings off default (all -Set) | verdict | replay ms | sets us/draw (alloc+update) | skipped/frame | mismatches |
|---|---|---|---|---|---|---|
| `20261214-221359` (@d365ad7) | xc1de.fps=120, debug.enabled=1, nvn.replay_stats=600, nvn.set_skip_check=1, sched.render_place=3 | PASS, errors 0, 116.0 fps | 4.78-4.93 | 0.71-0.74 (0.21) | 430-450, all checked | 0 |
| `20261214-222147` (@96fa12f, skip on) | xc1de.fps=120, debug.enabled=1, nvn.replay_stats=600, sched.render_place=3 | PASS, errors 0, 116.0 fps, 1% low 99.5 | 4.87-4.98 | **0.66-0.69** (0.21) | 441-446 | 0 |
| `20261215-024243` (@96fa12f, skip off) | the same + nvn.set_skip=0 | PASS, errors 0, 116.0 fps, 1% low 99.9 | 4.62-4.69 | **0.65-0.67** (0.20) | 0 | - |
| `20261215-033958` save_pictures_0011.tt | -DebugMode, nvn.set_skip_check=1, nvn.replay_stats=600, sched.render_place=3 | PASS; `save_pictures_0011_check.py` PASS (corr 0.96/0.91/0.84) | | | ~92, all checked | 0 |
| `20261215-042550` film_0027.tt | -DebugMode, xc1de.fps=120, nvn.set_skip_check=1, nvn.replay_stats=600, sched.render_place=3 | PASS, errors 0 | | | ~158, all checked | 0 |

(@96fa12f had `set_skip` default on; the final DLL has it off.) Before (0052, dev): 877 hit+same of 2,690 builds, replay 4.81 ms.
The place: `mpfmap/ma0101` loaded in the perf runs. No `nvn.setskip` warning in any log.

**Result: correct, and no gain.** With the skip on, 445 of the ~880 hit+same builds a frame are skipped; the sets zone stays at
0.67 us/draw against 0.66 with it off (the replay total differs by run-to-run noise in the other direction, 4.9 vs 4.65 ms, in zones the
change does not touch). The skipped builds are the cheap ones: 1.8 bindings a set, each already answered by the resolve memo and the
last-view fast path, then one cache probe. Reading the environment for all ~1,100 texture sets a frame costs what 445 skips save.
What `texture sets built/frame by what changed` shows for the ones still built: bound textures 270, set cache emptied 256, no build
to compare 72, render targets 15, texture state 13, pools 2. The other ~400 hit+same builds are sets with buffers or storage images.
The time of the zone is in the ~1,430 cache misses a frame (alloc+update 0.4 ms): issue 0063.

## Root cause
Not a defect: overhead (0047 item 7, counted by 0052). The estimate (-0.3 ms) assumed a repeated build costs like an average one;
measured, the repeats are the cheapest builds and skipping them saves nothing measurable (Evidence).

## Fix
Built as asked, **left off by default** (`[nvn] set_skip = 0`) because it brings no gain; the reviewer decides whether to merge it off
(the counters are useful for 0063) or drop the branch.
- `RT/src/gfx/nvn/nvn_set_skip.h`: the dirty rules as data. `SetSkipMemo` per (layout, set) in `ProgLayout::set_memo`: a set whose
  bindings are all textures bound by slot (max 16) remembers the handles at its slots, the environment (`SetSkipEnv`: pools and their
  snapshot versions, texture state generation, colour attachments, set cache generation, sampler tuning, usampler rewrites, upscaled
  scene, fragment shader) and the set it got. `build_set` returns that set when all are equal; never with a feedback or 3D copy in use.
  Sets with buffers or storage images are always built (building them has effects: held results, write tracking, uploads).
- `g_tex_state_gen` (`nvn_core.h`), bumped in `nvn_gpu_texture.cpp` (image made / failed / aliased / remade / released, layout into or out
  of GENERAL, `gpu_written` flips), `nvn_gpu.cpp`, `nvn_texture_registry.cpp` (t->gpu dropped).
- Self-check: the first 2,000 skips and then one in 256 are built anyway and compared (`nvn.setskip` warning); the debug key checks all.
- Only `build_set` and its helpers changed in `nvn_replay.cpp`; nothing in pass begin/end, the limiter or render_place.
Not done: the pinned 4-core run (no gain unpinned to confirm), a session with fights (only the user can; the sampled check covers it),
event_theater_0026 (see History), shot pairs (the check compares the descriptor sets themselves, which is stricter).

## Regression check
- Unit: `RT/tests/gfx/test_nvn_set_skip.cpp`, group `gfx_nvn_set_skip` (7 tests: classification, skip only after a build with the same
  inputs, every environment field dirties, builds that are not remembered, a copy starts empty, sampled check, why a set was built).
  Before: the header does not exist (does not compile). After: `tools\ci\unit-tests.ps1`, `gfx_nvn_set_skip` 6 passed of 6 (@d365ad7; the
  7th test was added after, built with the DLL only: rerun). The same ctest run failed `gfx_present` (handle count) and `prewarm_detach`
  (child 0xC0000005) while a sandbox game was running; not rerun alone yet.
- Debug compare: `nvn.set_skip_check=1` runs in Evidence: 0 mismatches (perf_rotate, save_pictures_0011, film_0027).
- Numbers before/after: Evidence table (skip off `20261215-024243`, on `20261214-222147`).

## Diagnostics added
- `[nvn] set_skip_check` (debug key, `kDebugKeys`, `config/key-docs.tsv`): every skip is built anyway and compared. Stays with the feature.
- `[nvn] replay_stats`: the `set builds/frame` line also says `skipped N more (set_skip), M of them checked, K mismatches so far`; new line
  `texture sets built/frame by what changed: ... | hit+same builds of sets with buffers or images (not covered) N`. Promoted (same key).
- Log channel `nvn.setskip` (warning on a mismatch, first 20).

## Verify steps
1. Nothing to see in normal play: the feature is off by default and the build must look and run as before.
2. Optional (only if it gets merged for a later try): set `[nvn] set_skip = 1`, play a session with a fight, a film and menus; the log
   must have no `nvn.setskip` line.

## History
- 2026-12-14 22:03: new
- 2026-12-14 (main session): filed from 0052; next: fix (xc1de-feature).
- 2026-12-14 22:03: status new -> triaged
- 2026-12-14 22:03: status triaged -> in-progress; branch  -> feature/set-skip
- 2026-12-15 (xc1de-feature): implemented, measured (Evidence): correct in every checked run, no gain; default turned off; 0063 filed for
  the cache misses. event_theater_0026.tt: the command in its header names `xc1de.fx_arena_probe`, which is no longer a key (run refused);
  rerun without it, result below.
- 2026-12-15 07:48: status in-progress -> wontfix
- 2026-12-15 (main session): not merged. Correct but no measurable gain (Evidence), and it adds a texture-state generation
  bumped across five files for a default-off switch. Branch `feature/set-skip` (@d8fc2f4) stays as the reference: its
  `texture sets built/frame by what changed` counter can be taken over by 0063 if that work needs it.
