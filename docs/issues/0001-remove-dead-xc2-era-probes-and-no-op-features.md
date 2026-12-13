---
id: 0001
title: Remove dead XC2-era probes, hooks and no-op features
type: chore
status: resolved
severity: S3
area: tooling
found_in: dev@8a37830
branch: feature/cleanup-dead-probes
plan:
reports: []
soak:
---

## Summary
The code base came from an XC2 port (a global rename turned its names into "XC1DE"). Much of `xc1de/src` targets the
old game's binary and can never run on XC1 DE NS2, but it still reads env vars, registers keys, prints to stderr and
takes up about a third of `xc1de_boot.cpp`. Delete it (user decision 2026-12-11: delete, git history keeps it).
Wave 1A of the foundation plan; the next waves (0003 split, 0004 conversion) start from the smaller file.

## Repro
- `xc1de_boot.cpp:345-349`: `XC1DE_ARM_XC1DE_MAIN_SITES` gates the old-binary hooks; the log says "XC1DE main-relative
  hooks and probes are NOT armed" (`:4715`) on every run.

## Expected / Actual
- Expected: `xc1de/src` holds only code that can run on XC1 DE NS2 2.0.0.
- Actual: about 30 `XC1DE_*` env switches and their hooks, no-op stub features and dead keys.

## Evidence
Inventory (survey 2026-12-11, line numbers from the pre-merge tree, re-find them):
- **Gated by `XC1DE_ARM_XC1DE_MAIN_SITES` (dead)**: `XC1DE_MODEL_PROBE`, `XC1DE_BUMP_MENU_RESOURCE`,
  `XC1DE_TRACE_LAUNCHER`, `XC1DE_TRACE_MEMMGR`, `XC1DE_SKIP_MT_SLEEP`, `NXRT_DEBUG_ENTRY`; the NS1 probes
  (`XC1DE_NS1_PROBE`, `_DUMP_MIN`, `_BUMP`, `_SCALE`, `_ARENA_SCALE`, `_ROOT_ARENA`, `_NPAD_PROBE`, `_UI_PROBE`) and
  `rswatch`; the NS2 memory-budget probes (`XC1DE_NS2_PROBE`, `_SCALE`, `_SCALE_NAMES`, `_ROOT`, `_SIZE`,
  `_QUEST_SKIP`); render-size and settings probes (`XC1DE_RENDER_SIZE_PROBE`, `_WATCH`, `_WRITE_PIN`, `_PIN`,
  `_WATCH_SELFTEST`, `XC1DE_TAA_SHARP`, `XC1DE_SETTINGS_DUMP`, `XC1DE_SETTINGS_SCAN`); the "MM:" stderr hooks; the
  XC2 "301" frame-rate / teardown-cadence hooks; QTE ring smoothing (`[gfx] qte_ring_smooth`); the "HANDOVER nn" scans.
- **Dead keys**: `[xc1de] native_res`, `native_w`, `native_h`, `res_class`, `ultrawide`, `delta_scan_at`,
  `obj_scan_at`, `period_probe`, `frame_boundary` (verify each: some are read by live NS2 code).
- **No-op features**: `xc1de/src/xc1de_noop_features.cpp` and its headers (`xc1de_nav_overlay.h`,
  `xc1de_party_overlay.h`, `xc1de_party_switch.h`, `xc1de_prompts.h`, probably `xc1de_party_logic.h`: XC2 Driver/Blade
  party cycling), keys `[xc1de] nav_overlay`, `nav_color`, `nav_debug`, `party_switch`, `voice_*`; hotkeys F3,
  Shift+F3, F5, Ctrl+F5, Shift+F5, F6, F7, F8 (`xc1de_boot.cpp` ~700-835).
- **Stale settings**: `NXRT_NVN_DS_DEBUG=1` in `config/profiles/xc1de.ini:19`, `tools/run/prefill.ps1:37`,
  `tools/setup/xc1de_setup.py:2435` (the switch is gone: `nvn_replay.cpp:3427`).
- **References to missing files**: `tools/run/route.ps1`, `tools/run/play-301.cmd` (`play.ps1:8`, `fill-cache.ps1`),
  `tools/analysis/symat.py`, `tools/report.py` (`nxrt.ini.in`), `soak_report.py`, `gplopt_ab_report.py` (`keys.tsv`).
