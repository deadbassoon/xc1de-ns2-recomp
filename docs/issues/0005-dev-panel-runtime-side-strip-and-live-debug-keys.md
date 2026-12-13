---
id: 0005
title: Dev panel, runtime side - translucent side strip, live debug keys, shared settings rows
type: feature
status: resolved
severity: S2
area: runtime
found_in: dev@8a37830
branch: feature/dev-panel-runtime
plan:
reports: []
soak:
---

## Summary
Testing through the F1 menu is slow: it is a full modal (centred ~74% x 82% window, dimmed background), it takes the
game's input while open, and the settings that matter for testing are spread over tabs with an Apply step. Build a
**separate, developer-only panel**: a narrow translucent strip at the right edge that stays open while the game keeps
running and keeps its pad input, with quick access to the F1 settings, every debug key (changed live), actions and
status. This issue is the runtime half (generic, any game); 0006 adds XC1 DE's status, Report capture and the verify
queue. Can run in parallel with 0001/0002 (runtime files only).

## Repro
Open F1 in game: the game picture is covered and the pad drives the menu.

## Expected / Actual
- Expected: F3 (debug mode) toggles a ~280 px strip, ~40% alpha, collapsible to a small tab; no dimming, no modal; the
  game keeps pad and keyboard input; the mouse operates the strip only while over it.
- Actual: only F1.

## Evidence
Read in code (2026-12-11; RT = `third_party/fefw-recomp/runtime`):
- `Overlay::draw` early-outs when not visible (`RT/src/gfx/overlay.cpp` ~2021); `handle_event` returns early when not
  visible (~1347); `blocks_game()` (~1232) is true while menu/picker/keyboard is up, and xc1de's `LiveInput` checks it
  (`overlay_blocks_game()`, `xc1de_boot.cpp` ~574).
- `Overlay::add_panel` (~1259) draws only without a menu and only while visible: not usable as is. `set_hud_callback`
  (~2200) draws every frame on the foreground draw list, with no input.
- The Diagnostics window (`overlay.cpp:539-620`: GPU, present mode, frame graph, NVN stubs) is never shown in play mode
  (play mode always sets a menu, `play.cpp:1612`). Reuse its contents in the strip's Status section.
- F1 base settings are hand-written cards (`RT/src/gfx/play/play_ui.cpp:860-1825`, `card_toggle/choice/slider_*`);
  game options are data rows (`GameOption`, `play_game.h:77-90`) drawn in a loop (`play_ui.cpp:1455`), saved by
  `save_game_options` (`:273-290`: `config_write` + `option_saved`). XC1 DE's rows: `kGfxOptions` (`xc1de_gfx_ns2.h:872`).
- `config_set` (`RT/src/diag/config.cpp:336`) changes the in-memory value; `lookup()` re-checks debug mode on each call;
  but ~163 reads cache keys in a `static`, so most debug keys are effectively read once.
- Actions available: `nvn::backend_trace_next_frame()` (`RT/include/nxrt/nvn_backend.h:43`),
  `g_renderer->request_screenshot(path)`.

