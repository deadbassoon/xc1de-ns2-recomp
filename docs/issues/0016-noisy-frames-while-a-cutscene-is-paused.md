---
id: 0016
title: Noisy, shimmering frames while a cutscene is paused
type: bug
status: verifying
severity: S3
area: gfx
found_in: dev@2b8dbda
branch: feature/paused-shimmer
plan:
reports: []
soak:
---

## Summary
Seen 2026-12-09 at 60 and 120 fps alike (TODO-XC1DE.md known issues): with a cutscene paused, the frozen background
shimmers and pulses, distant areas turn noisy, textures flicker on random background polygons.

## Repro
1. Play a real-time cutscene, pause it, watch the background.

## Expected / Actual
- Expected: a still picture.
- Actual: shimmer, noise, flicker.

## Evidence
Swapping `[dlss] upscaler` live (`dlss`, `taau`, `bilinear` through `[dlss] hot_file`) shows it is in the game's
rendered frames: `bilinear` (no history) is the noisiest; the temporal upscalers only hide part of it.

### Investigation 2026-12-14 (current dev, 47d2360 = dev eef59f7 + issue status)
Runs: `agent-run.ps1 -DebugMode` on `tests/ini/reference.ini`. summary.json `settings` off their defaults: from the ini
`am.resolution 3840x2160`, `gfx.window 3840x2160`, `dlss.upscaler dlss` (Streamline linked in, preset K, sharpness 0.65),
`nvn.mirror_capture / present_ahead / snapshot_instances auto`, `upscale.render_quality native`, `lock_render_size 1`,
`auto_mip_bias 0`; from agent-run `xc1de.fps 120`, `nvn.present_interval_hz 120`, `system.language Japanese`; launch.env as
always (`nvn.quad_split 16`, `earlyz_*`, `memory.limit_gb 24`); `[debug] enabled 1`; per run below. No save (sandbox):
Event Theater > main story > chapter 1 plays the new-game opening cutscene (the path of `tests/tt/event_theater_0026.tt`,
presses held 12 frames), PLUS pauses it ("Pause", B resumes / A skips). Scripts (scratch, not committed):
`@shot` N frames apart while paused; `[dlss] dump_every` set live by `@config` for the raw DLSS input.

