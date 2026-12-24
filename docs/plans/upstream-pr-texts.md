# Upstream PR texts (draft, local)

Drafts for the pull requests and the one issue we offer upstream (`origin` = weile10000/xc1de-ns2-recomp, release 0.0.3 at
f814202). Written in the terms of upstream's `CONTRIBUTING.md` (one change per PR, one atomic commit with one short English line,
no game data, a `MODIFICATIONS.md` row per change under `third_party/fefw-recomp/`, a test when it can run without the game,
hardware + measured numbers + what was not tested). Upstream has no PR template; the issue uses `enhancement.yml`'s fields.
Source of every number: `docs/plans/upstream-realign.md` Status (legs 1-5, leg M and its follow-up). Branch hashes as of
2026-12-13 (leg 6). Nothing here is pushed; the user posts.

## Before pushing (the user decides)

- **Co-author trailers are mixed.** Every pr/* commit is authored by the project account and ends with a `Co-Authored-By`
  trailer, but the model differs: `Claude Sonnet 5.5` on `pr/film-slot-mono` (E1), `pr/film-slot-fix`, `pr/xc1de-120fps` (E2),
  `pr/xc1de-ui-lerp` (E4); `Claude Opus 5.5` on all others. Decision 1 named Opus. Keep as made (each names the model that wrote
  it) or amend the four to one trailer (`git commit --amend` on a branch no agent has checked out; E4 then rebases onto E2).
- Push to `mine` only (Decision 1), never to `origin`.
- Hardware line for every PR (Decision 8): Ryzen 9 7900X3D, NVIDIA GeForce RTX 4090, GeForce Game Ready driver 610.88, Windows 11;
  upscaler as stated per PR. Not tested anywhere: AMD and Intel GPUs, other drivers, other CPUs, a Steam Deck / Linux.
- AI-assisted note (Decision 1), the same closing paragraph in every PR description:
  > This change was written with an AI coding assistant (Claude) and reviewed and tested by me on the hardware above. The
  > commit carries a `Co-Authored-By` trailer for it.

## Order

1. A1, A2, A3 (A3 needs A1 in the tree for its two test groups to run), A4, A5, A7, B2, C1, D2, D3, E1 (`pr/film-slot-r2`).
   All are on origin/main and independent of each other (D2 and D3 meet only in `nvn_replay.cpp` and `MODIFICATIONS.md`, which
   merge); MODIFICATIONS.md rows conflict textually between any two (top of the table): rebase each after the previous merge.
2. The issue "Removing the XC2-era code and splitting xc1de_boot.cpp" (below), then, only after upstream answers:
   C2, C3, then E2, E4, E5, E6, E7, E8, E9 (E5-E7 are runtime-only and could go earlier; they are listed here because E8 is
   their only user in this repo).

---

## A1 - Runtime: build the freeze-report registry on first use
Branch `pr/freeze-report-registry` 8cce557 (base origin/main).

`diag_add_report()` kept its registry in a namespace-scope mutex and vector, but `nvn_prewarm.cpp` and `nvn_replay.cpp` register
their reports from static initialisers, which can run before `watchdog.cpp`'s statics are constructed (static initialisation order
across translation units). The registry is now a function-local static, built on first use. Effect: `nxrt_gfx_tests.exe` no longer
crashes before `main`, so the 47 gfx test groups in `tools/ci/ctest_known_failures.txt` run.

- Tests: runtime ctest minus known failures, origin/main 77/124 pass (47 gfx SegFaults) -> with this change **124/124**; the
  known-failure run itself also passes on this PC (a GPU is present). No game needed.
- MODIFICATIONS.md row included.
- Not tested: a machine without a Vulkan GPU (the gfx groups may then still fail for that reason).

## A2 - Runtime: a fault on a second thread waits for the first crash report
Branch `pr/crash-second-thread` 3d6bdb4 (base origin/main).

The crash handler remembers which thread's crash it is reporting. A fault of that same thread inside the handler still ends at once
("second exception"); a fault of another thread waits for the first report instead of starting a second one over it. A fault on the
stack-overflow worker while it writes the report for the overflowing thread counts as the handler faulting in itself (ends at once
instead of waiting out the 20 s wait).

- Tests: `test_crash` gains `child_fault_in_the_overflow_report_ends_at_once` (a child process overflows its stack with an
  `on_report` hook that faults; passes if the child exits with the crash code in < 10 s). Without the crash.cpp change 13/14, with
  it 14/14. ctest minus known failures otherwise as origin/main.
- MODIFICATIONS.md row included.
- Not tested: a real double crash in a game session (the test is the reproduction).

## A3 - Runtime tests: NVN2 minor version and texel layout follow the test game
Branch `pr/nvn2-test-expectations` 1eb2e44 (base origin/main).

`gfx_nvn_device` and `gfx_nvn_scene_texture` expected NVN 1 values; the test game is NVN2 (Switch 2). The expectations now follow
the test game, and both groups leave `ctest_known_failures.txt`.

- Tests: without A1 the two groups cannot run at all (the gfx test exe crashes before main: 77/126 on the branch alone), so
  **merge A1 first**; with A1 they run (our integration branch: see its ctest line in the realign plan).
- Cause: the minor version is the game's driver (`game::Info nvn_api_minor`; the test build's game has 231.40, not 231.30), and the
  scene-texture tests tiled in Tegra X1 GOB order while the runtime stores a Switch 2 game's textures in its own layout.
- MODIFICATIONS.md row included.

## A4 - Runtime: call imported lifted functions directly from host_import
Branch `pr/host-import-direct` 0e2989d (base origin/main).

`host_import` resolved an imported lifted function by name on every call. It now keeps a direct pointer per import slot, refreshed
when the function registry changes (registrations bump a counter the fast path checks), and falls back to the named path otherwise.

- Measured (XC1 DE NS2, Colony 9 at night, 30 s standing + 30 s walking, 3 runs, 120 fps cap 116): mean fps **92 / 90 -> 114 / 114**,
  1% low 61 / 59 -> 72 / 72; sampler at 500 Hz: busy kilocycle samples per presented frame on `main` 3.75 -> 2.93, all threads
  13.2 -> 8.6. At upstream's 60 fps: no visible difference (60.0 mean, 1% low ~50 either way: frame pacing, not CPU).
- Tests: `nxmodule.host_import_fast_path_follows_registrations` (no game).
- MODIFICATIONS.md row included. Upscaler during the measurement: DLSS (the install's setting).
- Not tested: other games on the runtime.

## A5 - Sampler: [prof] sample_window_s labels samples with their time window
Branch `pr/sampler-window` b55b53a (base origin/main).

New `[prof] sample_window_s` (default 0 = off): each sample's label carries the index of its time window, so one profile run can be
cut into phases (loading, standing, walking) afterwards. Key row in `config/keys.tsv` and `CONFIG.md`.

- Tests: none (a label-format test would need the label logic pulled out of `sampler.cpp`); used for the A4 and B2 numbers.
- MODIFICATIONS.md row included.

## A7 - Input: [input] directinput = false keeps SDL's DirectInput rescans off the main thread
Branch `pr/input-directinput` 1da11f3 (base origin/main).

New `[input] directinput` (default `true` = unchanged). `false` sets SDL's DirectInput hint off, so a controller connect no longer
triggers DirectInput device rescans on the main thread.

- Measured (sampler): a DualSense Edge connecting mid-game cost 4-5 frames of 80-170 ms over 4 s, with `SDL_DINPUT_JoystickDetect`
  at 329 ms of the main thread's samples in that window. HIDAPI and XInput pads keep working with `false`.
- Tests: none possible without hardware.
- Not tested: pads that only DirectInput sees (they disappear with `false`; that is why the default stays `true`).

## B2 - Build: compile the lift with fefw-recomp's helper headers
Branch `pr/fefw-helper-headers` be2f1be (base origin/main).

The lifted game code is compiled against `third_party/fefw-recomp/recomp/include` (vectorised NEON helpers, fused FMA forms, an
FRSQRTE table) instead of the pinned nxrecomp headers. The setup's object cache key includes a hash of the helper headers
(`helper_headers_hash`), so changing them rebuilds; `build.ps1` / `build-release.ps1` do the same with a stamp per module.

- Measured (same scene and hardware as A4, `-O1 x86_64+cx16+fma` as upstream's setup, 3 runs each, 120 fps cap 116):
  pinned 0.0.3 headers 84.1 / 87.8 fps, 1% low 67.9 / 67.2 -> fefw headers **115.9 / 115.9**, 1% low 97.8 / 94.8. At 60 fps both
  hold 60.0 (1% low 55); busy samples per frame -20 % (all threads 16.76 -> 13.39, guest thread 1.58 -> 1.32). Earlier
  micro-benchmark: the pose blend main+0x19e20 5.3 -> 0.74 us a bone, the same output on 3000 random poses.
- Tests: `tools/tests/test_setup_helper_headers.py` (the PowerShell and Python hashes agree) and the bit-exact helper check
  `test_helper_headers.py` + `neon_helpers_check.cpp` (every op on random and special lanes, NaN / inf / denormal / signed zero, vs
  the headers' own element code, with and without FMA3; the FRSQRTE table over all 384 inputs; skips without a C++ compiler).
  With `NXRECOMP_INCLUDE` = the 0.0.3 headers the pinned and fefw digests are equal. `python -m unittest discover -s tools/tests`: OK.
- Not tested: CPUs without FMA3 (the compat set), a full `build-release.ps1` from scratch with pwsh 7.

## C1 - XC1 DE: apply the [nvn] launch defaults on every build of main
Branch `pr/nvn-launch-defaults` 1054cb4 (base origin/main).

`xc1de_boot.cpp` applied the `[nvn]` launch defaults (present_ahead, early_fragment_tests, ...) only inside a block that runs for
one build of `main`, so the 2.0.0 build ran without them. The call moves to right after `nxrt::init`, before the window, the device
and the shader prepare (some keys are read once into function statics there).

- Measured (as A4, 120 fps cap 116, 3 runs): without the call and the five keys unset 101 / 100 fps, 1% low 63 / 56 -> with it
  **114 / 114**, 1% low 72 / 72. At 60 fps: no visible difference. The log now has `xc1de: launch switches` and
  `present_ahead = auto (...)` on the 2.0.0 build.
- Tests: none without the game; smoke at 60 fps PASS (2188 frames, 0 errors).

## D2 - Runtime: read the remaining environment switches through config keys
Branch `pr/env-switches-config` 0d432ca (base origin/main).

The runtime's remaining raw `getenv("NXRT_...")` reads (log, fiber_hle, runtime, temporal_ffx, api_dlss, nvn_gpu_pool, nvn_pipeline,
nvn_replay, overlay, play, loader, media, hid) go through `config_get_*`, so each is also an ini key, shows in the log's config dump
and keeps working as `NXRT_<SECTION>_<KEY>`. Rows in `keys.tsv` / `CONFIG.md`.

- Tests: `test_log_config` extended; ctest minus known failures as origin/main. Smoke at 60 fps PASS.
- Not tested: each switch's own effect in game (they are diagnostics; names unchanged).

## D3 - Runtime: config generation counter and ConfigValue for live keys
Branch `pr/config-live-values` 1fa0751 (base origin/main).

`config_generation()` moves after every change of the in-memory config; `ConfigValue<T>` / `DebugFlag` cache a key and read it again
only when the generation moved (one atomic load per use), so a key changed with `config_set` applies without a restart. Eight
runtime readers that cached in function statics use it.

- Tests: new `test_config_live` (no game). Smoke at 60 fps PASS.

## E1 - XC1 DE NS2: the film draws the newest completed slot of its picture ring
**Posted 2026-12-24 as upstream PR #32** (closing lines as in #18; it also says which game executable was measured). Branch `pr/film-slot-r2` b479c0d, one commit on origin/main 2de47f0 (0.0.4). Replaces `pr/film-slot-mono`; that one's old
base went upstream as #18. Title: the commit's line. Body:

> Should fix #27: pre-rendered films jitter (the picture jumps back and forth).
>
> **Cause.** The game keeps the film's pictures in a ring of buffers and draws the buffer it will copy the next picture into. That copy comes late in its
> 30 Hz tick. At 30 fps there is one frame per tick and it shows the picture just copied. At 60 fps one frame of two is drawn before the copy and shows
> what the buffer held three ticks earlier, so the pictures come out as 7, 10, 8, 11, 9, 12, 10, 13 ...
>
> **Change.** The film's draw and the game's copy are wrapped, and the draw uses the newest buffer the game has finished filling. The buffer is swapped
> through a small per-thread remap of storage-buffer binds in the runtime (`nvn::set_storage_bind_remap`). `[xc1de] film_slot_fix` (default on) turns it
> off. Nothing changes at 30 fps. No new hook sites, so players do not have to run Set up again.
>
> **Measured** on 0.0.4 at 60 fps, reading back the picture the GPU used in every frame (the probe is not in this PR), chapter 1 film, 3840x2160, DLSS:
>
> | | frames | jumps back |
> |---|---|---|
> | `film_slot_fix = 0` | 1766 | 810 |
> | `film_slot_fix = 1` | 1766 | 0 |
>
> **Tests.** New `tools/tests/test_film_slot_pick.py` compiles the function that picks the buffer and fails with the game's own choice; the Python tests
> and `check_no_game_data.py` pass.
>
> **Not tested:** the chapter 17 scene from the report (I have no save there), AMD and Intel GPUs, any hardware other than Ryzen 9 7900X3D / RTX 4090 /
> driver 610.88 / Windows 11.
>
> This change was written with an AI coding assistant (Claude), which also ran the tests above on my machine.

- Runs: fix off `pr-film\runs\20261223-123157` (FAIL as expected), fix on `pr-film\runs\20261223-123751` (PASS); headless, fixture film-0027,
  `tests/tt/film_0027.tt`, DLL = the branch + the probe of 1381848 (throwaway worktree `pr-film-probe`), on our installed game exe.

---

## Issue (to post before C2 / C3): Removing the XC2-era code and splitting xc1de_boot.cpp

Template: enhancement. **Area**: xc1de boot code.

**The problem.** `xc1de/src/xc1de_boot.cpp` is ~4000 lines. About 3400 of them are XC2-port features and hooks that never arm on
XC1 DE NS2 (navigation, party, prompts, voice, the `XC1DE_ARM_XC1DE_MAIN_SITES` sites, `xc1de_noop_features.cpp`); a comment says
they stay to keep the diff against the XC2 port readable. Every XC1 DE feature we want to offer (90/120 fps with a load guard, UI
interpolation, graphics options, map draw distance) adds a few hundred lines to the same file.

**What you propose.** Two PRs, before the features: (1) delete the unarmed XC2-era code and dead hooks (git history keeps it);
(2) split what remains into `boot.cpp` and one module per feature under `xc1de/src/features/` (input, debug_keys, shader_prepare,
then one per feature PR), a pure move. Both are ready (`pr/xc1de-remove-xc2-code`, `pr/xc1de-split-boot`), build, and pass a
60 fps smoke (2238 / 2218 frames, 0 errors).

**Alternatives.** Keep the monolith: then each feature PR is cut against `xc1de_boot.cpp` instead (we will do that if you prefer).

**Question.** Would you take (1) and/or (2)? If you keep the XC2 code for the diff, would (2) alone be welcome?

---

## After upstream answers on C2 / C3

**Rebuild before posting: `pr/xc1de-graphics-options` (E8)** and `pr/romfs-generated-layer`. As prepared, no saved option survives a restart (the game reads
`lib_nx.ini` from the Switch 2 add-on), reflections cannot be turned off, and two options do nothing. Fixed on dev by issue 0115: take `add_aoc_overlay`, the
reflections hook (a new hook site: players run Set up once) and the shorter option list from there.

These are built on C3 (`pr/xc1de-split-boot` 148f8fb) locally; if upstream declines C2/C3 they are re-cut against `xc1de_boot.cpp`.

### C2 - XC1 DE: remove the unarmed XC2-era features and dead hooks
`pr/xc1de-remove-xc2-code` b96ba46 (base C1). 13 files, -3426 lines. Tests: build, smoke at 60 fps PASS (2238 frames, 0 errors).

### C3 - XC1 DE: split xc1de_boot.cpp into boot.cpp and feature modules
`pr/xc1de-split-boot` 148f8fb (base C2). Pure move. Tests: build, smoke at 60 fps PASS (2218 frames, 0 errors).
Note for the feature PRs: `tools/build/build-boot.ps1` lists the boot sources; E1, E2, E4, E8 and E9 must add their module there
(our integration branch had to; the PR branches still list only C3's four).

### E2 - XC1 DE NS2: 90 and 120 fps gameplay with a load guard
`pr/xc1de-120fps` 88bf2eb (base C3). `features/framerate.{cpp,h}`: `[xc1de] fps` above 60 sets the limiter, the nominal rate and the
emulated vsync, caps pre-rendered films (`cutscene_fps`), and arms a load guard (the area loader frees a buffer a tick before an
update reads it above 60 fps: the guard wraps the loader object's init/update/destructors and skips updates of a released object;
the unmap epoch is bumped before and after the SVC). Launcher: film rate select and an fps hint. Stays opt-in (default unchanged).
- Measured: save load + 230 s at 120 fps PASS (19297 frames, 0 errors; the guard released the live buffer once, no crash). At 120 fps
  Colony 9: 114-116 fps on this PC (A4, B2, C1 in).
- Not tested: 90 fps beyond a smoke, displays above 120 Hz, every area transition; frame pacing on a 60 Hz display (presents capped).

### E4 - XC1 DE NS2: interpolate UI draws between the 30 Hz ticks above 60 fps
`pr/xc1de-ui-lerp` fdec7b8 (base E2). Above 60 fps the UI's fades and slides (stepped at 30 Hz) are drawn interpolated between the last
two steps; `[xc1de] ui_lerp` (on), `ui_lerp_snap`; launcher toggle "Smooth menu animations". Pure state logic in
`features/ui_lerp_state.h`, test `tools/tests/test_ui_lerp_state.py`.
- Measured: smoke through the menus at 120 fps PASS (5842 frames, 0 errors). Visual comparison only by footage (A/B).
- Not tested: every menu; known gap: some UI elements still step (they are not drawn through the wrapped functions).

### E5 - Runtime: [gfx] shadow_scale for square power-of-two depth targets
`pr/gfx-shadow-scale` f78e15f (base origin/main). Shadow maps (square power-of-two depth targets) render at 2x / 4x their size,
applied live; lowering for storage-image use is forced and sticks. Test: `gfx_nvn_texgpu` `shadow_scale_targets`,
`shadow_map_state_rules`, `render_scale_with_shadow_scale_and_ladder_lock` (no game; 124/124 with A1). Game: `shadow_scale=2` 60 s PASS,
47 remakes in all, none per frame. Not measured: GPU cost per factor.

### E6 - Runtime: a generated romfs layer for a game's ini overrides
`pr/romfs-generated-layer` 4a7a263 (base origin/main). `fsapi::add_romfs_overlay`: a directory laid over the RomFS (and over a mod's
own file), UTF-8 paths. Test: `svc_fs_romfs` 15/15. Game: smoke PASS; a mod with its own `lib_nx.ini` keeps its file under ours.

### E7 - Play: a game lists its own options on the F1 Graphics tab
`pr/play-game-options` 56d3a86 (base origin/main). `GamePlay::graphics_options`: rows on F1's Graphics tab saved to nxrt.ini;
only rows the player touched are written (a stored value no row offers survives). Test: `play_game_options` (no game).

### E8 - XC1 DE NS2: graphics options beyond the console, applied live
`pr/xc1de-graphics-options` 5900381 (base C3 + E5, E6, E7). `features/gfx_ns2.cpp`: lib_nx.ini switches (AO, SSR, bloom, god rays,
post AA, transparency resolution, cloud shadows, dynamic resolution, lens flare, free `lib_nx` keys) through E6's layer; F1 rows
applied live for the post effects; launcher section. Game: 60 s with five options set PASS (lib_nx.ini rewritten, 0 errors).
Not tested: each option's look against the console in every area.

### E9 - XC1 DE NS2: draw, LOD and grass distance from the map data
`pr/xc1de-map-distances` 0a6bb99 (base E8). `[xc1de] draw_distance`, `lod_distance`, `grass_distance` scale the map's own prop LOD and
grass distances as each area loads (entry hooks on the chunk decompressors: **needs a re-lift**, `xc1de/sites/sites-main.txt`), and
the effect renderer's per-frame arena is enlarged from a fixed pool (`[xc1de] fx_arena_kb`), since raised grass overflows the game's
128 KiB. Test: `xc1de_fx_arena_rules` (no game). Game: Event Theater at max multipliers 420 s with `fx_arena_kb=0` FAIL (crash at
189 s, the overflow), default PASS (21491 frames, 0 errors); 600 s longer run and the save path PASS.
Not tested: the pool-exhausted fallback in a game run (unit test only); GPU cost per multiplier.

### Not offered
B1 (`pr/setup-o2-native`: -O2 / native CPU measured nothing over upstream's `-O1 x86_64+cx16+fma`), E3 (frame generation forced off:
held until upstream answers on C2), D1 debug mode, D4 keys.tsv generator, F1 dev panel and the probes (carried).

---

## F1 - Runtime: read uniform blocks from the pool at GPU time when mirror_capture is off (upstream #13)
Branch `pr/snapshot-uniform-slack` 84857bb (base origin/main d566fdf; worktree `.claude/worktrees/pr-snap-uniforms`). Port of
dev 16d31b8 (issue 0073 part A) without the probes (`trace_vb_clobber`, `snap_paths`) and without the leftover
`VK_BUFFER_USAGE_TRANSFER_DST_BIT` of the removed snap_paths bit 16 experiment. 6 files, +66 / -15 plus the new header and test.
**Posted 2026-12-17: PR #22, comment on #13 (issuecomment-7828234861); branch pushed to `mine`.** No before/after on upstream's own code: main did not reproduce in 5 sandbox runs on 2026-12-17 (issue 0073 log);
the PR text says so. The reporter's log shows `mirror_capture: off`, 60 fps, 4K HDR10, DLSS.

### PR description (draft)

Fixes #13 for `[nvn] mirror_capture` off, which `auto` picks when the copies' budget is under 1536 MiB (the log attached to #13
shows `nvn.pool: mirror_capture: off`).

**Cause.** With the capture off, `resolve_read` serves CPU-written data from a copy of the pool's host bytes made while the
submission is recorded (`[nvn] mirror_cpu_snapshot`). Uniform blocks are bound with 64 B of slack past their declared size
(`kBlockSlack` in `build_set`), and the vertex shader of the hair in the reported cutscenes reads into those 64 B, which belong to
the next allocation in the game's uniform ring. The game writes that allocation after the submission was recorded, so the snapshot
holds the previous frame's bytes there while the pool holds the new ones: the hair is skinned with stale data and stretches across
the screen.

**Change.**
1. `resolve_read` no longer snapshots uniform reads; a uniform block is read from the pool at GPU time, declared bytes and slack
   alike. On my fork a probe compared each snapshot with the pool over 761,567 uniform reads in the Event Theater close-up and
   287,928 in Colony 9: none had declared bytes the CPU changed while its submission was in flight (`acquire_wait` is on in this
   mode), so the uniform snapshot protected nothing that was measured.
2. No vertex / index snapshot over pages with a GPU write still in flight (`nvn_snap_rules.h`, `snapshot_servable`): besides
   storage writes, the compute shadows' copies into the pool (`note_pool_gpu_copy`) and the copy-backs (`record_copies`) now stamp
   `gpu_wr`; pages held newer in the copy (`gpu_new`) are not snapshotted either.
3. A GPU write over pages this submission already served from a snapshot (`write_hits_snapshot`), a compute copy-back
   (`compute_out_guard`) and a writing compute dispatch (`shadows_after_dispatch`) make the next draw resolve its bindings again, so
   a binding made before the write does not keep pointing at the old bytes.

The uniform branch of the snapshot block cache (`kSnapBlockUbo`, `g_snap_ubo_blk`) is now unreachable. I left it in to keep the diff
small and can remove it here or in a follow-up. Nothing changes with `mirror_capture` on.

**Tests.** `tests/gfx/test_nvn_snap_rules.cpp` plays the rules through a model of one snapshot block (CPU writes, a storage write
in the same submission, later draws) and checks that each draw reads the bytes the GPU would. Note: `nxrt_gfx_tests` crashes at
start on main (static initialisation order of the freeze-report registry in `watchdog.cpp`). With that fixed locally,
`gfx_nvn_snap_rules`, `gfx_nvn_bind_plan`, `gfx_nvn_cmd_state` and `gfx_nvn_pool_import` pass.

**Measured** (Ryzen 9 7900X3D, GeForce RTX 4090, driver 610.88, Windows 11; Event Theater, a scripted run through Dunban's close-up
with `mirror_capture = 0`, a screenshot every 10 frames):
- On my fork (same code path): before, 12 of 15 close-up shots broken; after, no large spikes in two runs (small shards stayed in some shots until the separate barrier fix). Frame rate unchanged (a
  scripted camera turn in Colony 9: 99.3 / 99.3 fps mean, 1% low 75.5 / 75.2). Played: clean in the Event Theater.
- This branch (main + this commit): builds; a 300 s scripted run passes with no errors, the close-up is clean, the log shows
  `ubo_blocks 0`, same frame rate as main.
- On main I could not reproduce it on this machine: 5 runs of the same script with the capture off (one of them with
  `barrier_keeps_pass = 1`) were clean, at ~55 fps. My fork's old behaviour is clean here too since a separate barrier fix went
  in, so the "before" above (measured before that fix) may have needed both. The report itself (RTX 5080, 60 fps, HDR10, DLSS,
  the barrier option at its default) shows it on main. The change rests on the mechanism (the shader reads 64 B past its block,
  and a record-time snapshot holds older bytes there than the pool at GPU time) and on the unit test.

Not tested: AMD and Intel GPUs, other drivers, a Steam Deck / Linux, HDR on (my runs were SDR).

Related, only if `[nvn] barrier_keeps_pass` is turned on (default off here): it drops in-pass barriers and can miss a
write-after-read on the bone palette, a second form of these spikes with the capture on. My fork pays the dropped barrier before
the next writing draw; I can offer that separately.

This change was written with an AI coding assistant (Claude), which also ran the scripted tests above on my machine; I checked
the Event Theater in play on my fork. The commit carries a `Co-Authored-By` trailer for it.

### Comment on #13 (draft)

I think I have found the cause, working on my fork, though I could not reproduce it on current main on my machine (RTX 4090), so a test on your setup would help.

Your log shows `nvn.pool: mirror_capture: off`, the mode used when the pool copies' budget is under 1536 MiB. In that mode the runtime binds uniform blocks from a copy of the CPU's bytes taken when the frame is recorded. The hair's vertex shader reads 64 bytes past its block, into data the game writes a little later, so the copy can be stale there and the hair vertices fly off. On my fork the large spikes in the Event Theater went away once uniform blocks were read from the pool when the GPU runs the draw; #22 does the same on main.

If you want to try something in the meantime: `mirror_cpu_snapshot = 0` under `[nvn]` in `nxrt.ini` was clean in one test on my fork. I have not measured its frame-rate cost, and that test predates another fix on my fork, so it may not be enough on its own.

## C1 review answer on PR #18 (posted 2026-12-18)
Branch `pr/nvn-launch-defaults-r2` fee1cf7 (on aa2d1d3; pushed to mine 2026-12-18, comment 7853653678). Tested on main d23ee0c + the two commits, the install's exe, the five
`[nvn]` keys dropped from the sandbox ini (= an upstream install), DLSS preset `default`; runs under `F:\Games\XB\work\sandbox\dev\runs`
20261218-1105..1208 (shots deleted after the scan).

### Comment (as posted)

Thanks for testing, and for the numbers. I've pushed fee1cf7 with all three points:

**1. `present_ahead` is back to `auto`** (1 while mirror_capture is on). The lead was not what drew the black lines: it was the DLSS switch that #19 fixes, happening at boot. With the lead on, DLSS switched to Performance mode about 9 s after boot on a 1080p frame (`DLSS: mode Performance, 1920x1080 -> 3840x2160 ..., model preset default`), and that model draws these lines on the native-size frames that follow. On current main the same switch picks model K and the lines are gone. Title screen, 4K HDR, DLSS preset `default`, a screenshot every 4 frames, checked for evenly spaced black rows:

| build | `present_ahead` | frames with lines |
|---|---|---|
| this PR as first submitted (d566fdf base, without #19) | 1 | 1 of 30 (black every 64th row) |
| this PR on main d23ee0c (with #19) | 1 | 0 of 32, 0 of 32 |
| this PR on main d23ee0c | 0 | 0 of 32 |
| fee1cf7 on main d23ee0c (`auto`, resolves to 1) | auto | 0 of 32 |

On my side (RTX 4090, driver 610.88) the frame rate does not separate the two, because everything runs at the 60 fps cap. Event Theater > Seizing the Future, mean of the 10 s windows from 110 s to 250 s, three interleaved runs each: 58.4 / 57.6 / 58.5 fps with 0, 58.7 / 57.6 / 59.3 with 1 (those runs take a screenshot every 20 s, hence a little under 60). A Colony 9 camera turn: 60.0 for both. So your 4-5 fps decides it.

**2. Paths.** The launch-switch line now skips any value that looks like a path (a drive letter, `/` or `\`) besides the keys already listed. On my setup it was also printing `NXRT_LAUNCHER_DIR` and `NXRT_LOG`. With a dummy `NXRT_FFMPEG_DIR=C:\Users\someone\ffmpeg` set, none of the three is in the line any more.

**3. #13 with this PR.** I ran the Event Theater close-up on main d23ee0c + this PR: mirror_capture `auto` (on here: "the copies may take 6035 MiB"), present_ahead 1, barrier_keeps_pass at its default, a screenshot every 10 frames through Dunban's close-up (400 shots). No stretched hair or spikes in any of them. As with #22, I could not reproduce #13 on main on this machine with the capture off either, so this shows the capture-on path is clean here, not that it would have shown the bug on the reporter's card. With this PR their 5080 (16 GB) should get the capture on, so a run on their setup would settle it.

The tests above were run by an AI coding assistant (Claude) on my machine.
