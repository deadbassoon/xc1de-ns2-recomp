---
id: 0017
title: A non-16:9 window or [xc1de] native_res turns off [upscale] render_quality
type: bug
status: verifying
severity: S3
area: gfx
found_in: dev@8f64d6b
branch: feature/aspect-render-quality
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
Found while removing the XC2 leftovers (issue 0001). `xc1de_boot.cpp` sets `gfx::tuning().game_handles_render_quality`
("the game scales the 3D render itself, keep the NVN attachments at 1.0x") whenever `[xc1de] native_res > 0`, or when
`[xc1de] ultrawide` is not `off` and the window's aspect is outside 1.72..1.85 (21:9, 32:9, 16:10, ...). The code that
did that in-engine scaling was the XC2 port's `arm_native_res`, which hooked XC2's main and never armed on XC1 DE NS2
(issue 0001 deleted it). So on such a window `[upscale] render_quality` silently does nothing.

## Repro
Not run tonight (the game slot is held by other agents); the code path is unambiguous. Automatable, log-only:
1. `powershell -File tools\dev\agent-run.ps1 -Seconds 40 -Set gfx.window_width=2560,gfx.window_height=1080,upscale.render_quality=native`
   (any quality but `console`; a 16:10 size such as 1920x1200 or `-Set xc1de.native_res=2` on 16:9 gives the same).
2. In the run's log: `[upscale] render_quality handled in-engine by game module (NVN attachment scale 1.000)`, no
   `nvn.tex: render quality ...` line, and `dynamic-resolution lock off`: the setting did nothing.
3. Control (16:9, read from existing logs, no new run): `sandbox/f4-picker/runs/20261214-020035/nxrt.log` and
   `sandbox/far-birds/runs/20261214-014911/nxrt.log` (reference ini, 3840x2160) have
   `nvn.tex: render quality native at a 2160p output: scene scale 3.000, output scale 2.000` and no "handled in-engine" line.
Also hit without touching any key: borderless fullscreen on a 16:10 or 21:9 monitor ("auto display" size, boot.cpp:320).
The user's install is 3840x2160 with no `ultrawide` / `native_res` in its nxrt.ini: not affected.

## Expected / Actual
- Expected: render_quality scales the 3D render on any window shape (or the F1 page says it cannot).
- Actual: on a non-16:9 window (or with `native_res > 0`) the setting is ignored, and the dynamic-resolution lock is off with it.

## Evidence
Positions on dev@7d583f1 (`xc1de_boot.cpp` became `xc1de/src/boot.cpp` with the split):
- The claim: `xc1de/src/boot.cpp:216-228` `xc1de_render_mode_claimed()`; window size from `boot.cpp:320` (the created
  window, including "auto display" borderless) or `:375-379` (headless: `[gfx] window_width/height`); the store at
  `boot.cpp:401-403` (skipped when `[gfx] render_scale` or `output_scale` is set).
- Readers of the flag (`RT/include/nxrt/gfx_tuning.h:28`): `RT/src/gfx/nvn/nvn_gpu_texture.cpp:750` `quality_scales()`
  (returns 1.0 and logs "handled in-engine"), `:1703` `ladder_lock_active()` (lock off), and
  `xc1de/src/features/dynres.cpp:57-64` `decide_hold()` (the game-side hold follows the same rule).
- F1 / ini side: `RT/src/gfx/play/play.cpp:443-445` (reads `ultrawide`), `:499-502` (writes it), `:510-516` (resets
  `native_res` / `res_class` for the console quality); `RT/src/gfx/play/play_ui.cpp:996-1001` (the toggle);
  `RT/src/gfx/play/play_types.h:260`.
- Keys: `config/keys.tsv:538` (`native_res`), `:545` (`ultrawide`), `:506` (`lock_render_size` text names native_res);
  `config/key-docs.tsv` 500 / 532 / 538.
- Out of scope, noted: `RT/src/gfx/nvn/nvn_replay.cpp:1461-1500` (2D UI centering on a non-16:9 game viewport; the
  game viewport is 1280x720 here and the fragment hashes in `is_ultrawide_fullscreen_fill` look like XC2's, so it is
  inert). File separately only if the 21:9 check below shows the UI wrong.
- Proposed fix (unchanged): drop `xc1de_render_mode_claimed()` and the store; drop the F1 / ini handling of `ultrawide`,
  `native_res`, `res_class` in play.cpp / play_ui.cpp / play_types.h and their keys (RT changes go into
  `MODIFICATIONS.md`; keep the generic `game_handles_render_quality` field, nothing sets it). Then an agent-run at
  2560x1080 with a shot: the render quality line is there and the 3D image has the right aspect (letterboxed with
  `[gfx] keep_aspect`, not stretched).