- `keys.tsv` rows for keys of games not built here are out of scope (runtime registry; issue 0002).

**Live, do not touch** (NS2 features): frame rate + load guard (`arm_load_guard_ns2`, `[xc1de] fps`, `cutscene_fps`,
`fps_load_guard`, `fps_load_trace`), `ui_probe` / `ui_lerp`, `xc1de_gfx_ns2.h` (graphics, including the
`sites-main.txt` entry hooks at `7100982c40` / `7100982de0`: the map-chunk decompressor), input (`LiveInput`, SDL pump,
F4 picker, F9/Ctrl+F11 trace, F10, F12 screenshot, F2 blink), shader prepare, `XC1DE_301_*` (shipped fixes despite the
name: issue 0004 renames them), PRESS/ROUTE (issue 0004).

## Root cause
Inherited from the XC2 port; the hooks target addresses in another binary.

## Fix
Delete the dead code, keys, hotkeys and files; remove their rows from `config/keys.tsv`, `config/undocumented.tsv`,
`RT/docs/CONFIG.md`, `docs/`; drop the stale settings and dangling references; update `xc1de/release/CMakeLists.txt`.
Rule for "dead": reachable only with `XC1DE_ARM_XC1DE_MAIN_SITES` set, or hooking an address that is not a hook site of
XC1 DE NS2 2.0.0, or a stub that does nothing. When unsure, keep it and list it in the issue for the user.

Done on `feature/cleanup-dead-probes` (`xc1de_boot.cpp` 5201 -> 2633 lines):
- No-op features: `xc1de_noop_features.cpp`, `xc1de_nav_overlay.h`, `xc1de_party_overlay.h`, `xc1de_party_switch.h`,
  `xc1de_party_logic.h`, `xc1de_prompts.h`, `voice/xc1de_voice_overlay.h` deleted (also from `xc1de/release/CMakeLists.txt`
  and `tools/build/build-boot.ps1`). Their hotkeys F3, Shift+F3, F5, Ctrl/Shift+F5, F6-F8, the ZL+L3 pad chord (it also
  held ZL+L3 back from the game), the LB+face leader chords, the `[ ] ; '` party bindings (factory text, rev-14 additions,
  F1 labels) and the F1 Gameplay `party_switch` toggle went with them. F4 / ZL+R3 (picker) kept; `set_picker` with the
  stub's empty callbacks was the default, so the picker is unchanged.
- Everything behind `XC1DE_ARM_XC1DE_MAIN_SITES` (the gate too): model, launcher, memmgr, debug-entry, MT-sleep, NS1,
  NS2-memory, render-size, TAA-sharp and settings probes, `rswatch`, the XC2 frame rate (`arm_frame_rate`, period
  virtual main+0xba1320, teardown cadence, manual-exposure ring fix), `arm_native_res`, QTE ring smoothing, delta / period
  / object scans, `arm_frame_boundary` (and `external_frame_boundary`), the "MM:" stderr hooks.
