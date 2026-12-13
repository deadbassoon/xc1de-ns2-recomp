---
id: 0028
title: Realign with upstream 0.0.3 and split our changes into upstream-style PRs
type: chore
status: fix-ready
severity: S4
area: tooling
found_in: dev@9c39afc
branch: feature/upstream-realign
plan: docs/plans/upstream-realign.md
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
The user (2026-12-12): bring the workspace in line with upstream (`origin/main`, release 0.0.3 at f814202; local `main`
fast-forwarded to it) and reintroduce our changes so they can be offered upstream as pull requests that follow upstream's
`CONTRIBUTING.md`. The user will make a separate GitHub account for the PRs; nothing is pushed from here.

Upstream's PR rules (`git show origin/main:CONTRIBUTING.md`): one change per PR, one atomic commit per change, commit
message one short English line; no game-derived data (`tools/ci/check_no_game_data.py`, `tools/ci/game_data_allow.txt`,
`.github/workflows/check.yml`); a `third_party/fefw-recomp/MODIFICATIONS.md` row for every runtime change; tests that run
without the game (`tools/tests`, the runtime's ctest) for the behaviour changed; the GPU, driver and upscaler tested on with
measured numbers and what could not be tested; credit and licence for code taken from elsewhere.

## Repro
1. `git rev-list --count main..dev` = 163 (126 non-merge), `git diff --stat main...dev`: 194 files, +14373/-6334.
2. `git merge-tree --write-tree --name-only dev origin/main`: 11 conflicting files (config/keys.tsv, MODIFICATIONS.md,
   runtime docs/CONFIG.md, framegen_ffx.cpp, nvn_gpu_internal.h, nvn_gpu_texture.cpp, nvn_pipeline.cpp, fs_romfs.cpp,
   tests/gfx/test_nvn_texgpu.cpp, tools/setup/xc1de_setup.py, xc1de/src/xc1de_boot.cpp).

## Expected / Actual
- Expected: a new line of history based on `origin/main` that carries everything `dev` has, made of (a) one branch per
  upstream-able change, each a single commit in upstream's style, applied in dependency order, and (b) a local-only layer
  for our own workflow (docs/issues, docs/plans, .claude agents and skills, CLAUDE.md, tools/dev, the dev panel?) that is
  never offered upstream.
- Actual: `dev` is our fork's history: multi-line messages, issue/plan bookkeeping mixed with code, merge commits.

## Evidence
- Commit topics on dev (`git log --format=%s main..dev --no-merges`): issue 0027 (22), issue 0026 (13), Plan (11),
  XC1 DE NS2 (9), [xc1de] ui_probe (6), issue 0019 (4), 120 fps (3), Dev panel (3), ui_lerp (2), issues 0001-0005 ...
- Upstream has no `grass_distance`, `draw_distance` or `ui_lerp` keys: our graphics multipliers, the 120 fps frame-rate
  work and the UI interpolation are ours. Fixes for them (0026's fx_arena) only make sense in a PR together with or after
  the feature they fix.

- Phase 1 inventory (2026-12-12, xc1de-investigator) [measured]: 129 non-merge commits on dev, 61 of them bookkeeping only;
  the 11 conflicts mapped to their owning PR with a resolution (plan, "Context"); upstream 0.0.3 still lacks every fix
  inventoried (watchdog registry, NVN2 test expectations, [nvn] defaults never applied on NS2, -O1 + old helper headers).
- origin/main's `tools/ci/check_no_game_data.py --root .` on this branch: `clean (1781 files checked)` [measured].

## Root cause
Not a defect: a chore. Phase 1 result is `docs/plans/upstream-realign.md`: 24 candidate PRs in 6 groups (A standalone runtime
fixes, B setup/build perf, C xc1de structure, D config/diagnostics infra, E game features, F dev panel), each with commits,
files, dependencies, conflicts, tests and numbers; a `carry` layer (probes, maybe keys.tsv generator / dev panel) and a
`local` workflow layer; the branch layout and the phase 2 steps. The structural risk: our split of xc1de_boot.cpp (C3) and
the removal of the XC2-era code (C2) sit under every game-feature PR; if upstream declines them, all E PRs are re-cut.

## Fix
Phase 1 (this leg, xc1de-investigator, no code changes): write `docs/plans/upstream-realign.md` on this branch:
1. Inventory: group every change in `main...dev` (by file and hunk where a file mixes topics) into candidate PRs, each with
   title (one line), the commits and files it comes from, what it depends on, which upstream files it touches that 0.0.3
   also changed (the 11 conflicts), the test it has or needs (runs without the game?), the measured numbers we already have
   (agent-run runs, issue files), and what is missing for upstream's checklist.
2. A local-only list: what stays ours (issue tracker, plans, agents, skills, CLAUDE.md workflow, dev scripts), and anything
   that must not go upstream (game data check: run `py -3 tools/ci/check_no_game_data.py` from origin/main against dev).
3. Order: the PR sequence (dependencies first) and the proposed branch layout: `pr/<topic>` branches from origin/main (each
   one commit), `local` (the workflow layer), and a new integration branch = origin/main + PR branches + local that
   replaces `dev` once it reaches parity (build, check.ps1, agent-run smoke, the 0026/0027 regression checks).
4. Open questions for the user (commit identity and trailers for PR commits, whether the dev panel and launcher changes
   go up, anything upstream would likely reject).
Phase 1 done (plan written). **Needs the user**: the 8 open questions at the end of the plan (commit identity and
trailers, C2/C3 asked upstream first?, keys.tsv generator, dev panel/debug mode, launcher bits, probes, likely rejections,
GPU/driver for the PR template).
Phase 2 (after the user approves the plan): build the PR branches and the new integration branch, per the plan.
Out of bounds in phase 1: no new branches besides this one, no rewriting or resetting `dev` or `main`, no pushing.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->
A chore, no new defect: the integration branch `next` is checked with the existing regressions instead: 0026
(`tests/tt/event_theater_0026.tt` at max multipliers) and 0027 (`tests/tt/film_0027.tt` + `tools/dev/film_slots.py`) at 120 and 60 fps,
plus every PR's own before/after check (plan Status, legs 1-5). Results of leg 6: plan Status, "phase 2 leg 6".

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->
None new. The carried probes (film_slot_trace, trace_tex_size/heal, poke file, fade probe, F10) are existing debug-mode keys;
ui_probe, fx_arena_probe and fps_load_trace are not carried yet (issue 0029).

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1. Install from the `next` worktree (`.claude/worktrees/next`, branch `next`); run Set up once: it relinks `xc1de_boot.exe` with
   upstream's `-O1` flags (B1 dropped; measured equal), then start the game.
2. F1: the Graphics tab lists the game's options (draw / LOD / grass distance, AO, SSR, bloom ...); change one, Apply & Save,
   restart: it is kept. A value set in nxrt.ini that no row offers (e.g. `draw_distance = 2.5`) survives saving another option.
3. F1 with Debug mode on: F3 shows the dev panel strip at the right edge; F6 flips its pinned row; F10 at 120 fps turns the menu
   interpolation off and on (log `ui lerp: F10 -> OFF/ON`). Debug mode off: F3 / F9 / F10 do nothing. (Known: F10 also toggles the FPS counter, and clicks/typing in the strip reach the game: issue 0030, not a 0028 regression.)
4. 120 fps with the display at 120 Hz: Colony 9 runs at ~116 fps, menus slide smoothly, a film plays without flicker, a save loads
   and an area change does not crash.
5. A mod with its own `romfs/monolib/shader/lib_nx.ini`: with a graphics option set (e.g. bloom off) the log says the overrides are
   laid over the mod's file, and the mod's other keys still apply.
6. Shadow quality 2x / 4x in F1 applies at once without stutter after the first second.

## History
- 2026-12-12 17:10: new
- 2026-12-12 17:11: status new -> triaged
- 2026-12-12 17:11: status triaged -> in-progress; branch  -> feature/upstream-realign; plan  -> docs/plans/upstream-realign.md
- 2026-12-12 18:00: phase 1 inventory and plan written (xc1de-investigator); waiting on the plan's open questions
- 2026-12-12 17:27: status in-progress -> in-progress
- 2026-12-12 19:30: phase 2 leg 1 done: pr/* branches A1-A5, A7, B1, B2 built and tested (A6 already in upstream 0.0.3, dropped); results in the plan's Status
- 2026-12-12 20:30: leg 1 review fixes: B1 `-mcpu=native` for this CPU (ce35e0a), A2 overflow-thread fault is a second exception at once (3d6bdb4), B2 helper-header hash in both object caches, rebased on B1 (2a23540); results in the plan's Status
- 2026-12-12 18:38: phase 2 leg 2 done: pr/nvn-launch-defaults fe11084 (C1, offered), pr/xc1de-remove-xc2-code e056946 (C2), pr/xc1de-split-boot c01886a (C3; C2/C3 held per Decision 2); builds, unittest, guard, ctest (baseline 77/124) and 60 s smokes PASS on all three; C1's effect masked in agent-run by the install's nxrt.ini; results in the plan's Status
- 2026-12-12 23:50: leg M follow-up: B1 measured against upstream's real baseline (a: -O1 x86_64+cx16+fma, b: -O1 native, c: -O2 native): no difference at 120 fps; -O2 dropped from pr/setup-o2-native (5252417), recommend dropping B1 altogether. B2 pinned vs fefw: 84-88 vs 116 fps (keep B2). B2 no-game test added (pr/fefw-helper-headers d808376). Numbers in docs/plans/upstream-realign.md "leg M follow-up".
- 2026-12-13 01:00: phase 2 leg 3 done: pr/env-switches-config 0d432ca (D2) and pr/config-live-values 1fa0751 (D3) on origin/main, independent; pr/debug-mode ea1f698 (D1, carried) on their merge 049d3c2; ctest 77/124-125 (the 47 gfx SegFaults), guard clean, smoke PASS 0 errors; details in the plan's Status
- 2026-12-13 02:00: phase 2 leg 4 done (xc1de-feature): pr/film-slot-fix 1421a6a (E1, on C3), pr/film-slot-mono 6320546 (E1 on C1: the one for the PR text), pr/xc1de-120fps 335881d (E2, on C3), pr/xc1de-ui-lerp 535ad8e (E4, on E2); 0027 regression PASS with the fix / FAIL without at 60 and at 120 target (this display presents 60/s), E2 120 fps save-load smoke PASS with the load guard firing, ctest 77/124 (+A1: 124/124), unittest OK, guard clean; details in the plan's Status

2026-12-13: leg 4 review fixes (epoch bump after unmap, ui_lerp same-frame input, draw50 restore): pr/xc1de-120fps 88bf2eb, pr/xc1de-ui-lerp fdec7b8. Details in docs/plans/upstream-realign.md Status.
- 2026-12-13 01:56: phase 2 leg 5 done (xc1de-feature): pr/gfx-shadow-scale 415b054 (E5), pr/romfs-generated-layer 4a7a263 (E6), pr/play-game-options 8e2ef12 (E7) on origin/main; pr/xc1de-graphics-options 7a69071 (E8) on C3 + E5-E7 merges; pr/xc1de-map-distances 4e669b7 (E9) on E8; ctest (A1 applied) all pass but known groups, new tests shadow_scale/render_scale/romfs layer/play_game_options pass; unittest OK, guard clean; smokes PASS (E5, E6, E8 options); 0026 regression on E9 FAIL with fx_arena_kb=0, PASS default; E9 sites need a re-lift upstream; details in the plan's Status
- 2026-12-13 03:00: leg 5 review fixes (xc1de-feature): six findings fixed; E5 99f6754, E7 151a111, E8 7f037de (on the redone local merge a53104f), E9 a83e3c3; tests and runs in the plan's Status. Dev has the same code for all six (not changed).
- 2026-12-13 03:05: leg 5 second review fixes (xc1de-feature): E5 8330686 (shadow-map scale state as a whole: cap for pass-forced lowering, freeze per setting epoch on a failed remake, render_scale stays on once scaled), E7 56d3a86 (per-row touched flag), E8 f025246 on the redone local merge 2dd9361, E9 6d89935 (fx_arena enlarged() with a ready spare block, grass held per chunk otherwise); ctest, unit tests and the E5 / E8 / E9 0026 runs PASS; details and dev comparison in the plan's Status
- 2026-12-13 03:55: leg 5 third review fixes (xc1de-feature): E5 f78e15f (storage-image lowering passes forced), E8 5900381 on the redone local merge d09633d, E9 0a6bb99 (fx_arena: fixed pool of 4 blocks reserved at install, frame-time fallback early reuse / kernel block / game's arena last, X on the game's arena kept as an arena entry and counted only while drawn, kKept swept before pick and count; no-game test xc1de_fx_arena_rules); ctest 124/124, runs PASS (details in the plan's Status). Dev: none of the three apply as such (dev has no shadow-map cap and no grass gate).
- 2026-12-13 04:50: phase 2 leg 6 (xc1de-feature, Opus): integration branch `next` (worktree `.claude/worktrees/next`) = origin/main
  f814202 + 14 `--no-ff` merges of the final pr/* branches (A1-A7, B2, C3 with C1/C2, D2, D3, D1, E1, E4 with E2, E9 with E5-E8) + carry
  (8981421, a663b28: D4 keys generator, F1 dev panel, E3 frame gen off, film_slot_trace, trace_tex_size/heal, poke file, fade probe, F10)
  + local (927207d, copied from this branch, not merged: it starts from dev). Parity table and every check in the plan's Status:
  build ok, check.ps1 ok, ctest 129/129, fx_arena_rules ok, unittest ok, guard clean, launcher builds; smoke 60/120, 0026 at 120/60,
  0027 at 120/60 all PASS (presents capped at 60/s by the display; 120 judged by the 8.333 ms game step). PR texts:
  docs/plans/upstream-pr-texts.md. Not carried: ui_probe, fx_arena_probe, fps_load_trace (issue 0029). Status fix-ready: the user
  installs from `next` and verifies; then dev -> tag dev-pre-0028 and next becomes dev.
- 2026-12-13 04:41: status in-progress -> fix-ready