- Regression check: the Repro as an agent-run assertion on the log (2560x1080 + `render_quality native`: expect the
  `nvn.tex: render quality` line, no "handled in-engine"), failing before the fix.

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->
`xc1de/src/boot.cpp` `xc1de_render_mode_claimed()` set `gfx::tuning().game_handles_render_quality` when `[xc1de] native_res > 0` or the window aspect was outside 1.72..1.85 (`ultrawide` not off). That flag made `quality_scales()` return 1.0 ("handled in-engine") and `ladder_lock_active()` return off. The in-engine override it stood for (XC2 `arm_native_res`) never existed on XC1 DE NS2.
What XC1 DE does on a non-16:9 window (2560x1080 windowed sandbox, runs below): it renders a 16:9 picture centred with black pillar bars (bars x 0..320 and 2240..2560 on the title screen; the load-screen monado icon sits at the 16:9 region's corner), 3D and 2D alike. Not stretched, no self-scaling, so applying render_quality is safe.

## Fix
Deleted the claim and its store from `boot.cpp`; deleted the F1 "Ultrawide / non-16:9" card, the `[xc1de] ultrawide` read/write and the `native_res` / `res_class` reset (`play.cpp`, `play_ui.cpp`, `play_types.h`); removed keys `[xc1de] native_res` and `[xc1de] ultrawide` from `config/keys.tsv` + `key-docs.tsv` (install.ps1's stale-key warning is derived from keys.tsv, so it lists them for an nxrt.ini that still has them); `lock_render_size` text no longer names native_res. `game_handles_render_quality` stays as an unused generic field. RT changes in `third_party/fefw-recomp/MODIFICATIONS.md`. Tooling: `agent-run.ps1 -Windowed` (sandbox controls.ini `window_mode = windowed`; the install's borderless otherwise takes the desktop size and ignores `[gfx] window_width/height`) and it now creates the `shots` dir (shots failed with "path not found").

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->
`tests/tt/aspect_quality_0017_check.py <run dir>` on `agent-run.ps1 -Wait 1800 -Seconds 60 -Windowed -Set gfx.window_width=2560,gfx.window_height=1080,upscale.render_quality=native`.
- Before (build of e768d79): `F:\Games\XB\work\sandbox\aspect-render-quality\runs\20261214-021248`: agent-run PASS, check exit 1 (no `render quality` line, no lock line, 1 "handled in-engine").
- After: `...\runs\20261214-021646`: agent-run PASS (7922 frames, 0 errors), check exit 0 (`render quality native at a 2160p output: scene scale 3.000, output scale 2.000`, `dynamic-resolution lock on`). Shot `shots\005500.png`: 16:9 picture centred, 320 px bars each side.
- summary.json settings off defaults (reference.ini): gfx.window_width=2560 (-Set), gfx.window_height=1080 (-Set), upscale.render_quality=native (-Set), xc1de.fps=120 (agent-run), debug.enabled=1, nvn.shot_frames=1500,3500,5500; controls.ini window_mode windowed (-Windowed). Correctness only, no perf numbers.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->
None (`-Windowed` is a tool option of agent-run.ps1, in its param block).

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1. With a 21:9 or 16:10 window (`[gfx] window_width=2560`, `window_height=1080`, windowed) and `[upscale] render_quality` native or higher: the log has `nvn.tex: render quality ...` and no "handled in-engine"; the picture is 16:9 with black side bars.
2. The F1 Display page no longer has the "Ultrawide / non-16:9 adaptive" card. A 3840x2160 install is unchanged.

## History
- 2026-12-11 11:18: new
- 2026-12-14 02:07: status new -> triaged; severity S3 -> S3; area gfx -> gfx
- 2026-12-14 02:10: triaged (xc1de-triage): no duplicate (only 0001 mentions native_res/ultrawide, as the issue that found this). S3 gfx: anyone on a 16:10 / 21:9 window or monitor silently loses `[upscale] render_quality` and the dynamic-resolution lock; the user's 4K 16:9 install is not affected. Repro written (agent-run, log-only), not run tonight (game slot held); 16:9 control confirmed from two existing dev-based run logs. Entry points updated to boot.cpp / dynres.cpp / play.cpp / play_ui.cpp positions. Related: 0001.
- next: fix (cause known: the XC2-era claim in boot.cpp:216-228 / :401-403; delete it and the F1/ini leftovers, then check a 2560x1080 run's log and shot).
- 2026-12-14 02:08: status triaged -> in-progress; branch  -> feature/aspect-render-quality
- 2026-12-14 02:20: fixed on feature/aspect-render-quality. XC1 DE on 2560x1080 confirmed first (pillarbox, no self-scaling). status -> fix-ready.
- 2026-12-14 02:22: status in-progress -> fix-ready
- 2026-12-14 02:24: status fix-ready -> verifying