- The sdk "heap impl" / boot-parameter hooks at sdk+0x8e514 / 0x8f514 / 0x8f52c: not in `sites-sdk.txt`, never fired
  (no output in the before run's stderr). The sdk+0x170030 / 0x16dcc0 (`XC1DE_301_*`) and rtld+0x1470 hooks stay.
- `--entry main` / `--entry start` (XC2's nnMain / nn::init::Start): now `--entry` other than rtld needs `--addr`.
- Keys: rows of `[gfx] qte_ring_smooth`, `[xc1de] fps_interval`, `fps_follow`, `period_probe`, `delta_scan_at`,
  `obj_scan_at`, `native_w`, `native_h`, `res_class`, `frame_boundary`, `party_switch`, `nav_overlay`, `nav_color`,
  `nav_debug`, `voice_subtitles`, `voice_density`, `voice_lang`, `voice_debug`, `voice_max_lines` removed from
  `config/keys.tsv` and `RT/docs/CONFIG.md` (`undocumented.tsv` had none).
- **Kept, live** (verified, the issue's "some are read by live NS2 code"): `[xc1de] native_res` and `ultrawide`. A value
  above 0, or a non-16:9 window with `ultrawide` not off, sets `game_handles_render_quality`, which turns off
  `[upscale] render_quality` on XC1 DE NS2 although nothing implements it any more. Kept unchanged as
  `xc1de_render_mode_claimed()`, rows reworded; the fix is issue **0017** (also runtime: play.cpp writes these keys).
- Stale settings: `NXRT_NVN_DS_DEBUG=1` out of `config/profiles/xc1de.ini`, `tools/run/prefill.ps1`,
  `tools/setup/xc1de_setup.py` (the `ds_debug:` lines are unconditional now).
- Dangling references: `play-301.cmd` (`play.ps1`, `fill-cache.ps1`), `route.ps1` and `symat.py` (`xc1de_boot.cpp`),
  `tools/report.py` (`nxrt.ini.in`), `soak_report.py` and `gplopt_ab_report.py` (`keys.tsv`, `CONFIG.md`);
  `TODO-XC1DE.md` no longer describes the gate.
- Left for others (outside this branch's files): `kDebugKeys` in `RT/src/diag/config.cpp` and its list in
  `RT/docs/CONFIG.md` "Debug mode" still name `period_probe`, `delta_scan_at`, `obj_scan_at` (harmless; issue 0002/0005
  touch that file); `xc1de/sites/*.txt` comments still name `tools\analysis\symat.py` (lift input, not edited);
  `tools/shader/README.md` / `PATCHES.md` still show `NXRT_NVN_DS_DEBUG=1`; `tools/setup/xc1de_setup.py`
  package_payload_dirs docstring names `voice_subtitles/`.
- New issues: **0017** (render_quality off on non-16:9 windows), **0018** (nothing ticks play's frame clock on XC1 DE
  NS2, so the mouse camera's frame-rate normalisation from issue #69 never runs).

## Regression check
- Before and after, `agent-run.ps1 -Seconds 90 -Set xc1de.fps=120`: PASS both; the effective-config dump lines of live
  keys identical (diff the `config:` lines of both logs; removed keys may disappear); the hook-install log lines of live
  features identical.
- `tools/ci/check.ps1` passes; its getenv/fprintf allowlist shrinks by the removed entries.

Results:
- Before (5890ef1, first build of the branch): PASS, `F:\Games\XB\work\sandbox\cleanup-dead-probes\runs\20261211-111316\summary.json`
  (8924 frames, 0 errors, 262 warnings, mean 116.0 fps). Log has the line `boot: XC1DE main-relative hooks and probes are
  NOT armed` (1).
- After (cfc1131 content; DLL stamped 042855e dirty): PASS, `F:\Games\XB\work\sandbox\cleanup-dead-probes\runs\20261211-112253\summary.json`
  (8928 frames, 0 errors, 264 warnings, mean 114.3 fps). The "NOT armed" line is gone (0).
- `config:` lines: 36 and 36, `diff` empty. `xc1de:` / `boot:` lines: identical except the removed "NOT armed" warning
  (load guard, frame rate 120, ui lerp, gfx options, `XC1DE_301_*` hooks all as before). Other log differences are
  run-to-run (save creation in a fresh sandbox, hitch lines, shader prewarm).
- `tools/ci/check.ps1`: ok. Allowlists shrink only: `allow-getenv.txt` -29 lines, `allow-stderr.txt` xc1de_boot.cpp
  59 -> 11, `allow-missing.txt` -3 lines. A removed switch that comes back fails the check.

## Diagnostics added
None.

## Verify steps
1. Install dev with this merged; play 10 minutes including a save load at 120 fps, a cutscene and a menu.
2. F1 menu, F4 picker, F10, F12 and (debug mode) F9 still work.
3. F1 > Controls no longer lists the four party leader bindings; F3 and F5 do nothing.

## History
- 2026-12-11 10:50: new (foundation plan, wave 1A); triaged
- 2026-12-11 11:10: status triaged -> in-progress; branch  -> feature/cleanup-dead-probes
- 2026-12-11 11:25: status in-progress -> fix-ready
- 2026-12-11 14:26: status fix-ready -> verifying
- 2026-12-11 15:41: status verifying -> resolved