## Root cause
No testing UI existed besides the player-facing F1 menu (modal, dimmed, takes the game's input). The overlay had no
state that draws while the menu is closed and leaves input to the game, and debug keys cached in `static`s could not
change at runtime.

## Fix
As planned, in four commits (RT = `third_party/fefw-recomp/runtime`):
1. **Live config** (e411287): `config_generation()` (bumped by `config_set` / `config_clear` / ini reload),
   `config_debug_keys()`, `config_note_live` / `config_is_live` in `RT/src/diag/config.cpp`; new header
   `RT/include/nxrt/config_value.h` (`ConfigValue<T>`, `DebugFlag`: re-reads on a generation change, registers its key
   as live). kDebugKeys itself untouched (0002 owns it).
2. **Static debug reads converted** (3cc956b): `api_cmd_work.cpp`, `nvn_gpu_texture.cpp`, `api_dlss_replay.cpp`,
   `framegen_ffx.cpp`, `nvn_gpu.cpp`, `vk_renderer.cpp`, `nvn_replay.cpp`, `nvn_texture_registry.cpp` (trace_tex_events /
   trace_tex_size with a generation-cached size list).
3. **Strip mode + dev panel** (b3137cc): `Overlay::set_strip/toggle_strip/strip_shown/wants_pointer/draw_status_info`
   (`RT/src/gfx/overlay.cpp`): drawn while the menu is closed, 280 px at 40% alpha, folds to a tab, `blocks_game()` stays
   false; mouse events go to ImGui only over the strip, keys only while a text field is active. The Diagnostics window
   body is split into `diag_header` / `diag_timing` and reused in Status. New `RT/src/gfx/play/play_rows.{h,cpp}`
   (vsync, fps cap, upscaler, game resolution rows, texts moved unchanged) used by both F1 (`card_row` in `play_ui.cpp`)
   and the strip. New `RT/src/gfx/play/dev_panel.{h,cpp}`: Quick settings (base rows + `GamePlay::dev_options` /
   game options, save-to-ini toggle, (R) = restart, A/B pin), Debug keys (all kDebugKeys by section, live ones bright),
   Actions (screenshot, trace frame, `mark: <n>`, dump threads, game hook `dev_panel_add_action`), Status (fps,
   present mode, build stamp, changed-from-default list, frame graph, game hook `dev_panel_set_status`). `play.cpp`:
   `[debug] panel_key` (F3) / `ab_key` (F6), `apply_unsaved`, no mouse capture while the strip is up
   (`overlay_wants_pointer()`, also used in `xc1de_boot.cpp`'s mouse-camera test: the only xc1de change).
4. **Docs, keys, uicap** (93958ab): `RT/docs/CONFIG.md`, `config/keys.tsv`, `MODIFICATIONS.md`; `uicap.py` reads
   `ab: <key> -> <value>` lines as cut marks; `tests/tt/dev_panel_strip.tt` (2a746fa).

## Regression check
- Unit test `RT/tests/test_config_live.cpp` (group config_live:
  `scripts\tt_unit.cmd config_live tests\test_config_live.cpp src\diag\config.cpp src\diag\ini_merge.cpp src\diag\log.cpp`):
  - before (dev's config.h/config.cpp): does not build (`use of undeclared identifier 'config_generation'`).
  - after: `SUMMARY config_live: 4 passed, 0 failed`.
- Scenario `tests/tt/dev_panel_strip.tt` (`agent-run.ps1 -DebugMode -Script tests/tt/dev_panel_strip.tt -Seconds 120`:
  F3, shot, click Debug keys, shot, F3, shot, F1 Display shot, F1 Graphics shot):
  - before (dev @ 8a37830): PASS `F:\Games\XB\work\sandbox\dev-foundation\runs\20261211-140024` (frames 3159, errors 0,
    warnings 260); no `dev panel shown` line, `strip_on.png` shows no strip.
  - after (this branch): PASS `F:\Games\XB\work\sandbox\dev-panel-runtime\runs\20261211-135943` (frames 3158, errors 0,
    warnings 260, 116 fps); log `dev panel shown` 18.6 s / `hidden` 25.9 s with mouse camera off/on, game frames advance
    throughout; `strip_on.png` / `strip_keys.png` show the strip, `strip_off.png` none.
  - F1 unchanged: the card column of `f1_display.png` and `f1_graphics.png` compared branch vs dev: mean pixel
    difference 0.44 / 0.48 (translucent background), 0 pixels differing by 48 or more.
- Smoke `agent-run.ps1 -Seconds 60` (debug off): PASS `F:\Games\XB\work\sandbox\dev-panel-runtime\runs\20261211-140320` (frames 5448, errors 0,
  warnings 264 vs dev 260 in `dev-foundation\runs\20261211-105408`: the 4 extra are hitch lines during pipeline
  compiles, timing noise).
- `tools\ci\check.ps1`: ok.
- Review fixes (after merging dev):
  - Unit `config_live` (+3 tests: older read does not overwrite a newer one, threads end on the last value, key type and
    peek): before (e2fd0ba sources) does not build (`no member named 'publish'`); after `7 passed, 0 failed`.
  - Unit `play_rows` (new, `tests\test_play_rows.cpp`: an unsaved dev-panel row keeps its saved value in a later save; a
    saved change of the same row wins): before does not build (`unknown type name 'UnsavedRows'`); after `3 passed, 0 failed`.
  - Smoke `agent-run -Seconds 60`: PASS `F:\Games\XB\work\sandbox\dev-panel-runtime\runs\20261211-142015` (errors 0,
    warnings 260). Scenario: PASS `...\runs\20261211-142117` (errors 0, warnings 259; strip shown/hidden, F1 card column
    again 0 pixels differing by 48 or more against dev).

## Diagnostics added
Permanent (promoted, documented in `RT/docs/CONFIG.md` and `config/keys.tsv`): the dev panel itself (debug mode only),
`[debug] panel_key` (default F3, `none` disables) and `[debug] ab_key` (default F6); log lines `dev panel shown/hidden`,
`ab: <key> -> <value>`, `mark: <n>`; `uicap.py` reads the `ab:` lines as cut marks. No temporary probes.

## Verify steps
1. Debug mode on (`[debug] enabled = 1`); in the field press F3: a translucent strip appears at the right, the picture
   is not dimmed, the game keeps running and the pad still moves the character. `>>` folds it to a small tab; F3 hides it.
2. In "Debug keys" tick `[nvn] trace_tex_events` (or set `trace_tex_size`): `nvn.tev` lines start in the log without a
   restart; untick and they stop.
3. In "Quick settings" change VSync or Frame limit: it applies at once. Click `P` on a row, press F6 twice: the value
   flips and the log shows `ab: <key> -> <value>`. (`[xc1de] ui_lerp` and shadow rows appear once 0006 fills the game's
   dev options.)
4. F1 still looks and works as before (Display and Graphics tabs, Apply & Save).

## History
- 2026-12-11 10:50: new (user request 2026-12-11: a non-user-facing debug menu with quick access to the F1 options and
  the debug options, not obscuring the screen); triaged
- 2026-12-11 11:11: status triaged -> in-progress; branch  -> feature/dev-panel-runtime
- 2026-12-11 14:03: fix committed (4 runtime commits + test script; F3 is still also polled by xc1de_boot.cpp's no-op
  nav stub on this base (8a37830; 0001, already on dev, removes it): harmless; ui_lerp / shadow rows in the strip come with 0006 via `GamePlay::dev_options`)
- 2026-12-11 14:04: status in-progress -> fix-ready
- 2026-12-11 14:25: merged dev (0001, 0002): keys.tsv regenerated, panel_key / ab_key described in key-docs.tsv,
  config_table.py also scans ConfigValue / DebugFlag declarations. Review fixes: unsaved dev-panel changes no longer reach
  nxrt.ini (config_set) nor controls.ini (rows noted, saved value written back on later saves); dump_every read once;
  ConfigValue publishes value + generation together; Debug keys shows bool keys as checkboxes and others as fields with
  the real default (config_key_type, non-recording config_peek); a click in the game ends a strip field's edit; held
  strip buttons cleared on focus loss and when the menu takes input.
- 2026-12-11 14:26: status fix-ready -> verifying
- 2026-12-11 15:41: status verifying -> resolved
