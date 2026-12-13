# Testing: tiers, and how "correct" is decided

A change is judged by the cheapest tier that can catch what it could break. Every fix brings a regression check that
failed before it ([ISSUES.md](ISSUES.md), definition of done 2).

| Tier | What | Decides | When | Status |
|---|---|---|---|---|
| 0 Static | build (`tools/dev/build-dll.ps1`), `tools/ci/check.ps1` | it compiles; conventions hold | every commit | ready |
| 1 Unit | runtime `nxrt_tests` / `nxrt_gfx_tests` (`RT/README.md`), launcher `cargo test` | logic | every commit touching it | `nxrt_gfx_tests` crashes at start on this machine: issue 0015 |
| 2 Boot smoke | `tools/dev/agent-run.ps1 -Seconds 60` | starts, presents frames, no crash/freeze/fatal report; error lines and missing shaders compared with a dev baseline | every branch before review | ready |
| 3 Scenario regression | testtools scripts in `tests/tt/` from save fixtures; `@shot`, log and frame-time assertions; images compared with **golden images from a known-good build** | "unchanged since the last good build" | behaviour-changing branches; a suite run before merging into dev | issue 0007 |
| 4a Film oracle | the game's pre-rendered films decoded by ffmpeg from the game files, compared frame by frame with what the runtime presents | "plays like the source" | media changes | issue 0008 |
| 4b Reference review | our frames beside existing Switch 2 recordings (cutscenes) | **not a gate**: helps the user spot what to file | graphics polish, on demand | issue 0009 |
| 5 Human | the issue's Verify steps, in the dev panel's verify queue | everything else: feel, look | every issue before resolved | issue 0006 |

## Tier 2: the smoke run

`agent-run.ps1` runs this branch's DLL from a sandbox (`F:\Games\XB\work\sandbox\<topic>\`) against the install's game
data, stops it after `-Seconds`, and prints a verdict:
- **FAIL**: a crash / freeze / fatal / device-lost report; no presented frames; the game exited early; a testtools
  verdict other than pass.
- **PASS** otherwise, with frames, the last hitch summary (mean fps, 1% low), error and warning counts, the most
  frequent error lines and the number of missing-shader dumps. Errors are reported, not judged: compare with a run of
  dev (`summary.json` in each run folder).

`-Set sec.key=v` (environment overrides), `-Shots 600,1200` (frames to save), `-DebugMode`, `-Save <fixture>`
(a copy of `F:\Games\XB\work\fixtures\<fixture>\save`), `-Script x.tt` (testtools; `frame_source=tick`).

## Tier 3: scenario regression (issue 0007)

What exists (read in code, 2026-12-11):
- **testtools works for xc1de** (`tt::init` in `RT/src/core/runtime.cpp`, any game): scripted pad/keyboard input
  (`RT/include/nxrt/tt_script.h`), input record/replay (`# nxin 1` files), a virtual clock with a seeded RNG
  (`[test] deterministic`, `clock_step_ticks`), `@shot`, `@hash` of memory regions, `@pass`/`@fail`, a verdict in
  `result.json` (0 pass, 1 fail, 2 error, 4 crash, 5 freeze, 124 timeout). xc1de must use `[test] frame_source = tick`:
  it has no probe table, so the frame-hook source and the `@area`/`@warp`/`@assert` probes (mpr only) do not work.
- **Missing**: a golden store and an image comparison; xc1de probes (scripts can only wait fixed frame counts);
  determinism is unproven (two identical `XC1DE_PRESS` runs ended thousands of draws apart).

Plan: a determinism spike first (one script x3: how far do frame hashes and images drift?), then a small probe table for
xc1de (real-time cutscene flag `main+0xedf1a0`, film playing `nxrt::media::is_movie_playing()`, last map chunk), then
`tools/test/compare.py` (SSIM with masks for the HUD and other changing regions) and `F:\Games\XB\work\golden\<scenario>\`
blessed by the user. First scenarios: boot to title; load a save at 120 fps (the load guard); walk a field area.
The strictness follows the spike's result: exact hashes, a perceptual tolerance, or log and frame-time assertions only.

Save fixtures are user data: `F:\Games\XB\work\fixtures\<name>\save\`, copied into the sandbox, never into the real
save folder, never committed.

## Tier 4a: films (issue 0008)

Pre-rendered films have an exact oracle that needs no footage: decode the same file from the game data with ffmpeg and
compare it frame by frame with what the runtime presents (no frame fingerprint exists yet: `NXRT_FILM_HASH` set a flag nothing read, removed in issue 0002); audio
sync the same way. Cheap, deterministic, a real pass/fail.

## Tier 4b: reference review against Switch 2 footage (issue 0009)

There is no capture card: the only references are existing recordings (cutscene compilations), compressed, edited and
at unknown settings. So this tier **never decides correctness**; it ranks candidates for a human to look at.
- Ours: during a real-time cutscene the runtime saves every Nth presented frame with its time since the cutscene
  started, under a console-reference preset (console resolution, LOD, shadows, cutscene fps), so no screen capture noise.
- Theirs: recordings the user keeps locally, never committed.
- Alignment by the sequence of shot cuts (scene-change detection on both), then frames inside each shot; both resized
  to 640x360 with letterbox cropped.
- Two scores kept apart: structure (SSIM / edges on normalised luma) and colour (histogram and mean, loose), so a tone
  or gamma error is not normalised away.
- Output: an HTML page of side-by-side frame pairs, worst first, each with a "file issue" link. Good at missing shaders or
  effects, black/magenta output, garbled textures, tone mapping, missing geometry, UI layout. Particles, cloth and
  compression make anything finer noise.

## Objective checks for what already exists

- 90/120 fps: present timestamps against the target (hitch summary: mean fps, 1% low).
- UI interpolation: `tools/dev/uicap/uicap.py cadence` on a clip (share of 30 Hz steps with `ui_lerp` on vs off).
- Load guard: a scripted save load at 120 fps without a crash (tier 3 scenario).