**Run A** `F:\Games\XB\work\sandbox\paused-shimmer\runs\20261214-005536` (+ `-Set dlss.dump_max=24`; FAIL only because the
190 s ran out before the script's end; every shot and dump that matters was written). Paused 50 s after the pick, on the
close-up of the Mechonis (dark, mostly near geometry). Dumps in `...\20261214-005536\dumps\`.
- [measured] The game keeps rendering and calling `EvaluateDlss` every frame while paused: DLAA, input 3840x2160 ->
  3840x2160, `reset 0`, motion vectors exactly 0 in all 8 dumps.
- [measured] The game's jitter keeps cycling while paused, period 16 (evals 12864 = 12880 = (-0.469, -0.093);
  12872 = 12888; 12865 = 12881; 12873 = 12889).
- [measured] Raw DLSS input, same jitter phase 16 frames apart: 97.5-99.8 % of pixels bit-identical, log-luma diff mean
  4e-5, p99 0.001 (no pixel above 0.05). Consecutive frames (different jitter): ~5-6 % of pixels above 0.05, mean 0.010 =
  the sub-pixel jitter alone. So in this scene the game's frame is a pure function of the jitter phase: no animated
  noise/dither beyond it, no streaming change, no GPU reading half-rewritten data (that would break the bit-identity).
- [measured] Final picture with DLSS (shots 1920x1080, p000..p008 consecutive, p016, p060, p120): mean diff 0.02-0.18 of
  255, p99 <= 0.7; the only pixels above 8 (0.04-0.09 %) are the animated arrows of the "Pause" label (x 664-1255,
  y 519-558). The 3D scene is still.

**Run B** `...\runs\20261214-010037` (PASS; `-Set dlss.dump_max=4,dlss.hot_file=<sandbox>\hot.txt`, the hot file switched by a
watcher on the script's `@log` lines: dlss -> taau -> bilinear -> dlss, each switch logged `upscaler -> ... (hot)`). Paused
112 s after the pick on the battlefield shot (soldier, rock wall, grass tufts, subtitle). Dumps in `...\dumps\`.
- [measured] Only 2 `DLSS: mode` lines in each run (6 s DLAA, 51 s Performance 1920x1080 -> 3840x2160, in the menus): no
  mode change and no `reset` during the cutscene or the pause; `dynres: top rung held` (0035's fix in place).
- [measured] Raw input, same jitter phase 16 frames apart: 92.9 % / 99.0 % bit-identical, log diff mean 7e-5 / 1e-5;
  consecutive frames 1.3 % above 0.05 (jitter). Motion vectors 0, reset 0. Grass does not sway while paused.
- [measured] DLSS result at 4K (`_out.png` / `_final.png`, 3840x2160), consecutive and 16 apart: mean 0.01-0.03 of 255,
  p99 <= 0.7, no pixel above 8.
- [measured] Shots 1, 2, 3 and 63 frames apart in each mode: dlss and taau mean 0.01-0.07, p99 0.3 (only the Pause arrows
  above 8); bilinear mean 0.17-0.24 frame to frame, p99 1.3-2.0, its 3D pixels move every frame (grid min 0.07-0.11, against
  0.00-0.01 with dlss/taau): the jitter, shown without history. That is what "bilinear is the noisiest" was: expected of a
  history-less view of a jittered input, not a bug.

**Run C** `...\runs\20261214-010542` (PASS; `-UserIni`: the install's nxrt.ini, i.e. on top of the above `gfx.shadow_scale 4`,
`xc1de.ui_lerp 1`, `grass_distance 4`, `transparency_res full`, effects `console`, the install's `dlss_hot.txt` =
`upscaler = dlss`; `-Set dlss.dump_max=4`). Same script as B (no hot switches, DLSS throughout), same battlefield shot.
- [measured] Same result: shots 1-63 frames apart mean 0.02-0.17, p99 0.3, only the Pause arrows above 8; 4K DLSS finals
  consecutive / 16 apart mean 0.026-0.029, nothing above 8; same-jitter input 96 % bit-identical; 2 mode lines, top rung held.

- [measured] The 2026-12-09 session in which the upscalers were swapped (`work\logs\play-1796870466.log`, hot switches at
  84 s bilinear, 172 s taau, 246 s dlss; before issue 0035): DLSS ran in `Quality, 3648x2052 -> 3840x2160 (input range
  1920x1080 .. 3840x2160)`, and the periodic lines show the game's input moving between 3648x2052 and 3840x2160 (90-122 s
  vs 138 s on). The game's dynamic-resolution ladder was live then; a DLSS input-range mode logs no line per size step, so
  those steps are invisible in the log apart from the 1800-evaluation lines.

**Run D** `...\runs\20261214-011141` (PASS; `-Set xc1de.dynamic_res=console,xc1de.trace_dynres=1`: the game's ladder left
alone, as before 0035). Same battlefield pause; 41 shots 10 frames apart while paused, then one 5 s later.
- [measured] The ladder keeps stepping while paused: `dynres: level` 0 -> 1 -> 2 -> 3 -> 1 -> 0 ... every 0.2-3 s
  (186.27, 186.32, 186.49, 189.60, 191.07, 191.27, 192.13, 192.34 s; pause at 181.27 s).
- [measured] The picture changes at the steps: shot pairs s220->s230 and s240->s250 (just after the 1 -> 2 step at 186.49 s)
  and s400->s_end (across 2 -> 3 -> 1 -> 0) show 0.46-0.58 % of pixels above 8 of 255, p99 3.0-3.7, and every 1/64 tile of
  the picture moves (tile min 0.04-0.06, against 0.01 between steps). The changed pixels are grass blades, the ground line
  and the wall's glow (crop: the edges and thin detail re-resolve at the new input size): a pulse on the still scene.
- [measured] Still-picture metric (worst % of pixels above 8 between consecutive shots, the Pause label box x 640-1280,
  y 500-575 of the 1920x1080 shot masked out): run D **0.842**; runs A 0.003, B 0.000, C 0.000.

## Root cause
- [measured] The pulse is the game's dynamic-resolution ladder stepping while the cutscene is paused: with the ladder left
  to the game (run D) every level step changes the DLSS input size, and the paused picture visibly re-resolves (0.5-0.8 % of
  pixels above 8, the whole picture moving a little); with the top rung held (`[xc1de] dynamic_res = auto`, the default since
  issue 0035; runs A-C) the paused picture is still to p99 <= 0.7 of 255, including at 4K before the shot's downscale.
- [measured] The 2026-12-09 session ran with the ladder live (input 3648x2052 <-> 3840x2160 in its periodic lines).
- [measured, rules out] Per-frame noise / dither / animated patterns, grass sway, texture streaming, the GPU reading
  half-rewritten data: the game's DLSS input at the same jitter phase (period 16) is 93-99.8 % bit-identical while paused,
  with motion vectors 0 and no reset. The jitter itself keeps cycling while paused (normal: DLSS/TAAU converge on it).
- [measured] "bilinear is the noisiest" = the jitter shown without history (bilinear: 3D pixels move every frame, p99
  1.3-2.0): expected of that reference mode, not a defect.
- [guess] The "60 fps too" sighting: the ladder stepped at 60 fps as well (0022 saw fewer steps in the field at 60, not
  none in a paused cutscene); `dynamic_res = auto` holds the top rung at every frame rate, so the same fix covers it.
- Not reproduced, so not proven gone: "textures flicker on random background polygons" as a separate effect. In runs A-C no
  region changed; in run D the changes were thin detail at the ladder steps, which may be what was seen.

## Fix
Already on dev: issue 0035 (`[xc1de] dynamic_res = auto`, top rung held while `render_quality` is not `console`). No code
change for this issue. With `render_quality = console` (or `dynamic_res = console`) the ladder is the game's own again and a
paused cutscene pulses at its steps (by design of that setting).

## Regression check
`tests/tt/paused_cutscene_0016.tt` (Event Theater chapter 1, PLUS pause, 41 shots + 1 later, `@log paused0016: paused` / `: end`) and
`tests/tt/paused_cutscene_0016_check.py <run>`: PASS needs 0 ladder steps (`dynres: level` lines between the two script lines; needs
`xc1de.trace_dynres=1`) AND the worst % of pixels > 8 between consecutive shots (Pause label box masked) <= 0.1.
Command: `agent-run.ps1 -Wait 1800 -Seconds 260 -DebugMode -Script tests\tt\paused_cutscene_0016.tt -Set xc1de.fps=120,nvn.present_interval_hz=120,xc1de.trace_dynres=1` (+ `,xc1de.dynamic_res=console` to fail).
Settings off default: reference.ini keys, `xc1de.fps 120`, `nvn.present_interval_hz 120`, `xc1de.trace_dynres 1`, debug on (console run also `xc1de.dynamic_res console`).
- Default (`dynamic_res = auto`, top rung held): `...\runs\20261214-013113`: 0 steps, worst 0.000, PASS.
- Console (game's ladder): `...\runs\20261214-013433`: 10 steps while paused, worst 0.010, FAIL (on the step count).
- Why the step count: the pixel metric alone passed 2 of 3 console runs (`20261214-011753` 0.050, `20261214-012508` 0.006 with 11 steps; only `20261214-011141` failed, 0.525).
  Whether a step shows as changed pixels depends on the scene at that moment; whether the ladder steps at all is the cause and is logged exactly.
All paths under `F:\Games\XB\work\sandbox\paused-shimmer`.

## Diagnostics added
None kept (the script and check are tests; `xc1de.trace_dynres` is an existing key).

## Verify steps
1. Pause a cutscene: the picture stays still.

## History
- 2026-12-09: noted in TODO-XC1DE.md
- 2026-12-11 10:50: converted to an issue (triaged); next action: investigate
- 2026-12-14 00:53: status triaged -> in-progress; branch  -> feature/paused-shimmer
- 2026-12-14 01:20: investigated (4 agent runs A-D, dev 47d2360): paused cutscene still on current dev (reference and user
  settings); the pulse reproduces only with the game's dynres ladder live (run D), fixed by 0035. Next: add the regression
  check (xc1de-feature, small), then the user verifies in game and resolves.
- 2026-12-14 01:30: status in-progress -> fix-ready
- 2026-12-14 01:41: status fix-ready -> verifying
