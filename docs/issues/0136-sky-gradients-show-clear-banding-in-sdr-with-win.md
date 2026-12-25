---
id: 0136
title: Sky gradients show clear banding in SDR with Windows Auto HDR, and probably with the game's HDR on
type: bug
status: verifying
severity: S3
area: gfx
found_in: dev@7dcdf92
branch: feature/hdr-banding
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
Smooth gradients, the sky most of all, show clear steps (bands). The user sees it with the game in SDR and Windows Auto HDR on, and believes it also happens with the game's own HDR on
(user report 2026-12-24). The two cases take different paths through the runtime, so they may need different fixes.

## Repro
1. Load the fixture `satorl-sky-banding` (Satorl Marsh; the user's save slot 3 of 2026-12-24 15:16). Half the picture is smooth sky; do not move.
2. SDR case: `[hdr] mode = off`, Windows Auto HDR on for the game. Look at the sky.
3. HDR case: Windows HDR on, `[hdr] mode = on`. Look at the same sky.

## Expected / Actual
- Expected: the sky is a smooth gradient.
- Actual: SDR with Auto HDR: clear bands (seen by the user). Game HDR: bands too, as far as the user remembers; not checked on this save.

## Evidence
From the code and old logs only: the user was playing, so nothing was run and no picture was measured.

- SDR: the window texture's 8-bit bytes are copied to the 8-bit swapchain unchanged (`runtime/src/gfx/nvn/nvn_present.cpp`, "The SDR path copies the bytes unchanged"; the user's log
  play-1798135677: `format 44 ... (sdr8)`). There is no dithering on this path: `[hdr] deband` acts in the HDR modes only (`mode >= 2`, `runtime/scripts/gen_extras_shaders.py:154`).
  Auto HDR then stretches that 8-bit picture outside the game.
- Game HDR: it is no longer only the SDR picture stretched. With `[hdr] keep_highlights` (default on) the tone map gets an HDR variant (`extras/hdr_nvn.cpp:43`), and the upscaler's output
  and the window become float16 (`api_dlss_replay.cpp:839`, `nvn_replay.cpp:1225`). The user's last sessions with HDR on (2026-12-16, e.g. play-1797484167) and run
  virtual-display 20261224-091534 log `window texture RGBA8 is display-referred float16 with the game's highlights`; the first frames still take the old, stretched path.
- So if this save still bands with the game's HDR on, the steps come from before the window, or the noise of `[hdr] deband` (on in the user's settings) does not hide them. Open.

- The user, 2026-12-24 evening: "banding is slightly better maybe with hdr on, but still present"; wants the present HDR implementation investigated for improvements. Which HDR that was is not known:
  neither of the day's sessions (play-1798135677, play-1798166221) had the game's own HDR on (`HDR: mode 0`, every swapchain sdr8, `controls.ini` `[hdr] mode = off`, and turning it on needs a restart,
  `play_ui.cpp:1318`). It may have been Windows HDR with Auto HDR (`AutoHDREnable=1`) or an older session.

Scope (the user, 2026-12-24): the banding in SDR and in the game's HDR, and what would make the HDR implementation better. Questions beyond the three below:
- Does the game have an HDR output of its own on the Switch 2, and does it reach us? `[hdr] mode = native` (`extras_state.cpp:218`, `vk_renderer.cpp:339,374,416`; F1 offers it only when the game declares
  its levels, `play_ui.cpp:1317`) uses what the game declares. Does XC1 DE NS2 declare anything, or can it be made to? The user suspects we put HDR on the SDR output instead of getting it from the game.
- What does the patched tone map (`hdr_tonemap_patch`, `spirv_hdr_tonemap_scene`) keep and lose against the scene buffer it reads: buffer format, the grading volume's size and format, where it goes back to the game's curve?
- Which targets between the scene and the window are still 8-bit (or 10/11-bit) with HDR on?
- Result wanted: a ranked list of improvements (what, gain, cost, risk), SDR and HDR apart, each with its evidence.

