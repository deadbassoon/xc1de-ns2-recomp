# Testing: tiers, and how "correct" is decided

A change is judged by the cheapest tier that can catch what it could break. Every fix brings a regression check that
failed before it ([ISSUES.md](ISSUES.md), definition of done 2).

| Tier | What | Decides | When | Status |
|---|---|---|---|---|
| 0 Static | build (`tools/dev/build-dll.ps1`), `tools/ci/check.ps1` | it compiles; conventions hold | every commit | ready |
| 1 Unit | runtime `nxrt_tests` / `nxrt_gfx_tests` (`RT/README.md`), launcher `cargo test`; runtime suite: `tools/ci/unit-tests.ps1` (or `check.ps1 -RunUnitTests`) runs ctest -j4 against `tools/ci/known-unit-failures.txt` | logic | every commit touching it | ready; 8 play/launcher groups are known failures (issue 0041) |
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
- **PASS** otherwise, with frames, the last hitch summary (mean fps, arrival 1% low) and the `presented:` line (1% low after the limiter, limiter headroom; `last_presented`), error and warning counts, the most
  frequent error lines and the number of missing-shader dumps. Errors are reported, not judged: compare with a run of
  dev (`summary.json` in each run folder).
- **Settings**: the sandbox's ini is `tests/ini/reference.ini` (the test machine's setup: 4K, DLSS, 120 fps, Japanese), not the user's, so runs and perf baselines stay comparable; `-UserIni` runs on the install's ini. Keys of the ini, `-Set`, `-SetIni` and `-Unset` must exist in `config/keys.tsv` (unknown: the run is refused; with `-UserIni` a warning). `summary.json` has `settings`: every key that differs from its built-in default with its source (ini / -Set / launch.env / agent-run) and `ini` (reference / user). A report quotes `settings`.

`-Set sec.key=v` (environment: wins over the ini and over a change made during the run), `-SetIni sec.key=v` (a saved setting: a change during the run replaces it), `-Window` (a real window; without it a run has none since issue 0116, except with `-Windowed`, `-Hdr` or a script that has a `# needs: window` line, as the perf and overlay scripts do; the run prints which; its output has the size the window would have), `-Shots 600,1200` (frames to save), `-DebugMode`, `-Save <fixture>`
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

## Game-run budget and performance runs (the user, 2026-12-13)

Game runs are the slow, serial part (one machine-wide, minutes each). Spend them only where they answer something:
- **Performance: one run per variant.** Runs of the same build at the 120 fps cap differ by about 1-2 fps (issue 0028, leg M).
  Repeat a variant only when its difference to the other side is inside that noise; 5+ fps, or a clearly different hitch count,
  needs no repeat. Measure only when a decision or a PR text needs the number.
- **Standard script: `tests/tt/perf_rotate.tt`** (load a fixture, one warm-up turn, two measured turns of the camera in place).
  Turning loads the view every frame, so it shows lows that standing or walking hides, and it repeats where walking drifts.
  Report the warm-up turn apart (first-use stutter) from the measured turns (steady state). A route walked from a waypoint is
  added when a question needs it (streaming, traversal), not by default.
- **Check the place before the numbers:** the run's log has the expected area load and the `loaded` shot shows the scene;
  for a 120 fps question the run presents ~116/s (a display at 60 Hz caps presents at 60/s: say so, and judge by frame time).
- **Reuse:** a run of the same DLL (same build-info commit and clean tree) and exe is not repeated; a baseline (origin/main,
  dev) is measured once per question and reused across legs.
- **Regression checks:** the run without the fix is done once, when the check is added; later rounds rerun only the fixed side.
- **Short:** 1-3 minutes a run; long runs are for soak questions only.
- DLSS and other upscalers only run in the sandbox if agent-run links them in (issue 0031); otherwise say the run had none.

- **Where the window goes (issue 0127):** on a temporary virtual display beside the real ones, never on the user's screens, and without the keyboard focus
  (`tools/test/virtual_display.py`, through the SudoVDA driver that Apollo installs; `-Desktop` for a real screen; `-Hdr` switches HDR on for the virtual one only).
  - **Batch these runs:** plan them together and start them one after the other. The first one creates the display, the next ones reuse it, and it goes 5 minutes
    after the last. End a batch with `py -3 tools\test\virtual_display.py stop`.
  - vsync is off there: with a slower real monitor switched on, Windows paces the window to that one (60 fps on a virtual display that measured 120 Hz). The game's
    limiter sets the rate, and `limiter wait` in the `hitch:` line is the real headroom. Compare only runs with the same `present mode` in the log.
  - It says nothing about a real screen's vsync, G-Sync or HDR picture.

## Save fixtures (issue 0048)

A test names a fixture (`agent-run.ps1 -Save <name>`), never the user's current saves. The catalogue is the committed manifest
`tests/fixtures.tsv` (name, kind, source slot, map, area, time of day, progress, purpose, date captured); the bytes live in
`F:\Games\XB\work\fixtures\<name>\save\` and never enter git. The save folder is `account\<uid>\` with `bfsgameNN.sav` + `.tmb`
(1.39 MB + the 172 KB picture) per slot (`00`, `00a`, `01`, `02`), `bfssystem.sav` (options), and two `.meta` files. The format is not decoded:
map and time are written by the person who captures.
- `tools\dev\fixture.ps1 capture <name> -Slot 01 -Area ... -Time ... -Purpose ...` copies ONE slot of the user's save folder (read
  only; `-From` for another) into a fixture where it is `bfsgame00`, the only slot: the load menu has one entry, so scripts press the same
  keys every time. `compose <name> <part>...` builds slots 00/01/02 from single-slot fixtures (a test that needs 3-4 entries).
  `add <name> -Whole` registers a legacy whole-folder copy (film-0027, field-0022, tephra-0038: slot choice is by menu position).
  `list` shows each row, its folder, and the files that name it (`-Save <name>` scan); `check` fails on a row without folder, or a `-Save` of a
  name that is not in the manifest. The `account` column is the uid folder; capture refuses a source with more than one account
  unless `-Account <uid>`, compose refuses parts of different accounts unless `-MixAccounts`.
- Safety: capture / compose write only when the real final path (every junction / symlink resolved) of each folder written, renamed
  or deleted is `<real Install>\work\fixtures\<x>` and is outside the real `save` / `save_backups` of `F:\Games\XB`, `-Install` and
  `-Protect`. `-Force` replaces by rename (old to `.old-*`, new in, old deleted; renamed back on failure); deletes go file by file
  and refuse any link in the tree. `tests\fixture_safety_test.ps1` proves it in a scratch tree (scratch `-Manifest`).
- To get a place the manifest lacks (the gaps list in its header), the user saves there; capture it by name afterwards.
- `tests/tt/fixture_slot1.tt` loads slot 1 of any single-slot fixture: the layout check.
- Phase 2 (not done): compile a save by editing map / position / time of day.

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

- 90/120 fps: present timestamps against the target (hitch summary: mean fps, `presented: 1% low`; the `arrival 1% low` is the replay's finishing jitter before the limiter and reads lower than what is shown, issue 0107). Quote the presented number, and `headroom: limiter wait p1` (near 0 = the chains barely make the cap).
- UI interpolation: `tools/dev/uicap/uicap.py cadence` on a clip (share of 30 Hz steps with `ui_lerp` on vs off).
- Load guard: a scripted save load at 120 fps without a crash (tier 3 scenario).
