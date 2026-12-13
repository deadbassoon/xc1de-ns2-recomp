---
id: 0003
title: Split xc1de_boot.cpp into feature modules
type: chore
status: resolved
severity: S3
area: tooling
found_in: dev@8a37830
branch: feature/split-boot
plan:
reports: []
soak:
---

## Summary
Wave 2, **after 0001 is merged** (it deletes about a third of the file first). `xc1de/src/xc1de_boot.cpp` (5.2k lines)
holds every feature, separated by banner comments; `xc1de_gfx_ns2.h` (1.3k lines) is a header-only module included
into it. Split it into `xc1de/src/features/*.cpp`, each with a small interface, so a feature's code, keys and probes
live together and parallel branches stop colliding in one file. **Code moves only: no behaviour change.**

## Repro
`wc -l xc1de/src/xc1de_boot.cpp`.

## Expected / Actual
- Expected: `boot.cpp` with the module table and `xc1de_rt_main`, calling each feature's `install(...)`.
- Actual: one file.

## Evidence
Sections today (in order): input scheme + settings INI text; play defaults and toggles; module table; live keyboard
and gamepad input; replay routes (PRESS/ROUTE); model probe; XC2 301 frame-rate hooks (deleted by 0001); XC1 DE NS2
frame rate + load guard (~500 lines); `ui_probe` + UI interpolation (~400); render intent and native resolution; QTE
ring smoothing; HANDOVER scans; NS1 probes / rswatch (deleted by 0001); NS2 memory-budget probe; shader prepare;
`xc1de_rt_main`.

## Root cause
Every feature was appended to the file that already had the hooks. After 0001/0002 the file was 2631 lines
(`xc1de_boot.cpp` at c6746f5): input scheme 69-253, game info 255-263, launch defaults + module table + die 293-406, SDL
pump 408-428, LiveInput 432-929 (its F-key block 651-726), routes 932-1046, frame rate + load guard 1050-1561, UI probe +
lerp 1563-1976, render-mode claim 1978-1994, shader prepare 1999-2099, `xc1de_rt_main` 2101-2604; plus the header-only
`xc1de_gfx_ns2.h` (1302 lines).

## Fix
- `xc1de/src/features/`: `input.cpp` (live input, SDL pump, PRESS/ROUTE until 0004), `framerate.cpp` (fps + load guard
  + cutscene cap), `ui_lerp.cpp` (ui_probe + interpolation), `gfx_ns2.cpp` (from `xc1de_gfx_ns2.h`), `shader_prepare.cpp`,
  `debug_keys.cpp` (the F-key polling: F2, F4, F9/Ctrl+F11, F10, F12), plus whatever 0001 leaves that fits none (ask
  before inventing a module). One header per feature with `void install(...)` and what others call.
- `xc1de/src/boot.cpp` (renamed from `xc1de_boot.cpp`): module table, build stamp, launch-switch log, `xc1de_rt_main`
  calling the installs in today's order.
- Update `xc1de/release/CMakeLists.txt` (and any other build that lists the file: grep for `xc1de_boot.cpp`, including
  `tools/build/*.ps1` and `tools/setup/xc1de_setup.py`). Keep `xc1de_rt.def` exports.
- Shared helpers (guest memory access, logging helpers) go into `xc1de/src/common.h/.cpp`, not duplicated.

Done (858131c, d35d1ee), code moved by a script (line ranges checked against anchors), no behaviour change:
- `xc1de/src/boot.cpp` (634 lines): game info, build stamp, launch defaults + launch-switch log, module table, `die`,
  window/icon, render-mode claim (until 0017), the boot-level sdk/rtld hooks (XC1DE_301_*, XC1DE_FS_TRACE, opus/audio),
  `xc1de_rt_main` calling the installs in the old order.
- `features/input.cpp`: controls.ini factory text/additions/labels/changes (`xc1de_input::play_defaults()`), the SDL pump
  helper, `LiveInput`, routes, and `xc1de_input::install()` (the source + XC1DE_PRESS + XC1DE_ROUTE block from main).
- `features/debug_keys.cpp`: the F12/F4/F10/F2/F9-Ctrl+F11 block of `LiveInput::live`, now `xc1de_debug_keys::poll(focused)`
  called at the same spot; LiveInput's hotkey members (shots, burst, raw buffer, edge latches) became file statics (there
  is one live source); `g_renderer` set by `xc1de_debug_keys::install(renderer)`.
- `features/framerate.cpp`: `xc1de_framerate::install()` (= `arm_frame_rate_ns2`) and `wait_for_build()` (the UI probe
  arms on it, so it is in the header).