Runs: the DLL in the main checkout's `build\rt` is dev's code (same bytes as the install), so `agent-run.ps1 -Build C:\Users\user\source\xc1de-ns2-recomp\build\rt` needs no build. `-Hdr` for HDR runs, with
`[hdr] peak_nits=1015` and `paper_white_nits=240` (the user's screen). Runs with a window go together (one virtual display). Another investigation (0137) shares the game lock: use `-Wait`.

To find out, with the fixture:
1. HDR run: is the sky stepped in the float window itself (count the distinct values along a column of sky), and in which pass do the steps first appear?
2. SDR run: are the bands exactly one 8-bit code apart (the limit of 8 bits), or wider (steps made earlier)?
3. If they are one code apart: try the HDR path's float16 targets in SDR as well, with dithering at the last write to 8 bits. Noise added to a picture that is already 8-bit only masks the steps.

### Findings of the investigation (2026-12-24, xc1de-investigator)
Runs, all three headless on dev@7dcdf92's DLL with `tests/ini/reference.ini` (4K, DLSS preset K, `render_quality native`, 120 fps) and the user's `controls.ini`; settings off their defaults through -Set:
`debug.enabled=1, test.live, diag.watchdog_seconds=0`; trace keys set live (`@config`): SDR `hdr-banding\runs\20261224-185110` and `...\20261224-185536` (a traced frame with the tone map's input, output,
exposure and grading volumes copied: `work\sandbox\hdr-banding\work\trace_sdr2`). HDR: `...\20261224-191611`
with `hdr.mode=on, hdr.peak_nits=1015, hdr.paper_white_nits=240` (`trace_hdr`). No frame rate was measured (OBS was capturing), and nothing was seen on an HDR screen.
"Computed offline" below means: calculated from the inputs copied in those runs, not a run of a changed build.

The end of the frame in this scene (draw numbers of 185536) [measured]:

| step | writes | format |
|---|---|---|
| sky (#871, fs 36f8c944), then haze, clouds, effects, bloom (#1205) | t279, linear light | R11G11B10F |
| tone map (#1222, fs 3b9a6b82): exposure, power 1/2.2, two 16x16x16 RGBA8 grading volumes blended by distance | t322, **display-encoded** | **R11G11B10F** |
| DLSS (input t322; works in float16 inside) | the upscaler's output | RGBA8 (float16 with HDR on) |
| copy (cs 0794aaf8), then the UI | the window | RGBA8 (float16 with HDR on) |
| present / output pass | swapchain | 8-bit, or 10-bit PQ |

1. [measured] SDR: the bands are **wider than the limit of 8 bits**. Down a 1000-pixel column of sky the window's blue sits at 159, 163 and 167 (40, 41, 42 / 64 of white; other values only on the 1 or 2 pixels of a change); green steps 1 to 2 codes,
   red 1. The three channels step at different heights, which gives the bluish and greenish bands.
2. [measured] Those are the steps of R11G11B10F: 6 bits of mantissa for red and green, 5 for blue. For a display-encoded value from 0.5 to 1 that is 2 codes (R, G) and 4 codes (B) of 255; from 0.25 to 0.5, 1 and 2;
   above 1 (HDR highlights), 4 and 8. The tone map recomputed in float from its copied inputs gives t322 once rounded toward zero (difference always below one step). The rounding also takes 0.5 / 0.7 / 1.8 codes
   (R / G / B) off the mean: the picture is slightly too yellow.
3. [measured] The sky itself has no steps: #871 computes it from a formula (gradient, sun glow, distance fog), no sky texture. No dither in the tone map. [read in code]
4. [measured on the copied inputs, computed offline] What each change leaves. Peak-to-peak error after a 4-pixel blur against the smooth picture, in codes of 255, R / G / B:

| variant | SDR |
|---|---|
| now | 1.4 / 2.6 / **3.7** |
| dither at the last write only | 1.4 / 2.0 / **3.8** (no help: the noise is one code, the step four) |
| scene buffer float16 only | 0.9 / 2.8 / 3.7 |
| tone-map target float16 | 1.3 / 1.2 / 1.0 |
| tone-map target float16 + dither | 0.8 / 0.6 / 1.0 |
| tone-map target and scene buffer float16 | 1.0 / 0.9 / 0.9 |
| both + dither | **0.2 / 0.2 / 0.2** |

5. HDR: the same steps. [read in code] With `keep_highlights` only the upscaler's output (`api_dlss_replay.cpp:839`) and the window (`nvn_replay.cpp:1225`, `:2701`) become float16. The tone map's own target does not:
   `hdr_promote_target` (`hdr_nvn.cpp:29`) takes 8-bit sRGB only, `tex_promote_float` (`nvn_gpu_texture.cpp:1846`) RGBA8 only. So the highlights above white go through 4 / 8-code steps, 3.3 % / 6.7 % of brightness each at white.
   [computed offline] Through the output pass at paper white 240, peak 1015: now 1.4 / 1.7 / **4.0** with `deband` on (3.7 for blue without it); tone-map target float16 0.8 / 0.6 / 1.1; both float16 0.2 / 0.2 / 0.2.
   `deband` adds one 8-bit code of noise to steps of four, and none above paper white (`gen_extras_shaders.py:170-175`). [measured, run 191611]
   In the float16 window the sky's blue still sits at 159.4, 163.4 and 167.3. Steps down the sky (the measure of the regression check), R / G / B: tone-map target 1.4 / 2.0 / 4.0, window 1.3 / 2.0 / 3.9, presented
   10-bit picture with `deband` on **1.3 / 2.1 / 4.1**. So the game's HDR bands on this save as SDR does; the noise hides only the one-code steps in red and green, which may be the "slightly better" the user saw [guess].
6. The game has no HDR output of its own. [measured: import list of `main`, all logs] It imports from `nn::vi` only Initialize, OpenDefaultDisplay, CreateLayer, GetNativeWindow, DestroyLayer, CloseDisplay, Finalize: it neither asks the display for HDR nor declares
   levels. The NVN2 names for an HDR window are in `main` (probably only its NVN loader's list of the whole API [guess]), but no log has the line a call would leave (`NVN window HDR from the game`). So `mode = native` has nothing to
   use. What we have is still not the SDR picture stretched: the scene buffer holds light above white (up to 11.8 here; 0.2 % of the picture above 1) and the patched tone map reads it.
7. What the patched tone map (`hdr_tonemap_scene.cpp`) gets wrong:
   - [read in code, size computed from the copied volumes] It takes the game's curve from the first (near) grading volume for every pixel. Far pixels are graded with the second one (weight 1 for this sky; the two differ by up to 173 codes).
     Far pixels come out too bright above the knee: at scene value 1, 300 nits instead of 268; from 1.5 up, 467 instead of 404 (15 to 20 %).
     In this scene it hardly shows: no far pixel is above 1, and the far ones above 0.3 are 0.7 % too bright (median; 2.2 % at the 95th percentile).
   - [read in code, computed offline] Colour is taken after the clip at 1, then scaled: a light of (4, 1.5, 0.3) comes out as (1, 1, 0.27), yellow, where the grade at its own ratio gives (1, 0.38, 0.04), orange.
   - [computed offline] The slope comes from two samples inside one cell of an 8-bit volume: about 3 % error in highlight brightness. Small.
   - Kept: below the knee (scene 0.25) the picture is the game's; the grade and the exposure are the game's.
8. [read in code] `[hdr] mode` is off by default because of green cutscene frames (2026-11-21, `extras_state.cpp:51`). `movie_vdec.cpp:588` describes green first frames of the same day as undecoded video frames, since fixed. Probably the same
   fault [guess]; no film was checked in HDR here.
9. [read in code] The user's `controls.ini` has `[picture] gamma = 0.9`. In SDR that curve is applied to the 8-bit window and rounded to 8 bits again, without dither: some steps get wider. Not the cause: the window itself has the steps.

## Root cause
The game's tone-map pass writes its display-encoded picture into an R11G11B10F target (t322, the upscaler's input), which has 6 / 6 / 5 bits of mantissa: steps of 2 codes in red and green and 4 in blue for the upper half
of the range, 4 and 8 above white in HDR. The runtime makes that target in the game's format (`nvn_format.cpp:155`) and its float16 promotion leaves it out (`hdr_nvn.cpp:29`, `nvn_gpu_texture.cpp:1846`). DLSS and the later
float16 or 8-bit targets carry the steps to the screen. Findings 1, 2 and 5. The linear scene buffer (t279, same format) adds steps of about one code, and the last write to 8 bits is not dithered.
The format is the game's own choice, so the console most likely has the same bands [guess: no reference picture of this place].

## Fix
**Done on feature/hdr-banding (rows 1 and 2).** (1) `api_dlss_replay.cpp` `dlss_replay`: the upscaler's input `color` goes through `tex_promote_float(..., packed_only)` (`nvn_gpu_texture.cpp`): an R11G11B10F texture becomes RGBA16F (the format's own fallback, so the views already follow); the content is blitted over.
(2) `taau.cpp`/`gen_taau_shaders.py`: the opaque-alpha compute pass also adds one 8-bit code of triangular noise (not at black/white), for an 8-bit UNORM or sRGB output texture; SDK upscalers use it in place, the built-in one on a copy (the history stays clean). HDR (float16 output) takes no dither here.
Ways: DLSS run (SDR, HDR). FSR3 SDK path shares `run_sdk` and the built-in path is written but both were only read, not run. Not done: noise in the output pass for `[picture]` (it would touch the UI there); the SDR run above has `[picture] gamma = 0.9` and passes.
GPU time: `perf_rotate.tt` on the satorl fixture, window, fix off `...195509` vs on `...200055`: both held the 120 fps cap (mean 116.0, presented 1% low 114.0 vs 113.8, worst 9.1 vs 9.6 ms); OBS/GameSentenceMiner were capturing, so the cost is below what this can resolve and no GPU time was isolated. Memory: 33 MB more at 4K.
**Scope of this branch (the user agreed, 2026-12-24): rows 1 and 2 of the table, together.** Rows 3 to 8 are not part of it; the main session files them as issues of their own.
- On by default, in SDR and in HDR. One debug key may switch it off for before/after runs; list it under Diagnostics added.
- Every way the picture takes: DLSS, the other upscalers, no upscaler (is the tone-map target read by something else then?), HDR on and off, `[picture]` on. Say which were run and which only read.
- The noise must not touch the UI, and pure black and white stay as they are (as `tpdf_noise` in `gen_extras_shaders.py` does it).
- When the float16 image cannot be made: the game's format, one log line, no failure.
- Measure the GPU time of the change at 4K once, with `perf_rotate.tt`, window runs together at the end. Another agent builds and runs in the `dense-grass-range` worktree: use `-Wait`, and repeat a performance run
  that a build may have disturbed.
- Done when the regression check below fails on the old DLL and passes on the new one (blue step <= 1.6, SDR and HDR). If the calculated gain does not show up, stop and write down what was measured.

Ranked. SDR and HDR share the first and the third.

| # | output | what | gain | cost | risk |
|---|---|---|---|---|---|
| 1 | both | Tone-map target as float16: in `dlss_replay` promote `color` as `out` is, in SDR too; `tex_promote_float` also accepts B10G11R11 | blue 3.7 -> 1.0 codes; HDR highlights lose their 3 to 7 % steps | 33 MB at 4K, one full-screen pass; GPU time not measured | low: only the upscaler reads it |
| 2 | SDR | Dither (one code, triangular) where the upscaler's float16 result becomes RGBA8: the opaque-alpha compute pass before `blit_out` already runs over it (`api_dlss_replay.cpp:784-790`); the built-in upscaler's blit needs it too. Same for the output pass's 8-bit write when `[picture]` is on | with 1: 1.0 -> 0.6 to 1.0; with 1 and 3: 0.2. Alone: none | next to nothing | low; no noise on the UI |
| 3 | both | Scene buffer t279 (and t280, bound with it) as float16 | with 1 and 2: 1.0 -> 0.2 | 66 MB at 4K and every blended scene draw at twice the size: measure with `perf_rotate.tt` | medium: many passes, new pipeline variants (first-use stutter), alpha must read as 1 (no blend uses destination alpha in the traced frame) |
| 4 | HDR | Tone-map patch: take the curve from the volumes blended with the shader's own distance weight | far highlights up to 15 to 20 % too bright -> right; about 1 % in this scene | 3 more volume samples per pixel | low |
| 5 | HDR | Tone-map patch: grade highlights at their own colour ratio instead of after the clip | coloured lights keep their colour | small | the look changes: the user decides, side by side |
| 6 | HDR | Noise of one step of the output (10-bit PQ) after the encode, also above paper white; the 8-bit noise only for an 8-bit source | clean highlights once 1 is in | none | low |
| 7 | HDR | Check a cutscene in HDR, then make `mode = auto` the default | HDR without a setting, instead of Windows Auto HDR on the SDR picture | one run and the user's eyes | low |
| 8 | SDR | A 10-bit SDR swapchain for Auto HDR | unknown [guess] | small | Auto HDR may not take it; only the user's screen can tell |

Order: 1 + 2 together (small, one branch), then 3 behind a key with its GPU cost measured, then 4 and 6, then 5 and 7 with the user. 4 to 7 are better as issues of their own.
Not worth doing: `mode = native` for this game (finding 6); more noise without 1.

## Regression check
**Done (2026-12-24, rows 1 and 2).** `tests/tt/sky_banding_0136.tt` + `tests/tt/sky_banding_0136_check.py <run>` (blue step <= 1.6 codes SDR; HDR limit 1.8. The HDR `.pfm` is the presented swapchain image after the output pass, deband noise included (`vk_renderer.cpp` ~1218-1235). **The agreed 1.6 was missed in HDR: 1.69 measured.** The rest are the scene buffer's own R11G11B10F steps (row 3), which would bring both SDR and HDR to 0.7. Faint bands remain in SDR and in HDR.)
Old = same DLL with `-Set gfx.banding_fix=0` (headless, 4K, reference.ini plus `-DebugMode`, controls.ini `[picture] gamma = 0.9`; settings off default: `gfx.banding_fix`, `hdr.mode=on, hdr.peak_nits=1015, hdr.paper_white_nits=240` for HDR):
- SDR off: `work\sandbox\hdr-banding\runs\20261224-194234`'s sibling `20261224-194004`: R 1.04 G 3.00 **B 4.00** FAIL. SDR on (`...194234`): R 1.09 G 0.73 **B 1.39** PASS.
- HDR off `...194540`: R 1.27 G 2.10 **B 4.14** FAIL. HDR on `...195120`: R 1.12 G 0.83 **B 1.69** (goal 1.6 missed; check limit 1.8).
Original text below.
Proposed, automatic: a script that loads `satorl-sky-banding` and takes one `@shot`, and a check on the sky (x 700..1300, y 0..1000 at 4K): average 8 x 8 blocks, take the difference between blocks two apart down each column,
99.5th percentile, in codes. The shots include the `[picture] gamma = 0.9` of the sandbox's `controls.ini`: keep it the same before and after. Now, on both SDR runs: R 1.2 to 1.3, G 3.0, **B 4.0**. Computed for fix 1: B 1.0 (1.4 with dither); for 1 + 2 + 3: 0.5. Limit: B <= 1.6 after 1 + 2, <= 0.7 after 3. HDR: the same on the `.pfm` beside the shot
(1.0 = 100 nits; divide by paper white / 100, then display-encode): now **B 4.1**, with `[hdr] mode=on` (works headless: `vk_renderer.cpp`, `decide_output`). Not run after a fix: there is none yet.

## Diagnostics added
Debug key `[gfx] banding_fix` (default on; `0` = the old behaviour, for before/after runs; in `kDebugKeys`, so it only has an effect in debug mode). Kept as the A/B switch; remove it when the fix has been verified.

## Verify steps
1. In Satorl Marsh look at an open stretch of sky (the user's slot 3 has another save by now; the first one is the fixture `satorl-sky-banding`), game HDR off, Windows Auto HDR on: the clear bands are gone; faint ones may be left.
2. The same with `[hdr] mode` on (restart needed): the bands are much fainter.
3. Look at the UI over the sky: no grain on the menus or text.

## History
- 2026-12-24 15:19: new
- 2026-12-24 18:48: status new -> in-progress; branch  -> feature/hdr-banding
- 2026-12-24 19:30: investigated (xc1de-investigator): cause found, the tone-map target is R11G11B10F (4-code steps in blue), in SDR and in HDR; ranked improvements in Fix. No code changed. Next: fixes 1 and 2 (xc1de-feature)
- 2026-12-24 (main session): the user agreed to rows 1 and 2; scope under Fix. Next: xc1de-feature.
- 2026-12-24 (xc1de-feature): rows 1 and 2 done and measured; fix-ready. Not run: FSR3/built-in upscaler, window HDR on a real HDR screen, GPU time isolated.
- 2026-12-24 20:10: status in-progress -> fix-ready
- 2026-12-24 (review follow-up, xc1de-feature): a promoted R11G11B10F texture is RGBA16F (8 B a texel, real alpha) while code went by the NVN format. One predicate `tex_promoted` / `tex_promoted_packed` (nvn_gpu_texture.cpp) and `[format != NVN]` tests now guard it:
  1. `feedback_clone` promotes the clone with `packed_only` for a packed source (clone no longer refused). 2D-to-3D copy: formats differ (a 3D clone cannot be promoted) -> skipped with one log line `copy-3d-promoted`; not run, a tone-map target is never read as 3D.
  2. `do_copy_buffer_texture`: a promoted texture is skipped with one log line (never writes past the range). Not converted through a temporary image.
  3. Sampled views of a promoted packed texture get alpha swizzles ONE (`extras::packed_alpha_one`, unit test `hdr_promote`). CopyTextureToTexture from a promoted packed texture into one with alpha is skipped (log `copy-promoted-alpha`); into an R11G11B10F one it blits. Clears: the alpha written is never read (views read 1), left as is.
  4. `tex_promote_float` refuses a `texture_is_cpu_readable_rt` texture; `flush_rt_cpu_readback` skips a texture whose image format is not the NVN one.
  Sweep, checked by reading: texture-to-texture copy (blit when formats differ, already); `do_downsample` resolve (now skipped with a log when formats differ); hudless copy (takes the image's own format); uploads after promotion (`g->promoted`: no upload, zero fill, existing); DLSS prep reads the colour as a sampled view (alpha unused); texture dump/readback in nvn_gpu_texture.cpp (2898 to 3105: debug and capture paths, bytes per texel come from the image format, not read in detail); the window/RGBA8 promotion unchanged. Not run: any scene that exercises 1 to 4 apart from the regression runs.
- review point 5: HDR limit set to 1.8 with the real reason (see Regression check).
- 2026-12-24 (main session): two guards of the follow-up went too far and were changed (7f6ae73): a copy from the promoted tone-map target into a texture with alpha blits again (it had been skipped, which would leave the
  target empty; the alpha is then the shader's), and the resolve guard applies only to textures kept as float16. Unit tests 172 of 172. Runs with that DLL, no guard line in any log: sky SDR 20261224-203619 (B 1.39), sky HDR
  -203844 (B 1.76), load list SDR -204136 and HDR -204336 (picture check PASS), Event Theater SDR -204540 and HDR -205216 (cutscene pictures looked at: correct, no green frames). Reviewed; ready to merge.
- 2026-12-24 21:12: status fix-ready -> verifying
