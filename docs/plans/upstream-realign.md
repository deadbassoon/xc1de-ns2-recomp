# upstream-realign

Issue(s): docs/issues/0028-realign-with-upstream-0-0-3-and-split-our-change.md - Branch: `feature/upstream-realign` -
Worktree: `.claude/worktrees/upstream-realign`

## Goal
A new line of history on `origin/main` (0.0.3, f814202) that carries everything `dev` has: (a) `pr/<topic>` branches, one
commit each in upstream's style (CONTRIBUTING.md: one change per PR, one atomic commit, one short English line, no game
data, a MODIFICATIONS.md row per runtime change, tests that run without the game, hardware + numbers), (b) a small
`carry` layer of our code that is not offered (yet), (c) a `local` layer for our workflow, and (d) an integration branch =
origin/main + pr/* + carry + local that replaces `dev` once it reaches parity. Phase 1 (this file) is the inventory and the
plan; phase 2 builds the branches after the user approves.

## Context and pointers
All [measured] by git on 2026-12-12 unless marked. `dev` = 98c36ea; merge base bb00ae8; `main` = origin/main = f814202.

- `main..dev`: 166 commits, 129 non-merge (incl. 0028's own); `main...dev`: 195 files, ~+14.5k lines. Of the 129, 61 touch
  only `docs/issues` / `docs/plans` (bookkeeping, local). Upstream since the base: 11 commits, 74 files.
- `git merge-tree --write-tree --name-only dev main`: 11 conflicts. Each, with what it is and which PR below owns it:

  | File | Ours vs upstream | Owner | Resolution |
  |---|---|---|---|
  | `config/keys.tsv` | ours is generated (new format, 900+ rows); upstream added 6 rows in its backticked format | D4 / every PR adding keys | see Q3 |
  | `third_party/fefw-recomp/MODIFICATIONS.md` | both append rows | every RT PR | append, trivial |
  | `runtime/docs/CONFIG.md` | ours moved the key table to keys.tsv; upstream edited table rows | D4 | see Q3 |
  | `runtime/src/gfx/extras/framegen_ffx.cpp` | include `config_value.h` vs `diag.h` | D3 | keep both |
  | `runtime/src/gfx/nvn/nvn_gpu_internal.h` | our `compute_shadow_scale` / `shadow_scale_factor` / `tex_scale` vs upstream `ladder_lock_active` + 2 params | E5 | keep both (semantic) |
  | `runtime/src/gfx/nvn/nvn_gpu_texture.cpp` (2 hunks) | the "is scaling on" return: ours `shadow_scale_factor()`, upstream `ladder_lock_active() ? 1.0001f : 1.0f` | E5 | `if (o != 1) return o; if (shadow) return factor; return ladder ? 1.0001f : 1.0f` [guess: check the order is right] |
  | `runtime/src/gfx/nvn/nvn_pipeline.cpp` | ours `config_get_str("nvn","dump_xfb")`, upstream renamed `vs->hash` -> `stage->hash` | D2 | ours with `stage->hash` |
  | `runtime/src/services/fs_romfs.cpp` | our generated romfs layer (lib_nx.ini) vs upstream's path-equivalence check in the same function | E6 | semantic, re-cut on upstream |
  | `runtime/tests/gfx/test_nvn_texgpu.cpp` | our `shadow_scale_targets` vs upstream's new ladder tests (197 lines) | E5 | keep both |
  | `tools/setup/xc1de_setup.py` (3 hunks) | our `zig_opt()`/`build_cpu()`/`helper_include()` vs upstream `cpu_variant()` (+fma compat), `lean_flags`, a compile cache key | B1, B2 | re-cut on upstream's functions |
  | `xc1de/src/xc1de_boot.cpp` | deleted by our split (858131c); upstream edited `xc1de_lock_render_size()` (an unarmed hook) | C2, C3 | C2 deletes the function: take the deletion |

- Upstream 0.0.3 still lacks every fix below (checked): watchdog report registry is still namespace-scope (A1); the NVN2
  minor/GOB test expectations are still stale, `gfx_nvn_device` and `gfx_nvn_scene_texture` sit in
  `tools/ci/ctest_known_failures.txt` (A3); the `[nvn]` launch defaults are still inside `arm_frame_rate()`, which runs only
  under `xc1de_main_sites_enabled()`, so NS2 never gets them (C1, `git show main:xc1de/src/xc1de_boot.cpp` l.1433, 3750);
  setup still compiles the lift at `-O1` with the pinned lifter's helper headers (B1, B2).
- Game-data guard: origin/main's `tools/ci/check_no_game_data.py --root .` on this branch (= dev + 2 issue commits):
  `clean (1781 files checked)` [measured]. Content not covered by the guard: guest addresses and instruction words in
  `xc1de/src` (upstream does the same), Japanese menu text in `tests/tt/film_0027.tt` (local anyway).
- Upstream CI (`.github/workflows/check.yml`): game-data guard, `python -m unittest discover -s tools/tests`, runtime build +
  ctest minus `tools/ci/ctest_known_failures.txt`, launcher frontend + `cargo test`. Upstream has no `tests/tt`, no agent-run.
- MODIFICATIONS.md rows dev already has: film slot (0027), config switches/log, debug mode, frame gen off, dev panel, fx_arena
  probe. Missing for: host_import, sampler, directinput, crash second thread, watchdog registry, test expectations,
  shadow_scale, generated romfs layer, graphics_options, trace_tex_size.
- The 61 bookkeeping commits and fix-on-fix churn (F2 blink added 072419a, removed e5d5ca5; fx_arena 5 review rounds; film
  slot 4 rounds) mean phase 2 should build each PR from dev's **final** state of its files/hunks, not cherry-pick history.

## Candidate PRs (dependency order)
Columns: title (the one-line commit message) / dev commits / files (RT = `third_party/fefw-recomp/runtime`, X = `xc1de/src`)
/ depends / conflicts / test (no game?) / numbers we have / missing for upstream's checklist.

### A. Standalone runtime fixes (base: origin/main, no deps)
- **A1 `Runtime: build the freeze-report registry on first use`** - b99d8b5 - RT/src/diag/watchdog.cpp (upstream changed
  this file, auto-merges). Test: `nxrt_gfx_tests.exe` no longer crashes before main (issue 0015) - runs without the game.
  Missing: MODIFICATIONS row; check whether it lets a known failure leave `ctest_known_failures.txt`.
- **A2 `Runtime: a fault on a second thread waits for the first crash report`** - d2a29f2 - RT/src/diag/crash.cpp,
  RT/tests/test_crash.cpp. Test: test_crash (no game). Missing: MODIFICATIONS row.
- **A3 `Runtime tests: NVN2 minor version and texel layout follow the test game`** - 55056f4 - RT/tests/gfx/test_nvn_device.cpp,
  test_nvn_scene_texture.cpp; also drop `gfx_nvn_device`, `gfx_nvn_scene_texture` from ctest_known_failures.txt if they then
  pass. Missing: run ctest on origin/main + A3 to prove it; MODIFICATIONS row.
- **A4 `Runtime: call imported lifted functions directly from host_import`** - ac3ae68 - RT include/nxrt/{dispatch.h,nxmodule.h},
  src/core/{abi_glue,dispatch,nxmodule,runtime}.cpp, tests/test_nxmodule.cpp (upstream touched dispatch.h/.cpp: auto-merges).
  Test: `nxmodule.host_import_fast_path_follows_registrations` (no game). Numbers: host_import was 16% of XC1 DE NS2's logic
  thread at 120 fps (commit msg); in-game gain in issue 0014 / docs/plans/xc1de-perf.md. Missing: MODIFICATIONS row, a
  before/after number at 60 fps (upstream's rate).
- **A5 `Sampler: [prof] sample_window_s labels samples with their time window`** - 4e812b5 - RT/src/diag/sampler.cpp (+ key
  row). **A6 `Sampler: name lifted frames in an exe without a map`** - 4c39b18 - sampler.cpp. Test: none; a label-format
  unit test would be cheap. Missing: MODIFICATIONS rows.
- **A7 `Input: [input] directinput = false keeps SDL's DirectInput rescans off the main thread`** - 731e39e -
  RT/src/gfx/platform.cpp + key row. Default unchanged. Numbers: DualSense Edge connect = 4-5 frames of 80-170 ms over 4 s
  (commit msg). Test: none possible without hardware; say so. Missing: MODIFICATIONS row.

### B. Build / setup performance (base: origin/main)
- **B1 `Setup: compile the lifted game code at -O2 for this CPU`** - e2a10ba - tools/setup/xc1de_setup.py, docs/ENVIRONMENT.md.
  Conflict: setup.py (upstream's `cpu_variant()` already picks native/+fma; probably only `-O1` -> `-O2` and the native name
  remain to add, re-cut). Numbers: Ryzen 9 7900X3D, median 10 s window 1% low 71 -> 78 fps, worst frame 21.9 -> 15.4 ms (at 120
  fps). Test: `tools/tests` unit test for the flag assembly (none yet). Missing: numbers at 60 fps; build-time cost of -O2.
- **B2 `Build: compile the lift with fefw-recomp's helper headers`** - 02b93aa - tools/build/{build,build-boot,build-release,
  make-package}.ps1, xc1de_setup.py (`helper_include`, `helper_headers_hash`), ENVIRONMENT.md. Depends B1 (same setup hunks).
  Numbers: pose blend main+0x19e20 5.3 -> 0.74 us a bone, identical output on 3000 random poses; Colony 9 at 120 fps 70-86 ->
  96-109 fps, 1% lows 50-60 -> 60-77. Missing: the 3000-pose equivalence test is not in the tree [guess: work/tools]: a
  no-game test of the helpers (or point at fefw-recomp's own recompiler tests).

### C. xc1de structure (base: origin/main; everything in E builds on C3)
- **C1 `xc1de: apply the [nvn] launch defaults on every build of main`** - 4897c22 - X/xc1de_boot.cpp. Upstream bug (see
  Context). Test: none without the game; the log line `present_ahead = ...` shows it. Missing: before/after numbers.
- **C2 `xc1de: remove the unarmed XC2-era features and dead hooks`** - 7b344f5, e601940, cfc1131, part of 042855e (rows,
  ini keys, allow lists), tools/build/build-boot.ps1, xc1de/release/CMakeLists.txt; deletes nav/party/prompts/voice headers,
  `xc1de_noop_features.cpp`, the `XC1DE_ARM_XC1DE_MAIN_SITES` code (incl. upstream's 0.0.3 edit of `xc1de_lock_render_size`).
  Depends C1. Risk: upstream keeps that code "to keep the diff against XC1DE readable" (comment at l.3750) - see Q2.
- **C3 `xc1de: split xc1de_boot.cpp into boot.cpp and feature modules`** - 858131c, d35d1ee - X/boot.cpp, common.h,
  features/{debug_keys,input,shader_prepare,framerate,gfx_ns2,ui_lerp}.*, CMakeLists, build-boot.ps1, docs/sites comments,
  launcher settings.rs comment. Pure move; must be redone on upstream's file (after C1/C2), without our features (those come in E).
  Test: build + smoke. See Q2: if upstream declines C2/C3, every E PR is re-cut against `xc1de_boot.cpp`.

### D. Config and diagnostics infrastructure (runtime)
- **D1 `Runtime: [debug] enabled gates the probe, trace and profiler keys`** - 95e7ddf (+ the `kDebugKeys` rows later
  commits add go with their own PR) - RT/src/diag/config.cpp, include/nxrt/config.h, tests/test_log_config.cpp, test_soak.cpp,
  scripts/prof/prof_run.py, tools/run/play.ps1; the launcher toggle rides along. Test: test_log_config (no game). Has row.
- **D2 `Runtime: read the remaining environment switches through config keys`** - db257a0 - 20 RT files (log, fiber_hle,
  runtime, temporal_ffx, api_dlss, nvn_gpu_pool, nvn_pipeline, nvn_replay, overlay, play, loader/module, media/*, hid),
  config/undocumented.tsv, test_log_config. Conflict nvn_pipeline.cpp (trivial). Depends D1. Has row.
- **D3 `Runtime: config generation counter and ConfigValue for live keys`** - e411287, 3cc956b, a2ee5bb (config part) -
  include/nxrt/{config.h,config_value.h}, config.cpp, 8 RT readers, tests/test_config_live.cpp. Conflict framegen_ffx.cpp
  (trivial). Depends D1. Row: inside the dev-panel row today, needs its own.
- **D4 `Tools: generate config/keys.tsv from the code`** - 7535693, 1c48bdd (+ every later keys.tsv/key-docs.tsv regen) -
  tools/ci/config_table.py, config/key-docs.tsv, keys.tsv, CONFIG.md, docs/SETTINGS.md. Conflict keys.tsv + CONFIG.md (format
  change). See Q3: recommended **carry**, not offered; each PR adds its rows in upstream's format instead.

### E. Game features (depend on C3; probe keys depend on D1)
- **E1 `xc1de NS2: the film draws the newest completed slot of its picture ring`** (0027) - a9510c8, 2a6a5bc, 90c7c05, 69f050c,
  b890869, 4ab1c13 (X/features/film_slot.*), RT bind hook from 1381848/0d5a266/2a6a5bc (include/nxrt/nvn_backend.h,
  api_cmd_state.cpp; the `[nvn] film_slot_trace` probe in nvn_film_probe.h, nvn_replay.cpp, video_codec.cpp). Independent of
  120 fps: flickers at 60 too (upstream's rate). Numbers: issue 0027 regression (120 and 60 fps PASS, fix off FAIL, film end
  holds), user-verified 3 sessions. Test without the game: none (tools/dev/film_slots.py reads a game log); extract the slot
  choice into a pure function + unit test. Probe: offer behind D1 or carry (Q6).
- **E2 `xc1de NS2: 90 and 120 fps gameplay with a load guard`** - bdeffc9, 45f302d, 1f4e2d8, 65240f3, c64839d -
  X/features/framerate.cpp, CONFIG/keys rows, launcher frame-rate + film-rate options. Numbers: docs/plans/xc1de-120fps.md,
  0026/0027 verification at 120. Test: none without the game (manual: save load + Colony 9 cutscene end at 120). Missing:
  hardware list, numbers in one place.
- **E3 `xc1de NS2: frame generation stays off`** - ed2d73d - RT include/nxrt/game.h, games/xc1dens2/xc1dens2_data.cpp,
  gfx/extras/framegen.cpp (upstream changed it: auto-merges), CONFIG/COMPATIBILITY, launcher option removed. Evidence: DLSS-G
  hung the NVIDIA driver (commit msg). Upstream may prefer a doc note (Q7). Has row.
- **E4 `xc1de NS2: interpolate UI draws between the 30 Hz ticks above 60 fps`** - 320955e, 0ec9202 (F10 A/B), 85a0b6d (default
  on + launcher toggle) - X/features/ui_lerp.cpp (without the `ui_probe` namespace: 3c05dd9..17e8142 are a diagnostic, carry
  or drop), debug_keys.cpp F10. Depends E2. Numbers: A/B footage only (docs/plans/xc1de-ui-fps.md); known gap issue 0013.
- **E5 `Runtime: [gfx] shadow_scale for square power-of-two depth targets`** - RT part of 9d8173b + c78a591 (gfx_tuning.h,
  live remake) - nvn_gpu_texture.cpp, nvn_gpu_internal.h, tests/gfx/test_nvn_texgpu.cpp (`shadow_scale_targets`). Conflicts:
  three files with upstream's `ladder_lock_active` (semantic). Test: has one (no game). Missing: MODIFICATIONS row, GPU cost
  numbers per factor.
- **E6 `Runtime: a generated romfs layer for a game's ini overrides`** + its xc1de lib_nx.ini switches - fs_romfs.cpp,
  include/nxrt/services_api.h from 9d8173b; X/features/gfx_ns2.cpp lib_nx part. Conflict fs_romfs.cpp (semantic). Test:
  extend upstream's test_svc_fs_romfs (none yet). Missing: row.
- **E7 `Play: a game lists its own options on the F1 Graphics tab`** - RT part of c78a591 (gfx/play/play_game.h, play_ui.cpp,
  nvn_replay.cpp). Test: none (play_ui is a known failure upstream); needs one. Missing: row.
- **E8 `xc1de NS2: graphics options beyond the console, applied live`** - xc1de part of 9d8173b, c78a591, 5ffac48, dd925dc,
  fb2be4b, e5d5ca5 (net: no F2 blink) - X/features/gfx_ns2.cpp, launcher graphics section. Depends E5, E6, E7, D1 (probes
  `XC1DE_GFX_POKE_FILE`, `XC1DE_GFX_FADE_PROBE`). Numbers: issue 0012 (in-game verification still open).
- **E9 `xc1de NS2: draw, LOD and grass distance from the map data`** + the effect arena it overflows - a2b336f, 83767c4
  (xc1de/sites/sites-main.txt entryhooks 0x7100982c40/0x7100982de0: needs a re-lift; sites README) and 740743b, 805cad0,
  f38d24d, 8eb40b5, 2d442ba (X/features/fx_arena.*; `[xc1de] fx_arena_probe` debug key). Depends E8 (F1 page), D1. Numbers:
  issue 0026 regression before FAIL / after PASS at max multipliers. Test without the game: none; fx_arena block reuse could
  get a unit test.

### F. Dev panel (Q4: offer or carry)
- **F1 `Play: dev panel side strip with live settings and debug keys`** - b3137cc, 93958ab (RT part), a2ee5bb (panel part),
  bee4ba7, e8fef15 - RT include/nxrt/{overlay.h,play.h}, gfx/overlay.cpp, gfx/play/{dev_panel,play_rows,play,play_ui}.*,
  cmake/gfx.cmake, tests/test_play_rows.cpp. Depends D1, D3. Has row.

## Local-only (never offered)
- Workflow layer `local`: `.claude/**` (agents, skills, settings.json), `CLAUDE.md`, `.gitignore` (worktrees,
  settings.local.json lines), `docs/issues/**`, `docs/plans/**`, `docs/ISSUES.md`, `docs/INVARIANTS.md`, `docs/DIAGNOSTICS.md`,
  `docs/TESTING.md`, `docs/testing/manual-checklist.md`, `tools/dev/**` (agent-run, build-dll, common, install, issue,
  new-worktree, agent-cost.py, uicap/, film_slots.py), `tests/tt/*.tt` (need the game; upstream has no tests/), `tools/ci/check.ps1`
  + `allow-*.txt` (our conventions check), `TODO-XC1DE.md`, `tools/README.md` dev-scripts part.
- `carry` (our code, not offered now): `ui_probe`, `[nvn] trace_tex_size` (d0e92e0, e27d5ed "WIP", issue 0011 open), D4 if
  Q3 = keep ours, F1 if Q4 = no, any probe Q6 keeps out.
- Nothing found that must not go upstream for game-data reasons (guard clean).

## Steps (phase 2, after approval)
1. Per PR, in the order A, B, C, D1-D3, E1-E9, F: branch `pr/<topic>` from its dependency (`origin/main` for A/B/C1;
   stacked otherwise), build the one commit from dev's final hunks, resolve the conflict per the table, add the
   MODIFICATIONS row and the keys rows in upstream's format, run the runtime ctest (+ known-failures list) and
   `tools/tests`; record results in this file.
2. `carry` and `local` as one or a few commits each on top.
3. Integration branch `next` = origin/main + pr/* (in order) + carry + local; build-dll, check.ps1, agent-run smoke, the
   0026 (`tests/tt/event_theater_0026.tt`) and 0027 (`film_0027.tt` + film_slots.py) regression checks, 120 and 60 fps.
4. Parity: `git diff dev next --stat` must list only upstream 0.0.3 content and conflict resolutions; explain every file.
5. User installs from `next`, verifies; then `dev` -> tag `dev-pre-0028`, `next` becomes `dev`.

## Open questions for the user
1. Identity and trailers for PR commits: the new GitHub account's name/email? Keep `Co-Authored-By: Claude` (CONTRIBUTING asks
   for one short line, says nothing about trailers or AI)?
2. C2/C3 (delete XC2-era code, split xc1de_boot.cpp): ask upstream first (an issue) before cutting E? A "no" means every E PR
   is re-cut against the monolith.
3. keys.tsv: offer the generator (D4, a format change upstream must accept) or carry it and hand-write rows in upstream's format?
4. Dev panel (F1) and debug mode (D1): offer or carry?
5. Launcher changes: ride with their feature PR (recommended: one change = feature + its toggle) or separate PRs?
6. Probes (`film_slot_trace`, `fx_arena_probe`, `ui_probe`, `trace_tex_size`): offer behind `[debug] enabled` or carry?
7. Likely pushback: E3 (frame gen forced off), C2 (deleting upstream's XC1DE-diff scaffolding), D4 (format), 120 fps defaults,
   E9 needing a re-lift. Which do we still offer?
8. Hardware for the PR template: one machine (Ryzen 9 7900X3D; the GPU, driver and upscaler names are needed).

## Decisions (the user, 2026-12-12)
1. PR commits: one short English line, then a blank line and `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`
   (keep it: the user does not want to hide that the work is AI-assisted). Author: the project's GitHub account, set in the
   repo's local git config since 2026-12-12; commit with plain `git commit`, no `-c user.*` override. PR commits made
   before that as `anonymous <anonymous@localhost>` are re-authored (`git commit --amend --no-edit --reset-author`) before
   pushing, while no agent has that branch checked out. PR descriptions say the work is AI-assisted. Push to `mine` only
   when the user asks; never to `origin`.
2. C2/C3: ask upstream first (an issue on their repo, drafted by us in `docs/plans/upstream-pr-texts.md`, posted by the user).
   Build the E PRs on C3 locally anyway; A, B and C1 are offered first.
3. keys.tsv generator (D4): carry; each PR hand-writes its rows in upstream's keys.tsv/CONFIG.md format.
4. Dev panel (F1) and debug mode (D1): carry for now. (E PRs whose probes need D1 leave the probe out of the PR.)
5. Launcher changes ride with their feature PR.
6. Probes (film_slot_trace, fx_arena_probe, ui_probe, trace_tex_size): carry.
7. Hold back E3 (frame gen forced off) until upstream answers on C2; 120 fps stays opt-in (no default change upstream).
8. Hardware for the PR template: Ryzen 9 7900X3D, NVIDIA GeForce RTX 4090, GeForce Game Ready driver 610.88; upscaler per
   test (state it: TAAU / DLSS). Not tested: AMD, Intel GPUs, other drivers.

## Phase 2 legs (one fresh agent each, ~100 turns; xc1de-feature on Sonnet unless marked)
1. A1-A7 + B1-B2 (B1/B2's setup.py merge with upstream's cpu_variant: **Opus**).
2. C1-C3 (C2/C3 re-cut on upstream's 0.0.3 xc1de_boot.cpp: **Opus**).
3. D1-D3 (D1 carried but still needed under the carry layer; D2/D3 offered).
4. E1, E2, E4 (E1 first: offered early, independent of 120 fps).
5. E5-E9 (E5 and E6 conflicts with ladder_lock_active / fs_romfs: **Opus**).
6. carry + local layers, integration branch `next`, parity diff, build, check.ps1, agent-run smoke and the 0026/0027
   regression checks at 120 and 60 fps; draft PR texts (`docs/plans/upstream-pr-texts.md`: title, description with
   hardware, numbers, untested, AI-assisted note) and the C2/C3 question issue.
Each leg records its results in this file's Status before it ends.

## Measurement leg M (after leg 2, before leg 3; xc1de-feature, Sonnet)
The A/B PRs go up first and still lack game numbers. dev already contains A4, B1 and B2 in their PR form, so M measures on
dev's code with one change toggled at a time; the PR texts quote the result. agent-run uses the install's exe (lifted game
code: B1, B2) and the branch's DLL (runtime: A4), so:
- **Common method**: `[xc1de] fps = 60` (upstream's rate; also 120 for the record), one saved fixture in a busy place
  (Colony 9 by day, standing still, then a fixed scripted walk; `-Save`/`-Script`), 3 runs per variant, alternating A/B order.
  Numbers from summary.json / the hitch summary: median frame time, 1% low, worst frame, frame count; at a 60 fps cap the
  gain shows as headroom, so also the `[prof]` sampler busy share of the logic and job threads. Hardware line per Decision 8.
- **A4** (host_import direct call): dev DLL vs the same DLL with ac3ae68's fast path off (a throwaway `measure/a4-off`
  branch, or a temporary `[debug]` key if that is a one-line gate; neither is offered). Plus host_import's sampler share both ways.
- **B1** (-O2 + native CPU): two exes from the same lift, `XC1DE_ZIG_OPT=O1` vs `O2`, built outside the install (under
  `work\`), timing the compile step both ways (= the build-time cost the PR must state). Needs agent-run to take another exe
  (a small `-Exe` option in tools/dev, local layer) since the install's exe is never replaced for this.
- **B2** (fefw helper headers): the same two-exe method, pinned headers vs fefw-recomp's (`helper_include()` override).
  Equivalence: the old 3000-pose bench used lifted game code (job-local, lost, and could not go upstream anyway); instead a
  no-game test in `tools/tests` or the runtime tests that runs both header sets' NEON helpers on random inputs and compares
  bit-exact, added to `pr/fefw-helper-headers` (amended, still one commit). The earlier pose numbers are quoted as measured
  2026-12-09 (docs/plans/xc1de-perf.md).
- **Out of bounds**: the install (exe, shader cache) is not written; only agent-run starts the game; no PR code changes
  except B2's added test.
- Output: a numbers table per PR in this file's Status, ready for `docs/plans/upstream-pr-texts.md` (leg 6).

## Out of scope
Phase 1: no branches besides this one, no rewriting/resetting `dev` or `main`, no pushing, no source changes.

## Diagnostics added
None.

## Status / Resume here
2026-12-12: phase 1 inventory written (xc1de-investigator). Next: the user answers the open questions and approves; then
phase 2 step 1 (A1) on a fresh xc1de-feature agent from this file.

2026-12-12, phase 2 leg 1 (A + B) done. Branches (one commit each, author = the project account from the repo's git config;
the three made first as `anonymous` were re-authored with `--reset-author` before this note):

| branch | commit | base | title |
|---|---|---|---|
| `pr/freeze-report-registry` (A1) | 8cce557 | origin/main | Runtime: build the freeze-report registry on first use |
| `pr/crash-second-thread` (A2) | b9dac85 | origin/main | Runtime: a fault on a second thread waits for the first crash report |
| `pr/nvn2-test-expectations` (A3) | 1eb2e44 | origin/main | Runtime tests: NVN2 minor version and texel layout follow the test game |
| `pr/host-import-direct` (A4) | 0e2989d | origin/main | Runtime: call imported lifted functions directly from host_import |
| `pr/sampler-window` (A5) | b55b53a | origin/main | Sampler: [prof] sample_window_s labels samples with their time window |
| `pr/input-directinput` (A7) | 1da11f3 | origin/main | Input: [input] directinput = false keeps SDL's DirectInput rescans off the main thread |
| `pr/setup-o2-native` (B1) | 4f95aa1 | origin/main | Setup: compile the lifted game code at -O2 for this CPU |
| `pr/fefw-helper-headers` (B2) | dbd8958 | B1 | Build: compile the lift with fefw-recomp's helper headers |

Each runtime PR has its MODIFICATIONS.md row (top of the "Changed files" table, upstream's format); A5 and A7 have their
key rows in CONFIG.md and keys.tsv (upstream's backticked format, copied cell for cell). The "files changed since the base"
count (228) was left alone: its base `6f1d964` is not in this repository, so it cannot be regenerated.

Tests, per branch, as upstream CI runs them (worktree `.claude/worktrees/pr-build`, clang-cl Release, `-DNXRT_ASTC2BC7=OFF`,
ctest `-j 8`; RTX 4090 PC) [measured]:
- **Baseline origin/main**: build OK; ctest minus known failures **77/124 pass, 47 fail**: every group of
  `nxrt_gfx_tests.exe` SegFaults before `main` (issue 0015, the static-init order A1 fixes). unittest 13 OK (with B1's file
  present at the time; 2 upstream tests), guard clean.
- **A1**: **124/124 pass**. With the registry fixed the known-failure run also passes, on this PC with a GPU: svc_am,
  svc_common, svc_settings, prewarm_detach (these pass on the baseline too), gfx_device, gfx_scene, gfx_present, gfx_pacing,
  gfx_platform, gfx_nvn_{dlss,mask_clear,pool_import,present_pass,prewarm,shaderint,subgroup}. The list was not edited in A1:
  a runner without a GPU may still fail them (candidates to drop after CI: svc_am, svc_common, svc_settings, gfx_present,
  gfx_pacing; to say in the PR text).
- **A2**: 77/124 (the same 47 gfx SegFaults, A1 not in this branch); `crash` passes. Regression check: the new
  `child_two_threads_trapping_at_once_still_write_the_report` against origin/main's crash.cpp FAILS ("second exception inside the
  crash handler", no report written), passes with the fix.
- **A3**: 77/126 pass, 49 fail (the 47 + the two groups it takes off `ctest_known_failures.txt`, all SegFaults because A1 is not in the
  branch). With A1's watchdog.cpp applied on top (not committed): gfx_nvn_device and gfx_nvn_scene_texture **pass**; with A1
  alone they fail (A1 run). So A3 drops both names from the known-failure list; its PR should say it needs A1 on a toolchain
  where `nxrt_gfx_tests.exe` crashes at start. Both use the GPU stub / CPU paths, no Vulkan device [inferred from the sources].
- **A4**: 77/124 (the 47 only); `nxmodule` passes (incl. `host_import_fast_path_follows_registrations`).
- **A5**, **A7**: 77/124 (the 47 only). No test for either (A5: a label-format test would need the label logic pulled out of
  the sampler loop; A7: needs a pad connecting).
- **B1**, **B2**: runtime unchanged against origin/main, 77/124 as baseline. unittest **13 / 16 OK**: new
  `tools/tests/test_setup_zig_flags.py` (B1: `zig_opt()` overrides, `build_cpu()` native/compat/launcher variant/overrides,
  `native_cpu_name()` parsing; B2 adds `helper_include()` choice and `helper_headers_hash()` following the header contents).
  One known-failure group passed in one run and not the next (3 vs 4 of 32; parallel ctest; report-only group).
- Guard (origin/main's `check_no_game_data.py --root .`): clean on every branch (1705 / 1706 files).

Deviations from the plan:
- **A6 dropped**: upstream 0.0.3 already names lifted frames in an exe without a map (sampler.cpp `frame_name`: exact
  `guest_function_of(start, true)` from the unwind entry, `f_<addr>`; their MODIFICATIONS "D4", from Duck912 fa18784). Ours
  (nearest function below, sidecar export name) adds nothing worth a PR.
- **B1 re-cut**: upstream's new per-flags object cache (`cache_key` over the zig fingerprint and `compile_flags`, objects and
  PCH under it) replaces our `flags.txt` stamp; B1 only puts `build_cpu()` and `zig_opt()` into `compile_flags` and the link
  argv (which had `-O1` and no `-mcpu`), `"opt"` into `link_inputs_hash`, and `build_cpu(zig, cpu_var)` into the manifest check.
  B2 puts `helper_headers_hash()` into `cache_key` instead of the stamp, and drops the `docs/plans/xc1de-perf.md` reference
  from build-boot.ps1 (not in upstream).
- **A4** leaves out its `docs/plans/xc1de-perf.md` hunk (local file).
- Not measured (needs the game): A4 before/after at 60 fps, B1 at 60 fps and the -O2 build-time cost, B2's 3000-pose
  equivalence test (not in the tree).

Next: leg 2 (C1-C3, Opus) from this file. The `pr-build` worktree was removed after this leg (a fresh one needs a cold
runtime build, ~5 min on 20 jobs).

2026-12-12, leg 1 review fixes (amended, still one commit each; B2 rebased onto the new B1):
- **B1** `pr/setup-o2-native` ce35e0a (was 4f95aa1): `mcpu_flag(zig, cpu)` compiles this processor with `-mcpu=native` (zig's own
  detection keeps the dropped features: AVX-512 hidden by a hypervisor, AVX state off); the model name stays `build_cpu()`'s answer =
  link hash, and `cpu_var` is also in `cache_key`. Other values pass as given. `test_setup_zig_flags.py` +2 tests (fail before:
  no `mcpu_flag`). unittest 15 OK, guard clean.
- **A2** `pr/crash-second-thread` 3d6bdb4 (was b9dac85): `overflow_thread` records its id (`g_ov_worker`); in `enter_handler` a fault on
  the worker while `g_handler_tid == g_ov_tid` is `second_exception()` at once. Test `child_fault_in_the_overflow_report_ends_at_once`
  (child: stack overflow with an `on_report` hook that writes null; passes if the child ends with the exit code in < 10 s; the stall was
  the 20 s enter_handler wait, then terminate). Without the crash.cpp change: crash 13/14 (it fails); with: 14/14. ctest minus known
  failures: 76/124, 48 fail = the 47 gfx SegFaults + `launcher_pad_capture` (`poll_reports_the_first_press_on_a_virtual_gamepad`,
  test_pad_capture.cpp:131, environment: a virtual-gamepad/SDL state on this PC today, no crash code involved; not re-measured on
  origin/main, so [inferred] unrelated).
- **B2** `pr/fefw-helper-headers` 2a23540 (was dbd8958, rebased; one conflict: cache_key line, now has compile_flags, cpu_var and
  helper_headers_hash): `Get-HelperHeadersHash` in build-release.ps1 (`$inc` and the hash join `$cacheInputs`, so a new object dir) and
  build.ps1 (per-module `helpers.stamp` of `$inc` + hash; on mismatch the module's `.obj` files are deleted before the timestamp
  skip). New test: both scripts' function output equals `helper_headers_hash()`. unittest 19 OK; both scripts parse (PS 5.1 parser).
  Not run end to end (needs a lift and pwsh 7).
- Guard clean on all three. `pr-build` worktree removed again.

2026-12-12, leg 1 closed (main session): second `/code-review low` of the three fixes: no findings. `launcher_pad_capture`
re-measured: origin/main passes; `pr/crash-second-thread` 3d6bdb4 passes 5/5 and `crash` passes, so the one failure in the fix
leg's full run was flaky, not A2. Leg 1 is ready (no merge: pr/* branches wait for `next`, leg 6). A warm origin/main runtime
build sits in the worktree `.claude/worktrees/main-check` (detached; ASTC sources copied in): leg 2 may reuse it for its pr/*
checkouts instead of a cold `pr-build`, and removes it when done.

2026-12-12, phase 2 leg 2 (C1-C3) done. Branches (one commit each, stacked, author = the project account from the repo's git config,
built in the `main-check` worktree):

| branch | commit | base | title |
|---|---|---|---|
| `pr/nvn-launch-defaults` (C1) | fe11084 | origin/main | XC1 DE: apply the [nvn] launch defaults on every build of main |
| `pr/xc1de-remove-xc2-code` (C2) | e056946 | C1 | XC1 DE: remove the unarmed XC2-era features and dead hooks |
| `pr/xc1de-split-boot` (C3) | c01886a | C2 | XC1 DE: split xc1de_boot.cpp into boot.cpp and feature modules |

How they were cut:
- **C1** = 4897c22 cherry-picked onto origin/main (clean; dev's final `apply_launch_defaults` is the same code, only its
  comment was reworded by the later cleanup).
- **C2** = 7b344f5 + e601940 + cfc1131 + the C2 part of 042855e, as one 3-way merge of the file: base = dev before 7b344f5,
  theirs = dev at cfc1131, ours = C1's file (`git merge-file --diff3`). 6 conflict regions, each one either our E features
  (graphics options, ui_probe/ui_lerp, frame rate ns2, debug mode, F2 blink) next to a C2 deletion, or upstream's 0.0.3 edit
  of `xc1de_lock_render_size` (deleted with the function, per the conflict table). Check: C2's file differs from C1's
  only by deletions plus the lines C2 itself added on dev (the same set, minus the two E calls). Also removed: the now-empty
  `set_hud_callback` block (dev removed it later with the F2 blink, e5d5ca5) and the unused `main_base` (kept the
  `module_base("main")` check as `(void)`). Two comments that named local issues (0017, 0018) say what they mean instead.
  Rows: keys.tsv and CONFIG.md drop the 19 rows dev dropped plus `[xc1de] cutscene_fps` (nothing reads it without E);
  `native_res` / `ultrawide` say they only block the render-quality scaling; `[xc1de] fps` now names the launcher
  (play.rs: `NXRT_NVN_PRESENT_INTERVAL_HZ`) since nothing in the runtime reads it without E; `[upscale] render_quality` no
  longer lists xc1de_boot.cpp. TODO-XC1DE.md: the `XC1DE_ARM_XC1DE_MAIN_SITES` line. Not taken from 042855e (unrelated):
  NXRT_NVN_DS_DEBUG, play-301.cmd / route.ps1 / report.py references, the soak_csv / gpl_ab row edits, allow lists (local).
- **C3** = 858131c + d35d1ee replayed from dev's split files: every line of dev's boot.cpp / common.h / features/{debug_keys,
  input,shader_prepare}.* mapped back to dev's pre-split file and kept only when it is in C2's file; E files (framerate,
  gfx_ns2, ui_lerp) not created; C2-specific lines (upstream's F9 trace without debug mode, NXRT_TRACE_SPAN) restored. Check:
  the sorted code lines of C2's xc1de_boot.cpp and of C3's files differ only by the split's glue (namespaces, includes,
  `key_down`/`key_tapped`, `xc1de_input::play_defaults`, `xc1de_shader_prepare::run`, `xc1de_debug_keys::install/poll`).
  keys.tsv / CONFIG.md read_by: boot.cpp (window size, native_res, ultrawide, auto_prepare), features/input.cpp (mouse keys).
  d35d1ee's comment updates applied where the file exists upstream (ARCHITECTURE.md, settings.rs, build.ps1, xc1de_setup.py,
  sites README/rtld/sdk); its E-only hunks (settings.js, sites-main.txt, TODO gfx probes) and runtime comments that name
  xc1de_boot.cpp (svc.h, nvn_gpu*.cpp, nvn_replay.cpp, MODIFICATIONS history) left as they are (dev keeps them too).

Tests (worktree `main-check`, clang-cl Release; RTX 4090 PC) [measured]:
- **DLL**: `xc1de/release/CMakeLists.txt` target `xc1de_rt` (what upstream's `tools/build/build-release.ps1` builds; driven by
  `tools/dev/build-dll.ps1 -Root <main-check>`): builds on C1, C2, C3 (no new warnings besides upstream's deprecations).
  `build-boot.ps1` needs a lift (`xc1de/build/lib/*.lib`), so it was only parsed (PS 5.1 parser, 0 errors) on C3.
- **Runtime ctest** minus known failures: the runtime sources are origin/main's on all three (only `runtime/docs/CONFIG.md`
  differs), run once on C3: 77/124, the same 47 `nxrt_gfx_tests.exe` SegFaults as leg 1's baseline (fixed by A1).
- **unittest** (`tools/tests`): OK (2 tests) on each. **Guard**: clean on each (1705 / 1698 / 1705 files).
- **Smoke** (`agent-run.ps1 -Seconds 60 -Build <dll>`, the install's exe with the pr branch's DLL; it pairs, stamp
  `unknown`): baseline origin/main f814202 PASS (2231 frames, 0 errors, 60.1 fps mean, 1% low 55.9); C1 PASS (2188, 0
  errors, 60.0 / 55.2); C2 PASS (2238, 0 errors, 60.0 / 55.7); C3 PASS (2218, 0 errors, 60.0 / 56.1). Runs under
  `F:\Games\XB\work\sandbox\{HEAD,pr-nvn-launch-defaults,pr-xc1de-remove-xc2-code,pr-xc1de-split-boot}\runs`.
- **C1 proof**: C1's log has `xc1de: build stamp`, `xc1de: launch switches` and `xc1de: present_ahead = auto (...)`; origin/main's
  has none of the three. But this install's `nxrt.ini` sets all five `[nvn]` keys itself (lines 46-50, from our launcher), so
  both runs end with `mirror_capture: on` and `present_ahead: 1`: the agent-run smoke cannot show C1's effect, only that the
  code now runs on NS2. A before/after needs an ini without those keys (upstream's `config/nxrt.ini.in` has none of them,
  so an upstream install is the case C1 fixes); the 2026-12-09 numbers in 4897c22 (120 fps, 24 GB card: 72-100 -> ~111 fps
  mean, 1% low ~40 -> ~75) are the only measurement. Leg M could add an `-IniDrop`-style option to agent-run for this.

Deviations: C2 also drops `cutscene_fps` and rewrites the `[xc1de] fps` row (both read only by E code on dev); C2 removes the
empty HUD callback and the unused `main_base` (dev did the former later, e5d5ca5). Per Decision 2, C1 is offered; C2 and C3
wait for upstream's answer (the question issue is drafted in leg 6). The `main-check` worktree was removed after this leg.

Next: leg M (measurements), then leg 3 (D1-D3) from this file; E legs build on `pr/xc1de-split-boot`.

2026-12-12, leg 2 review fix (C1 call order; amended, still one commit each, C2/C3 rebased; built in a temporary `c1-fix` worktree, removed):
- **Finding**: `apply_launch_defaults()` ran after `install_backend` and the shader prepare, so a `[nvn]` key read once into a function
  static there (`early_fragment_tests` in nvn_pipeline.cpp create_module, `mirror_capture_on()`) never saw the default, and
  `--prepare-shaders` never got the defaults. **Fix**: the call moves to right after `nxrt::init` (log and config up; it uses only
  `config_*` and `NXLOG`), before the window, the device, `install_backend` and any prepare path.
- New hashes: **C1** `pr/nvn-launch-defaults` 1054cb4 (was fe11084), **C2** `pr/xc1de-remove-xc2-code` b96ba46 (was e056946),
  **C3** `pr/xc1de-split-boot` 148f8fb (was c01886a). C2 and C3 differ from their old versions only by this move (3 lines
  in xc1de_boot.cpp / boot.cpp; checked with `git diff old new`). C3's rebase needed the rename resolved by hand (delete
  xc1de_boot.cpp, apply the same 3-line move to boot.cpp).
- Tooling (local, on feature/upstream-realign, 9273a5f): `agent-run.ps1 -Unset sec.key,...` drops keys from the sandbox's copy of
  nxrt.ini. Leg M reuses it.
- Proof runs (60 s, install's exe + the branch DLL, the five `[nvn]` keys dropped; this install's nxrt.ini otherwise sets them):
  C3 PASS (2809 frames, 0 errors), C1 PASS (2193, 0 errors), old C1 fe11084 PASS (2206, 0 errors); with the keys present C1 PASS
  (2806), C3 PASS (2215); all 60.0 fps mean. Logs: `F:\Games\XB\work\sandbox\fix-{C3-unset,C1-unset,C1old-unset,C1-keys,C3-keys}\runs`.
  New C1/C3 unset: `launch switches` / `present_ahead = auto` logged at 0.18 / 0.24 s, **before** `NVN shell installed`, the window
  and the back end (line 63-65 of the log); `mirror_capture: on (auto ...)`, `present_ahead: 1 (auto: mirror_capture is on)`,
  `earlyz_mask: on (... early_fragment_tests active)`. Old C1 unset: the same lines at 1.32 s, after `NVN back end installed` (log
  line 129 vs 63). Keys present: same result as unset (no change).
- **Limit of the proof**: the old C1 ends with the same behaviour on this PC, because the prepare here is skipped
  (`shader prepare: skipped (cannot open ...\shader_cache\programs.bin)`: no paired programs.bin on this install) and the first
  `create_module` therefore runs after the defaults in both orders. The wrong-order effect (static read during a running prepare,
  `--prepare-shaders`) needs a programs.bin and is shown here only by the call order in the log, not by a behaviour difference.
- Tests: DLL builds on C3, C1 and old C1; `tools/tests` unittest OK and guard clean (1705 / 1698 / 1705 files) on C1, C2, C3; runtime
  sources unchanged, so ctest not re-run. `check.ps1` ok on feature/upstream-realign.
- **dev has the same order** (xc1de/src/boot.cpp:488 `apply_launch_defaults()` after `install_backend` at :403) and is masked by
  the install's nxrt.ini. Not changed (the `next` branch replaces dev).

2026-12-12, leg M (measurements; xc1de-feature). Hardware: this PC, Ryzen 9 7900X3D (zig native = znver4, 24 threads), RTX 4090,
`agent-run.ps1` sandbox (install's exe + this branch's DLL), fixture `film-0027` (the user's saves; slot 3 = Colony 9 commercial
district at night, a monster nearby; no daytime Colony 9 fixture exists). Script (local, scratchpad): title -> Continue -> slot 3,
45 s to load, 30 s standing still (`MSTAND`), 30 s left-stick forward (`MWALK`). Numbers = the log's 10 s `hitch:` windows
fully inside each phase (3 per phase), averaged per run; "1% low" and "worst" are the median of the runs' values. Runs alternate
configs in rotation, one machine-wide at a time. Tooling: `agent-run.ps1 -Exe <path>` (commit 378b893, local layer).
- **60 fps (upstream's rate): no difference is visible.** One run per config (base, A4 off, C1 off, B1 -O1, B1 -O1 native):
  mean 60.0 fps, 1% low 49-51 fps, worst 20-23 ms in all of them (the 1% low is the same ~50 in every variant, so it is the
  frame pacing, not CPU headroom). The gain shows only at 120 fps, where the 116 fps cap is near what the CPU can do.
- **120 fps** (`[xc1de] fps = 120`, cap ~116), 3 runs per config, stand / walk phase [measured]:

| PR | variant A (without) | variant B (with) | mean fps A -> B | 1% low A -> B | worst frame A -> B |
|---|---|---|---|---|---|
| A4 host_import direct call | DLL with `import_fast` forced to nullptr | dev DLL | 92 / 90 -> 114 / 114 | 61 / 59 -> 72 / 72 | 20.0 / 22.7 -> 21.7 / 18.3 ms |
| C1 [nvn] launch defaults | DLL without the `apply_launch_defaults()` call, five `[nvn]` keys unset in the sandbox ini (= upstream main) | dev DLL, keys set (the install's ini) | 101 / 100 -> 114 / 114 | 63 / 56 -> 72 / 72 | 24.0 / 22.3 -> 21.7 / 18.3 ms |
| B1 -O2 + native CPU, whole | fefw headers, `-O1`, no `-mcpu` (upstream's flags) | installed exe: `-O2 -mcpu=znver4` | 106 / 106 -> 114 / 114 | 69 / 69 -> 72 / 72 | 18.6 / 16.7 -> 21.7 / 18.3 ms |
| B1 split: -O2 alone | `-O1 -mcpu=znver4` | `-O2 -mcpu=znver4` | 114 / 115 -> 114 / 114 | 76 / 80 -> 72 / 72 | 18.1 / 17.6 -> 21.7 / 18.3 ms |
| B1 split: -mcpu alone | `-O1`, no `-mcpu` | `-O1 -mcpu=znver4` | 106 / 106 -> 114 / 115 | 69 / 69 -> 76 / 80 | 18.6 / 16.7 -> 18.1 / 17.6 ms |

  Reading: A4 +25 % fps and C1 +14 % fps at 120 fps; B1's gain here comes from `-mcpu` (native); `-O2` over `-O1` gave nothing measurable
  with `-mcpu=znver4` (114 fps = the cap, 1% low 72 vs 76-80, within run spread 69-82), so the PR text should not claim -O2 alone
  (the 2026-12-09 claim, 1% low 71 -> 78, was `-O1` without `-mcpu` against `-O2` with it). Dev with the five keys unset
  (`-Unset`, dev DLL) = 114 fps like with them: dev's own call applies the defaults, so that run is not C1's before/after.
- **A4 sampler** (500 Hz, `-DebugMode`, 120 fps; busy samples (kilocycles) per presented frame): with the fast path 2.93 / 2.92 on
  `main`, 1.29 on `guest-83`, 8.6 / 8.7 over all threads (2 runs); without 3.75 on `main`, 2.26 on `guest-83`, 13.2 over all threads
  (1 run; the second without-run stopped after 100 s with no report and was discarded). host_import's own (leaf) share of `main` busy
  samples: 7.1 / 7.8 % with, 3.7 % without (the slow path's work sits in import_resolve_named / dispatch_call frames instead), so the
  leaf share alone does not show A4; busy per frame does.
- **B1 compile time** (fresh zig cache dir per variant, 23 jobs, 101 files, wall): `-O1` no `-mcpu` 115 s compile (169 s with link);
  `-O1 -mcpu=znver4` 121 s (171 s); `-O2 -mcpu=znver4` 119 s (169 s): `-O2` costs no extra build time over `-O1`
  (single build each; an earlier warm-cache build of the same files took 9 s, so the cache must be cleared to time it).
  Exe 119.4 MB (-O1 default) -> 123.8 MB.
- **Installed exe confirmed** as (fefw headers, -O2, -mcpu=znver4): setup.log's last link (18:06, "-mcpu=znver4 -O2"), obj-zig/flags.txt, and
  its header hash a98d59a2ab2d6512 = `helper_headers_hash()` of third_party/fefw-recomp/recomp/include.
- **Not measured: B2.** The pinned lifter checkout `third_party/nxrecomp` is git-ignored and only downloadable from
  deps.lock.json's release URL (github.com/weile10000/xc1de-ns2-recomp ... nxrecomp-e7a5a54-xc1de.tar.gz), which answers 404 now;
  no copy is on this PC (the install's `app\third_party\nxrecomp` is already the fefw set). So neither the game A/B (pinned vs fefw
  headers) nor the bit-exact no-game test of both NEON helper sets could be built, and `pr/fefw-helper-headers` is unchanged.
  The 2026-12-09 numbers stand as measured (docs/plans/xc1de-perf.md: pose blend 5.3 -> 0.74 us/bone, Colony 9 70-86 -> 96-109 fps).
  Needs the tarball (or the old checkout) from the user. All measure builds were deleted from `F:\Games\XB\work\measure`.
- Not measured: 120 fps for B1 at the 60 fps rate was run once only; the 60 fps rows have 1 run; no daytime Colony 9 save.

2026-12-12, leg M follow-up (xc1de-feature). Same fixture/script/hardware as leg M (film-0027 slot 3, 30 s stand + 30 s walk, 120 fps cap 116,
`agent-run -Exe`, dev DLL). Exes built outside the install (F:\Games\XB\work\measure, deleted afterwards) from the install's lift with the
setup's own compile+link flags. A first B1 set (9 runs) used the wrong DLL (base DLL: 60 fps) and was discarded.
- **Machine state differs from leg M**: today every B1 variant reaches the 116 fps cap with a 1% low of ~98; leg M's "-O1 no -mcpu" baseline was
  generic x86-64 (no FMA), where the fefw headers' fused forms stay element by element, which is why it lost (106 fps). Upstream's real baseline
  (`x86_64+cx16+fma`) already has FMA.
- **B1** (fefw headers, 3 runs each, stand / walk; "1% low" and "worst" = median of runs; sampler = busy kilocycle samples per frame, 2 runs, all threads / guest-83):

| variant | mean fps | 1% low | worst ms | sampler all / guest-83 |
|---|---|---|---|---|
| (a) -O1 `x86_64+cx16+fma` (upstream) | 115.9 / 116.0 | 98.4 / 98.2 | 24.5 (runs 12.4, 41.9, 24.5) / 12.0 | 8.62, 8.69 / 1.20, 1.26 |
| (b) -O1 native (znver4) | 116.0 / 116.0 | 98.9 / 96.3 | 12.5 / 12.2 | 8.62, 8.69 / 1.32, 1.29 |
| (c) -O2 native (installed exe) | 116.0 / 116.0 | 98.7 / 96.1 | 12.5 / 11.8 | 8.62, 8.51 / 1.23, 1.19 |

  Reading: -O2 over -O1 (c vs b): nothing. Native over upstream's fma set (b vs a): nothing (guest-83 busy even 5-8 % higher, within noise).
  Compile (single builds, 23 jobs): a 118 s compile / 170 s with link; b 124 s / 204 s. **Decision**: -O2 dropped from `pr/setup-o2-native`
  (now `5252417` "Setup: compile the lifted game code for this CPU": native CPU only, no `zig_opt`, `-O1` as upstream, tests/docs adjusted).
  **Recommendation: drop B1 altogether**: on this PC native over upstream's own fma set shows nothing at 120 fps. Branch kept, not deleted.
- **B2** (fefw vs pinned 0.0.3 headers, both `-O1` native; pinned = upstream's `third_party/nxrecomp/recomp/include` from the release zip; it also
  lacks `NX_INLINE_INDIRECT` and the seq_cst STLR, so the exe differs by more than the NEON helpers):

| headers | mean fps stand / walk | 1% low | worst ms | 60 fps sampler busy per frame, all / guest-83 |
|---|---|---|---|---|
| fefw (as installed) | 115.9 / 115.9 | 97.8 / 94.8 | 14.6 / 12.7 | 13.39 / 1.32 |
| pinned 0.0.3 | 84.1 / 87.8 | 67.9 / 67.2 | 17.5 / 16.3 | 16.76 / 1.58 |

  3 runs each at 120 fps; one run each at 60 fps (both 60.0 fps, 1% low 55). fefw: +32-38 % fps at 120; at 60 fps -20 % busy samples per frame
  (-16 % on the guest thread). Strong, keep B2. The main thread's busy count is the same (3.26 / 7.0 per frame; it spins at the cap).
- **B2 test**: `tools/tests/test_helper_headers.py` + `neon_helpers_check.cpp` in `pr/fefw-helper-headers` (now `d808376`, rebased on the new B1):
  random + special lanes (NaN, inf, denormal, signed zero) through `v_f3v`/`v_f3e` (all 17 ops, 1/2/4 lanes), `v_f1v` (14 ops), `v_dup`, `v_ext`
  (fast path vs the headers' own `*_ref` element code, bit-exact, with and without FMA3) and the FRSQRTE table vs `recip_sqrt_estimate_loop`
  (all 384 inputs). Compiler: `NXH_CXX`, repo zig, `clang++`, `g++`; skips without one or off x86-64. Plus a pinned-vs-fefw digest comparison
  that skips when the pinned set is absent (`NXRECOMP_INCLUDE` or `third_party/nxrecomp`). Results: whole tools/tests suite OK, 19 tests, 1 skipped
  (pinned absent); with `NXRECOMP_INCLUDE` = the extracted 0.0.3 set: all pass, the digests equal (`a3ba5d28e8d12c90`, 1,165,384 cases at 5000 iterations).
  A mutated copy (F_SUB operands swapped, one table entry changed) fails at once, so the test bites.

2026-12-12, B1 dropped (the user): native CPU and -O2 measured nothing over upstream's `-O1 x86_64+cx16+fma` (leg M
follow-up), so B1 is not offered; `pr/setup-o2-native` 5252417 is kept, unoffered. `pr/fefw-helper-headers` rebased onto
origin/main: **be2f1be** (one commit; B1's CPU code and tests left out; `helper_include`, `helper_headers_hash`, cache key with
the headers hash; the helper tests moved to `tools/tests/test_setup_helper_headers.py`; numbers in the docstring and
ENVIRONMENT.md now the 2026-12-12 ones: Colony 9 at a 120 fps cap 84-88 -> 116 fps). tools/tests 9 OK (1 skip without the pinned
set), with `NXRECOMP_INCLUDE` = the 0.0.3 headers 3/3 OK; guard clean (1708 files).

2026-12-13, phase 2 leg 3 (D1-D3) done. Branches (one commit each; author = the project account; built in a temporary `d-build`
worktree off origin/main f814202, removed after a clean status):

| branch | commit | base | title | offered |
|---|---|---|---|---|
| `pr/env-switches-config` (D2) | 0d432ca | origin/main | Runtime: read the remaining environment switches through config keys | yes |
| `pr/config-live-values` (D3) | 1fa0751 | origin/main | Runtime: config generation counter and ConfigValue for live keys | yes |
| `pr/debug-mode` (D1) | ea1f698 | 049d3c2 = merge of D3 and D2 | Runtime: [debug] enabled gates the probe, trace and profiler keys | no (carried) |

Bases (decided from the code, not from the plan's "depends D1"): D2 and D3 need nothing of D1. D2 only moves `getenv` reads to
`config_get_*`; D3 adds the generation counter and `ConfigValue`. Both are on origin/main and independent of each other (they
meet only in nvn_replay.cpp and MODIFICATIONS.md, which merge). D1 needs both: its `kDebugKeys` list names D2's keys, and
`ConfigValue` has to follow debug mode, so `pr/debug-mode` sits on a merge commit of D3 and D2 (`049d3c2`, in D1's history only) with
D1's commit on top. The next integration branch merges the two offered branches once and D1 sits above them.

What each contains (from dev's final hunks, not the history; replayed as 3-way patches of db257a0, 3cc956b+a2ee5bb, 95e7ddf):
- **D2**: db257a0's runtime files (log, fiber_hle, runtime, switch2 comment, module, nvn_gpu_pool, nvn_pipeline, nvn_replay, api_dlss,
  temporal_ffx, overlay, play, hid, media/{film_debug.h (new), video_codec, movie_adec, movie_vdec, video_ffmpeg}). Conflict nvn_pipeline.cpp:
  ours (`config_get_str("nvn","dump_xfb")`) with upstream's `stage->hash`. Without D1 the keys are plain keys: comments and the new
  test say "diagnostic key", not "debug key" (`config_converted_switches_follow_their_keys`: env and ini reach the key). Also in
  D2, not in dev's commit: `xc1de_boot.cpp`'s F9 trace reads `[nvn] trace_span` (dev did this in features/debug_keys.cpp; here the
  runtime no longer reads `NXRT_TRACE_SPAN`, so the hotkey must follow); CONFIG.md and keys.tsv get 18 rows in upstream's backticked
  format (descriptions copied from dev's key table, `RT/` -> `src/`), `trace_snap_per_frame` and the `NXRT_LOG` row updated, the
  `nvn pad_dbg`/`hid_dbg` lines leave `config/undocumented.tsv`. `config/undocumented.tsv` is not deleted (that is D4's generator).
  Not in D2: `kDebugKeys` rows (D1). **Behaviour change to name in the PR**: `[nvn] pad_dbg` and `hid_dbg` were on by default and
  became one `[input] debug`, off by default (the over-range stick warning no longer logs unless set); renamed variables
  (`NXRT_FILM_TRACE` -> `NXRT_MEDIA_FILM_TRACE`, etc.) are listed in the MODIFICATIONS row.
- **D3**: `config_generation()`, `config_note_live`, `config_is_live`, `config_value.h` (final form: value and generation published
  together, an older read never overwrites a newer one), 7 readers (framegen_ffx, api_cmd_work, api_dlss_replay, nvn_gpu,
  nvn_gpu_texture, nvn_replay, vk_renderer; framegen_ffx conflict: both includes kept; framegen `dump_tick` reads `every` once as in
  a2ee5bb) and `tests/test_config_live.cpp` (5 tests). Left out, because they are other carried work: `config_debug_keys`,
  `config_key_type`, `config_peek` and the type registry (dev panel F1), `nvn_texture_registry.cpp` and the `trace_tex_heal` block of
  nvn_gpu_texture.cpp (the `trace_tex_size` probe, carry), the "(dev panel)" comments. D3 has no keys rows (no new key). Its
  only consumer on this base is the readers above; the PR text should say the dev panel is why, but it stands without it.
- **D1**: 95e7ddf with dev's final `kDebugKeys` (every row whose key is read in this tree, plus `prof sample_window_s` for A5; the
  rows of the probes that are not here (`xc1de` ui_probe, fps_load_trace, fx_arena_probe, `nvn` trace_tex_size, trace_tex_heal,
  film_slot_trace) go with their carried commits), `config_debug_enabled`/`config_is_debug_key`, the lookup gate, tests (test_log_config
  `config_converted_switches_are_debug_keys`, test_config_live `config_live_debug_key_needs_debug_mode`, test_soak), prof_run.py,
  tools/run/play.ps1, the launcher toggle (settings.js, en.js, template.json), CONFIG.md row + "Debug mode" list, keys.tsv row,
  MODIFICATIONS row, and `xc1de_boot.cpp`: F9 / Ctrl+F11 trace gated (the F10 ui_probe gate and the ui_lerp lines are E code, left
  for their carry). Without `config_debug_keys`, `config_key_type` and `config_peek` (F1 carry re-adds them).

Tests (clang-cl Release, `-DNXRT_ASTC2BC7=OFF`, ctest -j 8 minus the known failures; RTX 4090 PC) [measured]:
- ctest per branch: D2 **77/124**, D3 **77/125** (+`config_live`), D1 **77/125**; always the same 47 `nxrt_gfx_tests.exe` SegFaults of the
  baseline (A1 is not in these branches); nothing else fails. `log_config` 25/23/26, `config_live` 5/6 pass, `soak` 9 on D1.
- unittest `tools/tests`: OK (2) on D2, D3. Game-data guard: clean on each (1706 / 1707 / 1708 files).
- Regression checks: D2's new `log_path_keys_through_config` (NXRT_LOG shows in the config dump as `log = ... (env)`) FAILS with origin/main's
  log.cpp (24/25 passed, 1 failed at test_log_config.cpp:350) and passes with the fix; the second D2 test (env/ini reach the converted
  keys) passes before too, because `config_get_*` always read the environment: it guards the renames, not a bug. D3's `config_live` group
  does not compile on origin/main (no `config_generation`); 5/5 with the change. D1's `config_converted_switches_are_debug_keys` and
  `config_live_debug_key_needs_debug_mode` need the gate (not run against the old code).
- Smoke (`agent-run.ps1 -Seconds 60 -Build <dll>`, install's exe, DLLs built with `tools\dev\build-dll.ps1 -Root <d-build> -Out <scratch>`):
  D2+D3 merge 049d3c2 **PASS** (2209 frames, 0 errors, 260 warnings, 60.0 fps mean, 1% low 55.9; log shows `config: log = ... (env)`
  and `[system] language = 'Japanese' (env)`, i.e. D2 is active); D1 ea1f698 **PASS** (2176 frames, 0 errors, 261 warnings, 60.0 / 57.2),
  runs under `F:\Games\XB\work\sandbox\{HEAD,pr-debug-mode}\runs\20261213-*`. The warning counts were not compared with origin/main's run
  (leg 2 recorded errors only).
- Not run: the launcher frontend build for D1's toggle (JS/JSON edits only, three lines).

Next: leg 4 (E1, E2, E4).

2026-12-13, leg 3 review (main session): `/code-review medium` of D1-D3: one finding, in D1: `[gfx] screenshot` and
`screenshot_frame` are in kDebugKeys, so gfx_scene `environment_switches_force_headless_and_capture` (sets NXRT_GFX_SCREENSHOT)
got no capture with debug mode off. Hidden on the branch because nxrt_gfx_tests.exe crashes before main without A1. Fixed in
the test (`config_set("debug","enabled","1")` around it, as test_soak does): `pr/debug-mode` **bcadde3** (amended, parent still
049d3c2). Checked with A1's watchdog.cpp applied uncommitted: gfx_scene 5/7 + 1 FAIL without the fix, 6/7 (1 skip) with it.
dev has the same test and the same key list (carry layer: take bcadde3's version). The ~260 warnings of the leg-3 smokes match
the origin/main baseline run (HEAD 20261212-182620: 260). D2, D3: no findings.

2026-12-13, phase 2 leg 4 (E1, E2, E4; xc1de-feature). Branches (one commit each, author = the project account; built in the temporary
worktrees `e-build` and `e-mono`, removed after a clean status):

| branch | commit | base | title |
|---|---|---|---|
| `pr/film-slot-fix` (E1) | 1421a6a | `pr/xc1de-split-boot` (C3, 148f8fb) | XC1 DE NS2: the film draws the newest completed slot of its picture ring |
| `pr/film-slot-mono` (E1 on C1) | 6320546 | `pr/nvn-launch-defaults` (C1, 1054cb4) | the same title |
| `pr/xc1de-120fps` (E2) | 335881d | C3 (not on E1: E1 and E2 are independent) | XC1 DE NS2: 90 and 120 fps gameplay with a load guard |
| `pr/xc1de-ui-lerp` (E4) | 535ad8e | E2 | XC1 DE NS2: interpolate UI draws between the 30 Hz ticks above 60 fps |

**Which E1 for the PR text: `pr/film-slot-mono`.** It was cheap (one new module file next to xc1de_boot.cpp: `film_slot.cpp` + two
headers, the runtime hunks and rows identical to E1's, plus 3 lines in xc1de_boot.cpp and 2 in the CMake file), and it needs nothing of
C2/C3, which wait for upstream's answer (Decision 2). `pr/film-slot-fix` is the same change on C3 (`boot.cpp` instead); `next` takes
that one. Same runtime diff, same tests.

What each contains (from dev's final state, not its history; probes left out per Decision 6):
- **E1**: `xc1de/src/features/film_slot.{cpp,h}` and the new `film_slot_pick.h` (the slot choice as a pure function of the copy
  bookkeeping: `pick_slot(SlotState[3], since)`; `wrap_draw` fills the states, same logic as dev), the runtime
  `nvn::set_storage_bind_remap` (nvn_backend.h + api_cmd_state.cpp; MODIFICATIONS row), key row `[xc1de] film_slot_fix` in keys.tsv and
  CONFIG.md. Left out: the `[nvn] film_slot_trace` probe (nvn_film_probe.h, nvn_replay.cpp, video_codec.cpp, the `rec present` lines of
  api_cmd_state.cpp, `g_trace` in film_slot.cpp), `tools/dev/film_slots.py`, `tests/tt/film_0027.tt` (local). Comments name no local issue.
- **E2**: `features/framerate.{cpp,h}` (frame rate, cutscene cap, load guard), launcher: the "Pre-rendered films" select and the new fps hint
  (settings.js, en.js, template.json; the fps select with 90/120 already exists upstream), keys.tsv / CONFIG.md: `fps` rewritten (read
  by the launcher and framerate.cpp), new `cutscene_fps`, `fps_load_guard`, `fps_meter`, `fps_nominal`, `fps_vsync_hz`. **No runtime change**
  (so no MODIFICATIONS row). Left out: `fps_load_trace` and the `XC1DE_LOAD_TRACE` getenv with every trace-only line and backtrace
  (the guard's skip is unconditional above 60 fps); `wait_for_build` is exported by E4 only. Stays opt-in: upstream's default is unchanged
  (fps 60 / 0 arm nothing).
- **E4**: `features/ui_lerp.{cpp,h}` (namespace `xc1de_ui_lerp`; the `ui_probe` code, its summary thread and counters are gone), the
  launcher "Smooth menu animations" toggle, keys `ui_lerp`, `ui_lerp_snap`; `framerate.h` gains `wait_for_build`. Two changes from dev's
  behaviour: it is armed only with `[xc1de] fps` above 60 (at 60 and below dev wrapped the nine functions and passed everything
  through: gap <= 2 frames is "per frame"; now nothing is wrapped), and **F10 (A/B toggle) is not in it**: it is a debug-mode key
  (D1, carried), so `debug_keys.cpp` and `toggle_lerp()` stay with the carry layer.

Tests [measured; this PC: Ryzen 9 7900X3D, RTX 4090]:
- DLL (`tools\dev\build-dll.ps1 -Root <wt>`, xc1de_rt target): builds on E1 (C3 stack), E2, E4, mono; 0 errors, no new warnings in the new files.
- ctest (upstream's way: `runtime\scripts\build.ps1 -Jobs 16 -CMakeArgs ' -DNXRT_ASTC2BC7=OFF'`, `-E known failures`) on `pr/film-slot-mono`
  (E1's runtime = origin/main + 2 files; E2/E4 change no runtime source): **77/124, the same 47 `nxrt_gfx_tests.exe` SegFaults** as the baseline;
  with A1's watchdog.cpp applied uncommitted (so the gfx groups run) **124/124 pass**. No group tests the bind remap (it needs a recorded
  command buffer; not added).
- `py -3 -m unittest discover -s tools/tests`: OK on E1/mono (3 tests: the new `test_film_slot_pick`), E2, E4 (2 tests). It compiles
  `tools/tests/film_slot_pick_check.cpp` (7 cases: nothing seen, one copy, newest wins, busy slot skipped, clear leaves no picture, new film
  hides the old one, unusable slot) with clang++ / g++ / cl / `NXH_CXX`, skips without a compiler; with the `!busy` test removed from
  `pick_slot` it FAILS (the test bites). Game-data guard (origin/main's): clean on all four (1710 / 1707 / 1709 / 1710 files). Launcher:
  settings.js and en.js pass `node --check`, template.json parses; the Tauri build was not run.
- **0027 regression** (`tests/tt/film_0027.tt`, fixture `film-0027`, `-DebugMode`, `nvn.film_slot_trace=1`, then `tools/dev/film_slots.py`;
  the probe is not in the PRs, so each run used the DLL of the PR branch plus dev's probe hunks (1381848 + 0d5a266: nvn_film_probe.h,
  nvn_replay.cpp, video_codec.cpp, api_cmd_state.cpp, `g_trace` in film_slot.cpp) applied uncommitted; DLLs outside the repo):
  - **This machine presents 60 frames/s whatever the target** (swapchain `present mode fifo`, a 60 Hz display; the same as in 0027's own
    History; `latency.vsync_cap=0` did not change it), so "120 fps" runs here are 120 Hz game steps shown at 60 presents/s, not 120
    presented. [measured] every run's last 10 s window: mean 60.0 fps.
  - E1 alone (C3 stack; there is no frame-rate code, the game runs at 60 as upstream): fix on **PASS**, 0 steps back in 1768 presents
    (`F:\Games\XB\work\sandbox\e1-120\runs\20261213-003129`, and `e1-60\runs\20261213-003718`, the same config twice); fix off
    (`xc1de.film_slot_fix=0`) **FAIL**, 811 steps back in 1768 (`e1-off120\runs\20261213-004332`).
  - E1 + E2 + E4 (tmp stack, `[xc1de] fps = 120`): fix on **PASS**, 0 in 1768 (`e124-120\runs\20261213-005916`, the frame-rate code
    recognised main); fix off **FAIL**, 771 steps back (`e124-off120\runs\20261213-010506`).
  - `pr/film-slot-mono` (C1 base), 60 fps: **PASS**, 0 in 1766 (`mono-60\runs\20261213-011317`; "GPU != CPU at replay 1": one mismatch of the
    probe's own readback, 0 in the other runs; steps back 0 and no unmatched picture inside the film).
- **E2 120 fps smoke with save load** (`agent-run.ps1 -Build <E2 dll> -Save film-0027 -Script <leg M's m.tt> -Seconds 230 -Set xc1de.fps=120`):
  **PASS** (`e2-120\runs\20261213-005053`), 19297 frames, 0 errors, 268 warnings; log: `frame rate: XC1 DE NS2 main recognised ... target 120 fps
  ... load guard on`, `present interval 1: the game's frame rate is 120.00 fps`, and the guard fired on the save load: `UnmapPhysicalMemory(0x23a2560000,
  0x1260000) releases the buffer of live obj 0x2040a6f900 (nodes 0x23a25f2160)`, `update SKIPPED: nodes ... not mapped`, 2 updates skipped, no
  crash (0x23a25f2160 is the address of the original 2026-12-09 crash). Not run: the same load without the guard (the crash is a known
  120 fps result, docs/plans/xc1de-120fps.md).
- **E4 smoke** (same script, `xc1de.fps=120,latency.vsync_cap=0`): **PASS** (`e4-120\runs\20261213-005454`), 11863 frames, 0 errors, 263
  warnings, `ui lerp: on (snap over 0.250)`. No visual check (no capture); the menu result is the user's to verify.
- Not measured: 120 fps presented (display), E2/E4 cost, hardware list beyond this PC (Decision 8: not tested on AMD/Intel, other drivers).

Deviations: E2 is based on C3, not on E1 (they are independent), so `next` merges E1 and E2/E4 with trivial conflicts in boot.cpp (include and
install lines), CMakeLists.txt and keys.tsv/CONFIG.md (rows). E4 arms only above 60 fps and has no F10; E2 has no `fps_load_trace`.
`pr/film-slot-mono` is extra (asked as optional). The regression runs used a probe overlay that is carried, not committed.

2026-12-13, leg 4 review fixes (xc1de-feature). Three findings, all carried over from dev (**dev has the same three; not changed, `next` replaces it**).
Amended, still one commit each; `pr/xc1de-ui-lerp` rebased onto the amended E2:
- `pr/xc1de-120fps` 335881d -> **88bf2eb**: `wrap_svc_unmap_phys_ns2` / `wrap_svc_unmap_mem_ns2` bump `g_ns2_unmap_epoch` before the original SVC
  (as before) **and again after it returns** (`ns2_bump_unmap_epoch()`, acq_rel: the release half orders the unmap before the new value). A
  thread that cached a page under the first new epoch between bump and unmap now loses the entry at the second bump. Both bumps kept: the
  first covers headers checked while the unmap runs.
- `pr/xc1de-ui-lerp` 535ad8e -> **fdec7b8**: (2) the state logic moved to the pure header `features/ui_lerp_state.h` (`lerp_step`, time passed
  in). The same-frame branch remembers the first draw's input (`in[]`) and reuses `out` only for the same input; another input (shadow pass
  next to the main pass) is drawn as it is and the node's tick history is not touched (least surprising: no guess at a transform for an
  unrelated matrix, and its values cannot corrupt the interpolation of the main pass). (3) `draw50` restores word by word
  (`restore_unchanged`) only where the guest memory still holds what draw50 wrote; in place on guest memory, no host scratch (the draw reads
  the matrix and colour through guest addresses, so a host buffer is not possible).
- Tests: DLL builds on both (88 s / 114 s); `py -3 -m unittest discover -s tools/tests` OK on E4 (3 tests; new `test_ui_lerp_state` with
  `ui_lerp_state_check.cpp`, fails with the same-frame input check disabled); origin/main's game-data guard clean (1707 / 1712 files).
  E2: `agent-run -Build <E2 dll> -Save film-0027 -Script m.tt -Seconds 230 -Set xc1de.fps=120` **PASS** (`F:\Games\XB\work\sandbox\f-e2\runs\20261213-013604`,
  11825 frames, 0 errors, 263 warnings; guard armed, UnmapPhysicalMemory(0x23a2560000) released the live buffer, obj deleted, no crash).
  E4: menu script (title to Event Theater > main story, `-Set xc1de.fps=120,latency.vsync_cap=0`) **PASS** (`f-e4\runs\20261213-013934`, 5842 frames,
  0 errors, 260 warnings, `ui lerp: on`). No visual check; a race fix cannot be shown by a smoke (no repro of the window).
- Worktrees f-fix, f-lerp removed after clean status.

2026-12-13, phase 2 leg 5 (E5-E9; xc1de-feature, Opus). Branches (one commit each, author = the project account, Decision 1 message;
built in the temporary worktree `e-rt`, removed after a clean status):

| branch | commit | base | title |
|---|---|---|---|
| `pr/gfx-shadow-scale` (E5) | 415b054 | origin/main f814202 | Runtime: [gfx] shadow_scale for square power-of-two depth targets |
| `pr/romfs-generated-layer` (E6) | 4a7a263 | origin/main | Runtime: a generated romfs layer for a game's ini overrides |
| `pr/play-game-options` (E7) | 8e2ef12 | origin/main | Play: a game lists its own options on the F1 Graphics tab |
| `pr/xc1de-graphics-options` (E8) | 7a69071 | 11ecd4a = C3 148f8fb + merges of E5, E6, E7 (in E8's history only) | XC1 DE NS2: graphics options beyond the console, applied live |
| `pr/xc1de-map-distances` (E9) | 4e669b7 | E8 | XC1 DE NS2: draw, LOD and grass distance from the map data |

Bases: E5, E6, E7 are runtime-only and need nothing else, so origin/main, independent of each other. E8 uses all three (shadow_scale's
`gfx::tuning()` store, `fsapi::add_romfs_overlay`, `GamePlay::graphics_options`) and the feature layout of C3, so it sits on C3 with E5, E6
and E7 merged in (three `--no-ff` merges; conflicts only in keys.tsv / CONFIG.md, where C2 had removed the `qte_ring_smooth` row next to
E5's new one, and in MODIFICATIONS.md rows: both kept). E8 does not need D1: its probes are carried. E9 adds to E8's file and F1 list.

What each contains (from dev's final state; probes left out per Decision 6; MODIFICATIONS row per runtime PR, key rows hand-written in
upstream's backticked format in keys.tsv and CONFIG.md):
- **E5**: `compute_shadow_scale`, `shadow_scale_factor`, `tex_is_shadow_map`, `gfx::tuning().shadow_scale` (live), `tex_rescale(..., settings)`,
  the `attach_targets` line in nvn_replay.cpp; key row `[gfx] shadow_scale`. **Conflict resolved on upstream's code**: `render_scale()` keeps
  upstream's order and adds the shadow factor before the ladder lock: scene, else output, else shadow factor, else `ladder_lock_active() ?
  1.0001 : 1` (the pure `compute_render_scale`). `attachment_scale` returns the shadow scale before upstream's `compute_attachment_scale`
  (with its ladder / align arguments untouched); the two rules cannot meet (rungs are never square). Tests: dev's `shadow_scale_targets`
  (+2 rung sizes) and new `render_scale_with_shadow_scale_and_ladder_lock`, next to upstream's `attachment_scale_ladder_lock` and
  `locked_scene_alignment_*`.
- **E6**: `fsapi::add_romfs_overlay` (services_api.h), `fs::clear_generated_layers` (fs_romfs.h, for the test). **Conflict resolved on
  upstream's code**: `apply_mods` = `is_game_romfs` (upstream's `to_wide` + `absolute_host_path` + `equivalent` check, unchanged) +
  `apply_user_mods` (upstream's mods code, unchanged, its early returns now only end the mods part) + `apply_generated_layers` (paths through
  `absolute_host_path` too, so long paths work as for mods). New test `romfs_generated_layer_over_game_and_mods` (layer over the game above a
  mod, added files, not over a pack image, still applied with no mods folder, a layer registered after the build ignored, a missing folder
  skipped). **Deviation**: the xc1de lib_nx.ini part the plan listed under E6 is in E8 (E6 is a runtime PR on origin/main; the lib_nx code
  lives in C3's features/gfx_ns2.cpp).
- **E7**: c78a591's play_game.h / play_ui.cpp part (not dev's final, whose helpers moved into the carried dev panel's play_rows):
  `GameOption`, `GamePlay::graphics_options` / `graphics_option_count` / `options_title_zh/en` / `option_saved`, drawn after the base rows,
  Apply & Save / Revert / Defaults. `game_option_index` and `save_game_options(gp, shown, saved, err)` moved out of the anonymous namespace
  (declared in play_game.h) so the new group `play_game_options` (tests/gfx/test_play_game_options.cpp, 2 tests: stored choice read back
  with config_get_bool's spellings; only changed options written to a temp nxrt.ini, comments kept, option_saved called) can test them.
- **E8**: features/gfx_ns2.{cpp,h} sections 1 (lib_nx.ini overrides into work/xc1de_gfx/romfs, `add_romfs_overlay`) and 2 (F1 options,
  live switches into the render settings and post-effect slots, slot logs), the 8 non-distance options; boot.cpp (`g.play`, `main_base`,
  `xc1de_gfx::install`), CMake, launcher "Graphics (beyond console)" section (shadow, transparency, 6 post-effect toggles; locale strings;
  the orphan `settings.quality.*` / `shadowSize.game` strings replaced as on dev), 10 `[xc1de]` key rows. Net of dev: no F2 blink. Left out:
  `XC1DE_GFX_POKE_FILE`, `XC1DE_GFX_FADE_PROBE` (sections 2/3 of dev's file, carried).
- **E9**: gfx_ns2.cpp section 3 (chunk decompressor entry hooks, prop LOD / grass scaling), the 3 distance options in F1 and the launcher,
  `sites-main.txt` entryhooks `7100982c40` / `7100982de0` + sites README row, features/fx_arena.{cpp,h} without the probe (`g_probe`,
  `probe_frame`, `[xc1de] fx_arena_probe` carried), key rows `draw_distance`, `lod_distance`, `grass_distance`, `fx_arena_kb`. **The sites
  need a re-lift upstream (Set up re-lifts main once); the install's exe was lifted from dev, which has them, so the agent-run tests of the
  DLL here are valid. The PR text must say so.**

Tests [measured; Ryzen 9 7900X3D, RTX 4090]:
- DLL (`tools\dev\build-dll.ps1 -Root <e-rt>`): builds on all five, no errors, no warnings in the new files.
- ctest (`runtime\scripts\build.ps1 -Jobs 16 -CMakeArgs ' -DNXRT_ASTC2BC7=OFF'`, minus tools/ci/ctest_known_failures.txt) with A1's
  watchdog.cpp applied uncommitted: E5 124/124, E6 124/124, E7 125/125 (+`play_game_options`), E9 tree (C3 + E5-E7 + E8/E9) 125/125. Known
  groups run apart: `gfx_nvn_texgpu` 33/35 (the 2 ASTC tests fail with ASTC2BC7=OFF; `shadow_scale_targets`, `render_scale_with_shadow_scale_
  and_ladder_lock`, `attachment_scale_ladder_lock` pass), `svc_fs_romfs` 15/15, `play_ui` 3/7 with E7 and 3/7 on origin/main's play files
  (same failures). The run without A1 (the 47 gfx SegFaults) was not repeated. The new tests do not compile on origin/main (new API): no
  "before" run.
- `py -3 -m unittest discover -s tools/tests`: OK (2) on all five; origin/main's game-data guard: clean (1705/1705/1706/1708/1710 files).
- Launcher: settings.js and en.js pass `node --check`, template.json parses; the Tauri build was not run.
- Game (agent-run with the install's exe, lifted from dev, so E9's entry hooks are there; sound muted; this display presents 60/s):
  - E5 alone, `-Set gfx.shadow_scale=2`: **PASS** (`F:\Games\XB\work\sandbox\pr-gfx-shadow-scale\runs\20261213-013425`, 2184 frames, 0 errors,
    266 warnings): `shadow maps at 2x their size`, DEPTH16 2048x2048 rendered at 4096x4096 and 256x256 at 512x512, and `dynamic-resolution
    lock on` in the same run (both behaviours live together).
  - E6 alone, 60 s: **PASS** (`pr-romfs-generated-layer\runs\20261213-014322`, 2808 frames, 0 errors, 264 warnings; RomFS and mods path unchanged).
  - E8 (C3 + E5-E7 + E8), `-Set gfx.shadow_scale=2,xc1de.bloom=off,xc1de.transparency_res=full,xc1de.post_aa=off,xc1de.ambient_occlusion=off`:
    **PASS** (`pr-xc1de-graphics-options\runs\20261213-014424`, 2208 frames, 0 errors, 260 warnings): lib_nx.ini rewritten (TransReduction, tssao,
    bloom, AntiAliasing = off; 4 lines changed), `generated layer xc1de-graphics: 1 file(s), 1 replaced` with `mods: no folder at mods` (the case
    upstream's early return would have skipped), shadow maps at 2x. Not covered: the live part (F1 Apply & Save writing the render settings) needs
    the menu: the user's check.
  - **0026 regression on E9** (`tests\tt\event_theater_0026.tt -Seconds 420 -Set xc1de.draw_distance=4,xc1de.lod_distance=auto,xc1de.grass_distance=4,
    gfx.shadow_scale=4`, no fps change (E2 not in E9), no probe): `xc1de.fx_arena_kb=0` **FAIL** (`pr-xc1de-map-distances\runs\20261213-014550`:
    crash, last guest function f_71006a87e0, the 0026 signature, at 189 s); default (2048 KiB) **PASS** (`runs\20261213-014927`, 21502 frames,
    0 errors, 261 warnings; one arena per X, X replaced twice, the freed block reused: `0x7e0019e000` again; map distances applied, grass x4).
    So the overflow is the grass multiplier's at 60 fps too, as 0026 found.
- Not measured: GPU cost per shadow factor and per distance multiplier (missing from the PR texts), the Tauri build, the F1 live apply in game.

Deviations: the lib_nx.ini part is in E8, not E6 (above). E7 is cut from c78a591's form, not dev's final (dev's moved into the carried dev
panel), with two functions made public for its test. E8's history holds three local merge commits (C3 + E5, E6, E7), as D1's does. The
`next` integration merges E8/E9 with E2/E4 and E1 with trivial conflicts (boot.cpp includes/`main_base`/install lines, CMake list, keys rows).

2026-12-13, leg 5 review fixes (xc1de-feature). Six findings; each still one commit per branch (amended). **Dev has the same code for 1, 2, 4, 5, 6
(carried from dev; dev not changed, `next` replaces it)**; 3: dev keeps the helper in play_rows.h with the same "unoffered value shows as 0"
behaviour (same bug, not changed).
| branch | old | new |
|---|---|---|
| `pr/gfx-shadow-scale` (E5) | 415b054 | **99f6754** |
| `pr/romfs-generated-layer` (E6) | 4a7a263 | 4a7a263 (unchanged) |
| `pr/play-game-options` (E7) | 8e2ef12 | **151a111** |
| E8 base (local merge, C3 148f8fb + E5 + E6 + E7; merges 85bc117, ea36a0a, a53104f; conflicts as before, resolved the same way) | 11ecd4a | **a53104f** |
| `pr/xc1de-graphics-options` (E8) | 7a69071 | **7f037de** |
| `pr/xc1de-map-distances` (E9, rebased onto the new E8) | 4e669b7 | **a83e3c3** |
1. E5 `tex_rescale`: a failed remake blocks via the pure `rescale_failure_blocks(settings, to, from)`: without `settings` as before (going to 1),
   with `settings` only an upscale (`to > from`), so a map stuck at 4x can be lowered later (it retries each pass, and the warning repeats per pass;
   accepted for a rare failure that frees nothing). Test: checks added to `shadow_scale_targets` (the Vulkan failure itself cannot be forced).
2. E5 nvn_replay.cpp: `tex_is_shadow_map(ts[i])` as `settings` on the mixed-scale lowering (~l.1095), the storage-image lowering (~l.2462) and the
   upscaler destination (~l.6597). Side effect, deliberate: a shadow map lowered there is no longer blocked for good, so it can be remade up
   again in a later pass (a map is in a pass of its own in this game; a mixed pass with one would remake it each pass). No test: the paths
   need a live device.
3. E7: `game_option_saved_index` returns -1 for a stored value no row offers; the F1 page keeps it as the saved choice, so Defaults / picking
   the first row differs from it and is written; Revert shows max(0, saved). `play_game_options`: new checks (-1 for 3, `save_game_options` with
   saved -1 writes `shadow_scale=1`).
4. E8 `find_lib_nx_source`: the file of the highest-priority enabled mod that ships `romfs/monolib/shader/lib_nx.ini` (upstream's order: `[mods] order`
   first, then by name, first = highest; `disabled` / `pending_rebuild` skipped), else the game's; the layer is built from it and
   `live_context` compares against it (one cached lookup). A mod that ships the file in another layout (Atmosphere folders, option layers,
   two copies) is not followed: no source, the layer is skipped (a stale generated file removed) and a warning names the mod.
5. E8: every path comes from UTF-8 through `MultiByteToWideChar` (`path_from_utf8`: `[fs] romfs`, `[fs] mods`, mod names) and goes out through
   `WideCharToMultiByte` (`utf8_of`: the overlay dir, logs, reasons); no `path::string()` is left in the file.
6. E9: `xc1de_fx_arena::armed()`; `load_map_distances` clamps grass to 1 with a W line unless it is armed; boot.cpp installs fx_arena before
   xc1de_gfx (the setting asks it).
Tests [measured]: DLLs build on E8 (84 s) and E9 (109 s), no new warnings in the touched files; ctest minus known failures with A1's
watchdog.cpp applied uncommitted (reverted after): E5 124/124, E7 125/125 (`play_game_options` passes); `gfx_nvn_texgpu` 33/35 on E5 (the 2 ASTC
tests, ASTC2BC7=OFF; `shadow_scale_targets` with the new checks passes), 31/33 on E7 (same 2), `svc_fs_romfs` passes. The E9 tree's ctest was not
rerun (runtime = the E5/E7 trees merged; E8/E9 touch xc1de only). unittest OK and the game-data guard clean on all four (1705/1706/1708/1710).
New tests do not compile before the fix (the new API): no "before" run.
Game (agent-run -Build, muted): E8 five options (`gfx.shadow_scale=2,xc1de.bloom=off,transparency_res=full,post_aa=off,ambient_occlusion=off`)
**PASS** (`F:\Games\XB\work\sandbox\pr-xc1de-graphics-options\runs\20261213-021039`, 2119 frames, 0 errors, 259 warnings; 4 lines rewritten, layer 1 replaced).
E8 with a test mod (`-Set fs.mods=<scratchpad>\testmods`, mod `zz-libnx` with its own lib_nx.ini, `tssaoRadius = 1.5`, plus `xc1de.bloom=off`)
**PASS** (`...\runs\20261213-021149`, 2231 frames, 0 errors, 261 warnings): `overrides are laid over the file of the mod 'zz-libnx'`, generated file keeps
`tssaoRadius = 1.5` and has `bloom=off` (before: the vanilla file replaced the mod's). agent-run has no mods switch of its own; `-Set fs.mods=` works.
Not covered: the live toggles with a mod present (needs the F1 menu).
E9 0026 (`event_theater_0026.tt -Seconds 420 -Set xc1de.draw_distance=4,lod_distance=auto,grass_distance=4,gfx.shadow_scale=4`): `xc1de.fx_arena_kb=0`
**PASS now** (`pr-xc1de-map-distances\runs\20261213-021315`, 21499 frames, 0 errors, 264 warnings; `grass_distance = 4 needs the enlarged effect arena ...
not armed: grass stays at the console's distance`, `grass x1`; it was FAIL before, `runs\20261213-014550`); default **PASS** (`runs\20261213-021954`,
21499 frames, 0 errors, 261 warnings). Worktrees e5, e7, e8, e9 removed after clean status; temp branch tmp-e8 deleted.

2026-12-13, leg 5 second review fixes (xc1de-feature). Six findings; each pr/* branch still one own commit (amended), E8's local merge redone.
| branch | old | new |
|---|---|---|
| `pr/gfx-shadow-scale` (E5) | 99f6754 | **8330686** |
| `pr/romfs-generated-layer` (E6) | 4a7a263 | 4a7a263 (unchanged) |
| `pr/play-game-options` (E7) | 151a111 | **56d3a86** |
| E8 base (local merge, C3 148f8fb + E5 + E6 + E7; merges 76d11a2, 11b0de8, 2dd9361; keys.tsv / CONFIG.md as in 85bc117, MODIFICATIONS rows as in a53104f with the new E5 / E7 rows) | a53104f | **2dd9361** |
| `pr/xc1de-graphics-options` (E8, cherry-picked unchanged) | 7f037de | **f025246** |
| `pr/xc1de-map-distances` (E9, rebased onto the new E8, amended) | a83e3c3 | **6d89935** |

**E5: the shadow-map scale state, as a whole** (comment at `shadow_map_wanted`, nvn_gpu_texture.cpp; replaces `rescale_failure_blocks` and
`tex_rescale`'s `settings`, which is now `forced`). A shadow map (`tex_is_shadow_map`: square power-of-two depth, >= 256; no other rule scales
those) has `scale` and `ShadowMapState {cap, frozen}`; other textures keep upstream's rule (going to 1 is for good, `scale_blocked`).
1. Wanted = the setting's scale (live `[gfx] shadow_scale`), at most `cap`. A setting change moves the map up or down at its next pass as a
   render target; a lowering the setting asks for is not for good.
2. Forced lower (a render target of the same pass is lower, or the draw writes an unscaled storage image: `tex_rescale(..., forced = true)`):
   the map goes down and `cap` = that scale for good (the lowest). No later pass or setting raises it: no remake back and forth per pass
   (finding 1).
3. A failed remake (up or down, forced or not) keeps the scale and sets `frozen` = the setting epoch (+1 per change seen by
   `shadow_scale_factor`): wanted = the current scale and `tex_rescale` tries nothing, not even a forced lowering, until the setting changes;
   then one new try. One warning per map per setting change, never per pass (finding 2); a failed upscale no longer blocks a later lower
   setting (finding 3). A failed forced lowering records `cap` too, so the try after a change goes to the pass's scale; until it succeeds
   that pass draws mixed scales, as for any texture whose remake fails (deliberate: retrying per pass costs a create_image each time).
4. `render_scale()` ("is scaling on") stays off 1 (1.0001) once a factor above 1 was seen, so after a live 2 -> 1 the maps not yet redrawn
   still get their scale in the support buffer (finding 4). Cost after turning it off: the support-buffer scales are computed per draw as
   with any render scale.
Test `shadow_map_state_rules` (raise / lower by setting, pass-forced lower stays at later passes and settings, a 2x cap with a lower setting,
failed upscale frozen then cleared by a setting change, failed forced lowering not retried in the same epoch and retried once after, failed
settings lowering), `render_scale_with_shadow_scale_and_ladder_lock` + the "back to 1, still on" case. MODIFICATIONS row rewritten.
**E7**: per-row `game_opt_touched` (card_choice sets it, Defaults sets all, Revert and a successful save clear it); `save_game_options(gp,
shown, saved, touched, err)` writes a row only when touched and changed, so an unrelated Apply & Save keeps `draw_distance = 2.5`. Test
extended: shadow_scale = 2.5 survives a save of bloom; touching its row (Console) writes 1; a touched unchanged row writes nothing.
**E9**: `xc1de_fx_arena::enlarged()` (new; `armed()` stays "hooked"): armed, no X drawing on the game's 128 KiB arena (`g_on_game`: an X
whose block could not be had), and a free block ready for the next X. fx_arena keeps one free block ready (`keep_spare`: made at install, so the
first map's grass does not wait for the first effect frame, and again whenever none is ready, e.g. while a replaced X's block retires; blocks
are reused once retired, so the 0026 run ends with 3 blocks of 2 x 2 MiB + a guard page from the kernel region). A first version that
counted a retiring block as the spare held the grass of the Event Theater area (`ma0000/bin keeps the console's grass` at 64 s, right after
X was replaced: `runs\20261213-024529`, PASS but wrong); fixed before the amend.
gfx_ns2's chunk hook raises a foliage chunk's grass only while `enlarged()` holds; otherwise that area keeps the console's grass (W line,
first 5 per hook): an area keeps the grass it loaded with, so a later loss (a new X whose block fails) can only meet already raised areas if
the spare also failed (logged by fx_arena). `load_map_distances` keeps the start-up clamp on `armed()`. keys.tsv `fx_arena_kb` row updated.
**Dev** (not changed): E5 1 no (dev blocks a pass-forced lowering to 1 for good, the ping-pong came from the last round), 2 yes in upstream's
form (a failed lowering to 1 is retried per pass), 3 yes (dev blocks on a failed settings remake), 4 yes (dev's render_scale() returns the
factor, 1 after 2 -> 1); E7 no (dev's play_rows has no -1 saved index; it keeps the older "unoffered value shows as 0" behaviour); E9 worse on
dev (no clamp at all: fx_arena_kb = 0 with grass > 1 overflows).
Tests [measured]: ctest (`runtime\scripts\build.ps1 -Jobs 16 -CMakeArgs ' -DNXRT_ASTC2BC7=OFF'`, minus ctest_known_failures.txt) with A1's
watchdog.cpp applied uncommitted (reverted after): E5 124/124, E7 125/125; named groups: `gfx_nvn_texgpu` 34/36 on E5 (`shadow_scale_targets`,
`shadow_map_state_rules`, `render_scale_with_shadow_scale_and_ladder_lock` pass; the 2 ASTC tests fail with ASTC2BC7=OFF, as before) and 33/35 on
E7 (same 2), `play_game_options` passes, `svc_fs_romfs` passes. E9 tree's ctest not rerun (its runtime is the E5/E6/E7 merge, no conflict in
runtime code). New tests use the new API, so they do not compile before the fix: no "before" run. DLLs build on E5 (116 s), E8, E9; no warnings
in the touched files. unittest OK and game-data guard clean on E5/E7/E8/E9 (1705/1706/1708/1710); `tools\ci\check.ps1` on the realign worktree ok.
Game (agent-run -Build, muted):
- E5, `-Set gfx.shadow_scale=2`, 60 s: **PASS** (`F:\Games\XB\work\sandbox\pr-gfx-shadow-scale\runs\20261213-024203`, 2227 frames, 0 errors, 260
  warnings): 47 "now rendered at" lines in all (under the log's cap of 60, so every remake is logged), none of a DEPTH16 map (the maps are made
  at 2x when first attached), at most 2 per texture (the scene targets' raise then pass-forced lowering), 0 "cannot remake". The pass-forced
  path for a shadow map does not occur in this game's opening (covered by the unit test).
- E8, five options, 60 s: **PASS** (`pr-xc1de-graphics-options\runs\20261213-024422`, 2235 frames, 0 errors, 260 warnings; lib_nx.ini 4 lines rewritten).
- E9 0026 (`event_theater_0026.tt -Seconds 420 -Set xc1de.draw_distance=4,lod_distance=auto,grass_distance=4,gfx.shadow_scale=4`), default:
  **PASS** (`pr-xc1de-map-distances\runs\20261213-025243`, 21488 frames, 0 errors, 262 warnings; X replaced twice, each new X on a ready block at
  once, grass x4 applied to ma0000 at 10.9 s and again at 64.5 s, ma1401 at 69.6 s).
- E9 0026 with `xc1de.fx_arena_kb=0` and the same multipliers: **PASS** (`runs\20261213-025856`, 21508 frames, 0 errors, 263 warnings): not
  armed, grass clamped at start (`grass_distance = 4 needs the enlarged effect arena ... grass stays at the console's distance`, `grass x1`).
  The "armed but no block" case (kernel region out of room) cannot be forced in a run; `enlarged()` covers it by the rule above.
Not covered: the F1 live apply (Apply & Save, Revert, Defaults with an unoffered stored value; a live shadow_scale 2 -> 1) needs the menu: the
user's check. Worktrees e5, e7, e8, e9 removed after clean status; temp branch tmp-e8 deleted.

2026-12-13, leg 5 third review fixes (xc1de-feature). Three findings; each pr/* branch still one own commit (amended), E8's local merge redone.
| branch | old | new |
|---|---|---|
| `pr/gfx-shadow-scale` (E5) | 8330686 | **f78e15f** |
| `pr/romfs-generated-layer` (E6) | 4a7a263 | 4a7a263 (unchanged) |
| `pr/play-game-options` (E7) | 56d3a86 | 56d3a86 (unchanged) |
| E8 base (local merge, C3 148f8fb + E5 + E6 + E7; merges 2b2c7a7, fb7bb98, d09633d; conflicts resolved by taking 76d11a2 / 11b0de8 / 2dd9361's file plus the new E5 MODIFICATIONS wording: the tree is 2dd9361's + exactly E5's delta) | 2dd9361 | **d09633d** |
| `pr/xc1de-graphics-options` (E8, cherry-picked unchanged) | f025246 | **5900381** |
| `pr/xc1de-map-distances` (E9, amended, rebased onto the new E8) | 6d89935 | **0a6bb99** |

1. **E5**: the storage-image lowering (`nvn_replay.cpp`, "bound as a storage image") passes `forced = true`, like the mixed-scale
   (~l.1094) and storage-draw render-target (~l.2461) lowerings: a shadow map written through a storage binding is capped at 1 (rule 2) and
   the next `attach_targets` no longer raises it (two remakes + blits per frame before). Every `tex_rescale` call site checked: the other
   three (~l.1084 "used as a render target", ~l.6596 "upscaler already at output size", api_dlss_replay.cpp ~l.693 "the upscaler's output")
   go to `tex_scale_wanted`, not a pass-forced lowering, so they stay unforced. `shadow_map_state_rules` gets the case that shows why
   (an unforced lowering at the same setting is raised again at the next pass). MODIFICATIONS row names both forced call kinds.
2. + 3. **E9, new design** (replaces `keep_spare` / `g_on_game` / the dynamic spare): a fixed pool. Rules in the comment at the top of
   fx_arena.cpp; the pure part in `xc1de/src/features/fx_arena_rules.h` (`pick`, `ready_count`, `on_game_count`, `grass_may_rise`):
   1. install() reserves kPool = 4 blocks of `fx_arena_kb` (2 x 2 MiB + guard page each: 16 MiB of the 4 GiB kernel region) before the
      first frame; the most at once in the 0026 run is 2 (one X drawing, the replaced one retiring).
   2. An X takes a block at its first frame begin (and when made anew or grown): smallest ready free block; else (frame-time fallback)
      a retiring one early, a new kernel block, and only last the game's arena (kept as an arena entry with base 0, retried every frame
      begin). Raised grass reaches the 128 KiB arena only if all four are taken or kept and the kernel region refuses a few MiB.
   3. Blocks come back only on positive evidence (grown, made anew, replaced), as before; a replaced X's entry goes with or without a
      block (finding 2: an X on the game's arena is now an arena entry, so `retire_replaced` removes it).
   4. At every frame begin, before handing out or counting, free blocks any X seen points into become kKept (`keep_pointed_into`), so
      `pick` and `ready_count` see the same blocks (finding 3).
   5. `enlarged()` = armed && all kPool reserved && `ready_count` >= 1 && no X drawn on the game's arena within the last 64 frame begins
      (a deleted X stops counting: finding 2 cannot hold grass down for the session).
   Also found while checking a fallback: base == 0 (the allocators' drop path) cannot serve as one: the grass allocator main+0x69fa40
   writes through base + offset without the check (comment in fx_arena.cpp). keys.tsv `fx_arena_kb` row and the fx_arena.h / gfx_ns2.cpp
   comments updated. No-game test `xc1de/tests/fx_arena_rules_test.cpp` (target `xc1de_fx_arena_rules_test`, EXCLUDE_FROM_ALL, ctest
   `xc1de_fx_arena_rules`: replace cycle, kKept neither picked nor counted, early fallback, best fit, an X on the game's arena stops
   counting after 64 frame begins or a block, the gate's five inputs). It uses the new API, so no "before" run.
**Dev** (not changed): E5 finding 1 no (dev's going to 1 is for good for every texture, so the unforced storage lowering cannot
ping-pong there); E9 findings 2 and 3 no (dev's fx_arena has no grass gate at all: an X on the game's arena with grass > 1 overflows).
Tests [measured]: E5 ctest (`build.ps1 -Jobs 16 -CMakeArgs ' -DNXRT_ASTC2BC7=OFF'`, minus ctest_known_failures.txt, A1's watchdog.cpp
applied uncommitted, reverted after) **124/124**; `gfx_nvn_texgpu` 34/36 (`shadow_scale_targets`, `shadow_map_state_rules` with the new
case, `render_scale_with_shadow_scale_and_ladder_lock` pass; the 2 ASTC tests fail with ASTC2BC7=OFF, as before). E6/E7 unchanged (not
rerun). DLLs build on E5 and E9 (E9 contains E8), no warnings in fx_arena / gfx_ns2; `xc1de_fx_arena_rules` **passes** (built in E9's DLL
tree). unittest OK and origin/main's game-data guard clean on E5 / E8 / E9 (1705 / 1708 / 1712 files). `tools\ci\check.ps1` on the realign
worktree ok.
Game (agent-run -Build, muted, the install's exe):
- E5, `-Set gfx.shadow_scale=2`, 60 s: **PASS** (`F:\Games\XB\work\sandbox\pr-gfx-shadow-scale\runs\20261213-032017`, 2215 frames, 0 errors,
  260 warnings; the stamp says 8330686 because the DLL was built from the worktree before the amend, with the change in it): 47 remakes
  in all, the last at 11.3 s (none per frame), at most 2 per texture, 5 "bound as a storage image" (scene-size R32UI/RG32UI targets, none a
  shadow map), 0 of a square depth map, 0 "cannot remake". The storage path for a shadow map does not occur in the opening (unit test).
- E9 0026 (`event_theater_0026.tt -Seconds 420 -Set xc1de.draw_distance=4,lod_distance=auto,grass_distance=4,gfx.shadow_scale=4`), default:
  **PASS** (`pr-xc1de-map-distances\runs\20261213-032204`, 21491 frames, 0 errors, 263 warnings): `4 of 4 blocks reserved` at 1.2 s; X
  replaced twice (64.3 s, 69.5 s), each new X on a pool block at once (0x7e00401000, then the first one again, retired by then); grass x4
  on ma0000 at 10.5 s and 64.5 s, ma1401 at 69.6 s; no "keeps the console's grass", no overflow / full lines.
- E9 0026 with `xc1de.fx_arena_kb=0`, same multipliers: **PASS** (`runs\20261213-032821`, 21487 frames, 0 errors, 262 warnings): not
  armed, `grass_distance = 4 needs the enlarged effect arena ... grass stays at the console's distance`, `grass x1`.
- E9 longer (scratch script: the 0026 entry, + / A, played again twice; 600 s, same multipliers): **PASS** (`runs\20261213-033446`, 30544
  frames, 0 errors, 262 warnings). A at the pause menu skips the event into the new game's first battle (shots), so no further X or area
  change after the two replacements at 64 / 69 s; grass stayed x4 through 530 s of play after them (no hold lines).
- E9 on the save path (`-Save film-0027 -Script tests\tt\film_0027.tt -Seconds 440`, same multipliers): **PASS** (`runs\20261213-034422`,
  20263 frames, 0 errors, 297 warnings, the film played): X made anew at the same address at 108.6 s (old block retired, new X on the
  second pool block) and replaced at 313.3 s (on the first block again); grass x4 on ma0000 (10.3 s), ma1401 (108.8 s) and ma0101 (313.4 s,
  after both X changes); no hold, overflow or full lines.
Not covered: the pool-exhausted fallback (early reuse, kernel block, game's arena) cannot be forced in a run: unit test only. Worktrees
e5, e8, e9 removed after clean status; temp branch tmp-e8 deleted.

2026-12-13, phase 2 leg 6 (integration branch `next`; xc1de-feature, Opus). Worktree `.claude/worktrees/next` (ASTC sources copied in),
branch `next` from origin/main f814202. **Head: the last commit of `next` is the bookkeeping copy of this entry; code head a663b28** (all checks below ran on the a663b28 tree: the DLL stamp says 927207d-dirty, built with a663b28's one-line `<map>` fix uncommitted).
Hashes confirmed against this Status before merging (latest entries win): A1 8cce557, A2 3d6bdb4, A3 1eb2e44, A4 0e2989d, A5 b55b53a,
A7 1da11f3, B2 be2f1be, C3 148f8fb (brings C1 1054cb4, C2 b96ba46), D2 0d432ca, D3 1fa0751, D1 bcadde3 (on 049d3c2), E1 `pr/film-slot-fix`
1421a6a, E4 fdec7b8 (brings E2 88bf2eb), E9 0a6bb99 (brings E8 5900381 on d09633d = C3 + E5 f78e15f + E6 4a7a263 + E7 56d3a86). Not merged:
`pr/setup-o2-native` (B1 dropped), `pr/film-slot-mono` (offer-only variant of E1).

**Merges** (`--no-ff`, in that order: 14 merge commits 705875b..1d26897). Conflicts and how they were resolved:
- `MODIFICATIONS.md` on A2, A3, A4, A5, A7, D2, D3, D1, E1, E9: both rows kept, the later PR's row on top (no duplicate rows).
- D2 and D1 vs C3: both edit `xc1de_boot.cpp`, which C3 deleted. D2's hunk (`[nvn] trace_span` through `config_get_int` instead of
  `getenv("NXRT_TRACE_SPAN")`) and D1's (F9 / Ctrl+F11 only in debug mode, the unfocused-window note for F9 likewise) applied to
  `features/debug_keys.cpp` by hand (+ `#include "nxrt/config.h"`); `xc1de_boot.cpp` stays deleted.
- E4 vs E1 and E9 vs E1+E2+E4: `boot.cpp` (header comment lists all modules; includes; install order fx_arena, gfx, framerate, ui_lerp,
  film_slot = E9's "fx_arena first" + dev's order for the rest), `xc1de/release/CMakeLists.txt` (all module sources), `keys.tsv` /
  `CONFIG.md` (rows sorted by key; E2's rewritten `fps` row wins over the original that E1 / E8 carried).
**Carry** (8981421 + a663b28; our code, not offered; from dev's final files, adapted onto the PR code, never dev's pre-review hunks):
- D4: `tools/ci/config_table.py`, `config/key-docs.tsv` (descriptions of the 32 keys a PR or 0.0.3 changed taken from next's
  upstream-format rows; 6 upstream 0.0.3 keys added: `watchdog_boot_seconds`, `starvation_lean`, `starvation_idle_poll_ms`,
  `vma_adaptive_blocks`, `pool_prefer_cached`, `align_scene`), `config/keys.tsv` regenerated (541 keys, `--check` ok), CONFIG.md and
  SETTINGS.md as on dev, `config/undocumented.tsv` removed.
- F1 dev panel: runtime overlay strip (`overlay.{h,cpp}`), `dev_panel.{h,cpp}`, `play_rows.{h,cpp}` (without its own
  `game_option_index`: E7's in play_game.h is used, so the reviewed touched/saved rules hold), `play.cpp` (apply_unsaved, for_save, A/B
  key, pointer), `play.h`, `play_ui.h`, `play_game.h` (`dev_options`), `config.{h,cpp}` (`config_debug_keys`, `config_key_type`,
  `config_peek`, typed `config_note_live`), `config_value.h`, `framegen_ffx.cpp` (dump_every read once), `gfx.cmake` (build commit for the
  panel), tests `test_play_rows.cpp`, `test_config_live.cpp`, `input.cpp` (mouse capture yields to the strip). **The F1 page keeps E7's
  hand-written cards** (dev's move of the page onto play_rows is not carried: it would have replaced the reviewed E7 page code).
- E3: `game::Info::frame_gen_unsupported` (game.h, xc1dens2_data.cpp, framegen.cpp), launcher frame-gen field removed, COMPATIBILITY.md.
- Probes: `[nvn] film_slot_trace` (nvn_film_probe.h, api_cmd_state.cpp, nvn_replay.cpp, video_codec.cpp, film_slot.cpp `g_trace`),
  `[nvn] trace_tex_size` / `trace_tex_heal` (nvn_core.h, nvn_texture_registry.cpp, nvn_gpu_texture.cpp, nvn_replay.cpp),
  `XC1DE_GFX_POKE_FILE` / `XC1DE_GFX_FADE_PROBE` (gfx_ns2.cpp sections D1 / D2, debug mode only), F10 UI interpolation A/B (new
  `xc1de_ui_lerp::toggle_lerp`, debug mode; launcher hint).
- `tools/build/build-boot.ps1` compiles every feature module (the PR branches list only C3's four: noted in the PR texts).
- Profiles / scripts as dev: `config/profiles/xc1de.ini` and `tools/run/prefill.ps1` without `NXRT_NVN_DS_DEBUG`, nxrt.ini.in comment.
- **Not carried** (issue 0029): `ui_probe`, `fx_arena_probe`, `fps_load_trace` (their host code was redesigned by the reviews); their
  keys left kDebugKeys and key-docs.tsv.
- MODIFICATIONS.md: four "(carried, not offered)" rows on top (E3, film_slot_trace, trace_tex_size, dev panel).
**Local** (927207d): **copied, not merged**, from feature/upstream-realign: that branch starts from dev, so merging it would pull dev's
whole history and its pre-review code into next (every reviewed file would conflict again). Copied: `.claude/**`, CLAUDE.md, `.gitignore`
(worktrees, settings.local.json), `docs/{issues,plans,testing}/**`, `docs/{ISSUES,INVARIANTS,DIAGNOSTICS,TESTING}.md`, `tools/dev/**`,
`tests/tt/*.tt`, `tools/ci/check.ps1` + `allow-*.txt` (allowlists shrunk with `-UpdateAllowlists`), `tools/README.md` dev-scripts part,
TODO-XC1DE.md notes (C2's text about the deleted XC2 hooks kept). The final bookkeeping of this leg (this entry, issue 0028 / 0029, the PR texts) is copied again as the last commit of `next`.

**Parity** (`git diff dev next --stat`: 136 files). Every difference, by group:

| group | files | why |
|---|---|---|
| upstream 0.0.3 content dev lacks | 51: `.github/**`, CONTRIBUTING.md, README.md, docs/BUILD.md, RELEASE-NOTES.md, launcher version (package*.json, Cargo.*, tauri.conf.json), RT 0.0.3 changes dev never had (xc1dens2_core, diag.h, gen_extras/taau shaders + .inc, hdr_nvn, hdr_tonemap_scene, taau.h, temporal.h, temporal_dlss, nvn_gpl, nvn_pipeline.h, nvn_pool_policy.h, nvn_prewarm, nvn_shaders, nvn_spirv_patch, vk_device, vk_gauges.h, starvation_guard, svc_memory, time.cpp; tests gfx_device, nvn_pool_import, vk_guard, kernel_starvation, prewarm_detach, svc_fs, svc_fs_romfs, svc_time, watchdog), tools/ci/{check_no_game_data.py, ctest_known_failures.txt, game_data_allow.txt}, tools/mods/exefs_patch.py, tools/shader/cache/extract_xc1de.py, tools/tests/test_exefs_patch_caves.py | upstream 0.0.3 (dev is on bb00ae8) |
| both changed (0.0.3 + ours), next has upstream's code + the PR | 21 "DU": dispatch.{h,cpp}, sampler.cpp, watchdog.cpp, framegen*.cpp, temporal_ffx.cpp, nvn_gpu*.cpp/.h, nvn_pipeline.cpp, nvn_replay.cpp, fs_romfs.cpp, test_nvn_texgpu.cpp, test_soak.cpp, build-release.ps1, xc1de_setup.py, release/CMakeLists.txt, keys.tsv, CONFIG.md, MODIFICATIONS.md | conflict resolutions made in the PRs (A1, A4, A5, B2, D2, D3, E5, E6) on upstream's newer code; dev's side is its older base |
| review fixes (dev still has the bug) | crash.cpp + test_crash (A2 overflow worker), nvn_gpu_texture.cpp / nvn_replay.cpp / test_nvn_texgpu (E5 shadow scale state, forced storage lowering), fx_arena.{cpp,h} + fx_arena_rules.h + xc1de/tests (E9 fixed pool), ui_lerp.{cpp,h} + ui_lerp_state.h + tools/tests ui_lerp (E4 same-frame input, restore_unchanged), framerate.cpp (E2 epoch bump after the unmap), play_ui.cpp / play_game.h / test_play_game_options (E7 touched flag), gfx_ns2.cpp (E6/E8 lib_nx from mods, UTF-8 paths), fs_romfs.{h,cpp}, boot.cpp (C1 launch-default order), test_gfx_scene.cpp (D1 screenshot test) | legs 1-5 review findings |
| new PR files dev never had | film_slot_pick.h + tools/tests film_slot_pick (E1), test_helper_headers.py / neon_helpers_check.cpp / test_setup_helper_headers.py (B2), test_play_game_options.cpp (E7), fx_arena_rules.h + fx_arena_rules_test.cpp (E9), ui_lerp_state.h + its test (E4) | tests added for the PRs |
| B1 absent | xc1de_setup.py (`-O1` + upstream's `cpu_variant`, no -O2 / native), docs/ENVIRONMENT.md B1 paragraph | B1 dropped. **The installed `xc1de_boot.exe` was linked by dev's setup with `-O2 -mcpu=znver4`: the user's next Set up run from next relinks it with upstream's flags (measured equal, leg M follow-up).** |
| deliberate drops / not carried | ui_lerp.cpp ui_probe, fx_arena.cpp probe, framerate.cpp load trace (issue 0029); dev's F1-page-on-play_rows move (play_ui.cpp -170 dev lines); E4 arms only above 60 fps; E2 has no fps_load_trace | review decisions / issue 0029 |
| wording only | "diagnostic key" (D1/D2 PR wording) vs dev's "debug key" in ~12 comments (api_*, fiber_hle, module.cpp, movie_*, video_*, hid.cpp, vk_renderer); "issue NNNN" references dropped from PR code comments; switch2.cpp comment | PR style |
| local layer differences | docs/issues/0028 + README, docs/plans/upstream-realign.md, tools/dev/agent-run.ps1 (-Unset/-Exe/mute), TODO-XC1DE.md | the realign branch is newer than dev |

**Checks on next** [measured, this PC: Ryzen 9 7900X3D, RTX 4090, driver 610.88; display presents at most 60/s tonight, so "120 fps" runs
are judged by the game step: `vsync_period(main+0x98ba00) ... returns 8.333 ms` (limiter and load meter) and `frame rate: ... target 120 fps`]:
- `tools\dev\build-dll.ps1` (next worktree): first build failed in the carried poke-file code (`std::map` without `<map>`), fixed in a663b28;
  then **ok**, no warnings in the carried / merged files beyond the pre-existing ones.
- `tools\ci\check.ps1`: **ok** (config_table ok, 541 keys); allowlists shrunk with `-UpdateAllowlists` (XC1DE_LOAD_TRACE gone).
- Runtime ctest (`runtime\scripts\build.ps1 -Jobs 16 -CMakeArgs ' -DNXRT_ASTC2BC7=OFF'`, `-E` known failures, -j 8): **129/129 pass** (A1 in:
  the gfx groups run; + play_rows, config_live, play_game_options). Known-failure list (report-only): 16/30 pass = exactly the 16 groups the
  A1 leg listed; the 14 others (svc_misc, gfx_overlay, gfx_nvn_scene_clear/state, tex_edit, texdata, texgpu (ASTC off), play_config/engine/
  pad/pad_live/ui, launcher_bindings_edit, launcher_tweaks) are upstream's known failures.
- xc1de: `xc1de_fx_arena_rules` **passes** (built in build\rt). `py -3 -m unittest discover -s tools/tests`: **OK** (11 tests, 1 skip: pinned
  headers absent). origin/main's game-data guard: **clean** (1804 files). Launcher (`RUSTUP_TOOLCHAIN=1.100.1`, npm ci, tauri build
  --no-bundle): **builds** (2 min 9 s); `node --check` of settings.js / en.js ok.
- agent-run (-Build next\build\rt, muted, the install's exe; sandbox `F:\Games\XB\work\sandbox\next\runs\`):
  - smoke 60 s, fps 60: **PASS** `20261213-040816` (2230 frames, 0 errors, 259 warnings; 60.0 fps, 1% low 57.8).
  - smoke 60 s, fps 120: **PASS** `20261213-040918` (2253 frames, 0 errors, 259 warnings); log: frame rate recognised, target 120, game step
    8.333 ms, load guard wrapped, ui lerp on, fx arena 4 of 4 blocks, film slot armed, launch switches + present_ahead (C1), DirectInput off.
  - 0026 (`event_theater_0026.tt`, 420 s, draw/lod/grass 4, shadow_scale 4), fps 120: **PASS** `20261213-041043` (21507 frames, 0 errors, 262
    warnings; X replaced at 64 s and 69 s, each on a pool block; grass x4 on ma0000 and ma1401). fps 60: **PASS** `20261213-041716` (21509
    frames, 0 errors, 262 warnings; the same events).
  - 0027 (`-Save film-0027 film_0027.tt`, 450 s, DebugMode, `nvn.film_slot_trace=1`) + `film_slots.py`: fps 120 **PASS** `20261213-042348`
    (20295 frames, 0 errors; 1765 presents, 0 steps back, 0 unmatched inside a film, films end on #730 / #882 with 0 steps back, as the 0027
    reference: the game never copies its last pictures); fps 60 **PASS** `20261213-043001` (20288 frames, 0 errors; 1765 presents, 0 steps
    back, ends #730 / #882; 1 "GPU != CPU at replay", as in the E1 leg's 60 fps run).
- Not run: the dev panel interactively (no scripted F3 / F6 check; the strip builds and debug mode logs its keys), a mod with its own
  lib_nx.ini on next (E6/E8 legs ran it), a 120 Hz display.
**PR texts**: `docs/plans/upstream-pr-texts.md` (this branch). **New issue 0029**: the three probes not carried.
**Next**: the user installs from `next` and verifies (issue 0028 Verify steps); then `dev` -> tag `dev-pre-0028`, `next` becomes `dev`
(main session). The PR branches are unchanged; nothing pushed.