- `features/ui_lerp.cpp`: namespace `ui_probe`, `arm` renamed `install`; `toggle_lerp` in the header.
- `features/gfx_ns2.cpp`: the old header (git sees the rename); `game_play_table`, `blink_next`, `draw_blink_label` lose
  `inline`, new `xc1de_gfx::install()` runs the five arm calls main made, in the same order.
- `features/shader_prepare.cpp`: `xc1de_shader_prepare::run` (was `run_shader_prepare`).
- `common.h`: `xc1de::key_down` / `key_tapped` (LiveInput's `down`/`tapped`, used by input and debug_keys). Nothing else
  was shared, so no `common.cpp`; the per-feature guest-memory readers differ slightly and were left alone (pure move).
- Build: `xc1de/release/CMakeLists.txt` (sources + `xc1de/src` include dir), `tools/build/build-boot.ps1` (compiles each
  boot source; parse-checked only, it needs a lift to run). `xc1de_rt.def` unchanged. `xc1de_setup.py` and
  `make-package.ps1` only name `xc1de_modules.h`/`xc1de_stub.cpp`, unchanged.
- Registry and lists follow the move: `config/key-docs.tsv` read_by paths, `config/keys.tsv` regenerated, `allow-getenv.txt`
  22 entries -> the same 22 under new paths, `allow-stderr.txt` 11 -> boot 1 + input 6 + shader_prepare 4.
- Docs/comments naming `xc1de_boot.cpp` updated (CLAUDE.md layout, ARCHITECTURE, DIAGNOSTICS, TODO, sites, launcher,
  setup, build.ps1). Left alone: `docs/plans/*` (historical line references) and comments in the runtime (`RT/src/gfx/nvn`,
  `svc.h`, MODIFICATIONS.md), to keep this branch out of RT while 0005 is in flight.
- Not done here: 0005's `overlay_wants_pointer()` line belongs in `features/input.cpp` (the `want_mouse` line) at merge.
- Found: dead `pump_platform_events` / `SDL_UpdateGamepads` (moved as is) -> issue 0019.

## Regression check
- Before/after `agent-run.ps1 -Seconds 90 -Set xc1de.fps=120 -DebugMode`: both PASS; the `config:` dump lines and every
  hook-install / "armed" log line identical (diff them; only timestamps and thread ids may differ).
- `tools/ci/check.ps1` passes.

Results (`agent-run.ps1 -Seconds 90 -Set xc1de.fps=120 -DebugMode`, compared: every `config:`, `xc1de:`, `boot:` and
`input:` log line with the time/thread prefix stripped):
- Before, c6746f5 (first build of the branch): PASS, `F:\Games\XB\work\sandbox\split-boot\runs\20261211-142229\summary.json`
  (8953 frames, 0 errors, 260 warnings, 116.0 fps mean). Rerun of the same DLL later: PASS, `...\runs\20261211-142957`.
- After, 858131c: PASS, `...\runs\20261211-142614` (8942 frames, 0 errors, 262 warnings). After, d35d1ee: PASS,
  `...\runs\20261211-142817` (9002 frames, 0 errors, 260 warnings, 116.0 fps).
- Diff 142957 (before) vs 142817 (after): all 67 config/boot/armed/install lines identical; the only differing lines are
  the periodic `ui lerp: N draws` totals and the debug blink's on/off phase (timing). The first before-run also had
  `input: mouse camera on/off`: the window had the foreground then; the before-DLL rerun (142957) did not get it either,
  so that is focus, not code. Warning diffs are hitch lines only; stderr.txt identical apart from numbers.
- A pure move has no failing "before" state: the check is the line identity above plus the build and check.ps1.
- `tools/ci/check.ps1`: ok (27 raw env reads and 22 prints left, unchanged totals).

## Diagnostics added
None.

## Verify steps
1. Install; play 10 minutes at 120 fps: a save load, a cutscene, menus (UI smoothness), F1 Graphics tab Apply, F12
   (a PNG in shots_manual), F4 (picker), the mouse camera (click into the window, move the mouse), a gamepad.
2. Debug mode: F10 logs `ui lerp: F10 -> OFF/ON`, F2 starts the graphics blink, F9 writes a frame trace.

## History
- 2026-12-11 10:50: new (foundation plan, wave 2; after 0001); triaged
- 2026-12-11 14:19: status triaged -> in-progress; branch  -> feature/split-boot
- 2026-12-11 14:32: status in-progress -> fix-ready
- 2026-12-11 14:42: status fix-ready -> verifying
- 2026-12-11 15:41: status verifying -> resolved
