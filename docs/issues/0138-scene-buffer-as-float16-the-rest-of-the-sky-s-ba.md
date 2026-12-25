---
id: 0138
title: Scene buffer as float16: the rest of the sky's bands, in SDR and HDR
type: feature
status: verifying
severity: S4
area: gfx
found_in: dev@7dcdf92
branch: feature/scene-float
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
After 0136 faint bands remain in smooth skies: steps of about one to two codes of 255. They come from the linear scene buffer (t279, and t280 bound with it), which is R11G11B10F like the tone-map target was. Row 3 of the table in 0136.

## Repro
1.

## Expected / Actual
- Expected: no visible steps, SDR and HDR.
- Actual (dev 360ca93): blue step 1.39 to 1.41 codes in SDR, 1.69 to 1.76 in HDR (goal 1.6, missed in HDR).

## Evidence
- 0136, Evidence 4 and 5: computed offline, with the scene buffer in float16 as well the error falls from about 1.0 to 0.2 codes.
- Cost, not measured: 66 MB at 4K, every blended scene draw at twice the size.
- Risks: new pipeline variants (first-use stutter); alpha must read as 1 (`tex_promoted_packed`, `packed_alpha_one` from 0136); every user of the buffer's NVN format.

## Root cause
The linear scene buffer is the game's R11G11B10F texture (6/6/5 bit mantissa); its steps (about one code of 255 after the tone map) remain after 0136. Not a defect of the code: the game's own format.

## Fix
1. Behind a key, off by default; measure GPU time with `perf_rotate.tt` at 4K, nothing else building or running.
2. Default on only if the cost is small; the user decides otherwise.

**Decided by the user, 2026-12-25: on by default.** `[gfx] scene_float = 0` (with `[debug] enabled = 1`) turns it off. The scope and the notes below were written while the default was off.

**Scope (main session, 2026-12-25): build it behind a key, off by default, and measure the cost. The default stays off: the user decides with the numbers.** Read 0136 first (Evidence 1 to 5, the table's row 3, "Done", the review
follow-up in its History): this is the same mechanism on another texture.
1. Key `[gfx] scene_float` (0 / 1, default 0), read at start; a debug key (`kDebugKeys`, `config/keys.tsv`, `key-docs.tsv`); no menu entry. With 0 nothing may change: same images, formats and pipelines as dev.
2. With 1 the linear scene buffer (`t279` in 0136's trace, R11G11B10F, render size) and what is bound with it (`t280`) are float16, through `tex_promote_float(..., packed_only = true)` (`nvn_gpu_texture.cpp:1853`). Find them by role (the
   scene colour the game's tone map samples, recognised as `hdr_tonemap_scene.cpp` / `api_dlss_replay.cpp:852` recognise theirs), never by number. Say in the issue how they are found, in SDR and HDR, and after a change of resolution.
   A buffer promoted in the middle of a frame loses that frame's content: promote where the image is about to be cleared or fully written, or keep the content.
3. Go through every use of them for code that goes by the NVN format, as in 0136's follow-up: attachments and pipeline formats, blends that read destination alpha, load / clear, copies, resolves, feedback clones, storage images,
   CPU readback, aliasing (other textures on the same memory), DLSS and FSR inputs. Existing guards skip a copy with a log line: for the scene buffer a skipped copy is a broken picture, so list every such line seen in the runs.
4. Runs, off and on: `sky_banding_0136.tt` in SDR and HDR with its check (goal here: blue step 0.7); the Event Theater script (cutscene, pictures looked at); `gaur-plain` and `glowing-tendrils` pictures; no new `W` / `E` lines.
5. Cost: `perf_rotate.tt` with `-Window -DisplayMode 3840x2160@120`, `xc1de.fps=120`, on `gaur-plain` and `satorl-sky-banding`, off / on / off / on, nothing building; mean, 1% low, `gpuWait` and the GPU time of the frame if the
   runtime has it. If every run sits at the 120 fps cap, say so and repeat at `[am] resolution` as high as the GPU needs to fall below it. Memory use off / on. Count new pipelines on the first visit (first-use stutter) off / on.
6. Unit test for the promotion of an attachment that is blended into and sampled afterwards (`tests/gfx/test_hdr_promote.cpp`).
7. Out of bounds: the tone map's curve and colours (0139), the default of `[hdr] mode` (0140), 0136's own fix, menus.

## Implementation (xc1de-feature, 2026-12-25)
Key `[gfx] scene_float` (default 0, debug key: needs `[debug] enabled = 1`; `keys.tsv`, `key-docs.tsv`, `kDebugKeys`). With 0 the new code is one cached bool: nothing else changes.
- Found by role (`nvn_replay.cpp`, `scene_float_for_draw`, called from `scene_upscale_for_draw`): at a draw whose fragment shader is the game's tone map (`hdr_is_tonemap`, structural match, the same in SDR and HDR, no texture number), every 2D R11G11B10F texture it samples goes through `tex_promote_float(..., packed_only = true)` after `end_pass()`. A texture made after a change of resolution is found the same way at its first tone-map draw. The promotion blits the content over (that one frame keeps the 11-bit content; every later frame is written as float16 from the start), so nothing is lost mid-frame.
- Blends that read destination alpha on a promoted packed attachment (`build_key`): DST_ALPHA -> ONE, ONE_MINUS_DST_ALPHA -> ZERO (`extras::packed_dst_alpha_one`), because the NVN format has no alpha and the float16 image holds whatever was written. Only with the key on. Views read alpha as 1 already (0136).
- Which textures: log lines `texture 279: R11G11B10F 3840x2160 now float16 (the scene buffer)` at 5 s and `texture 2428: R11G11B10F 1920x1080 ...` later (a second packed texture the tone map samples, half size; not the bloom: the game creates it together with a second upscaler input, in one function (`0x71006ed9d0`), so the scene buffer of a second, small view). I did not establish which of the two is "t280"; the 0136 trace numbers were not available here.
- Guard lines (0136's `copy-promoted-alpha`, `copy-3d-promoted`, resolve / buffer-copy skips): none in any of the runs below. Existing guards by reading (0136 follow-up sweep) cover copies, resolves, readback, feedback clones; storage images / aliasing / FSR inputs: not exercised, read only.

**Review (main session, 2026-12-25, medium): six findings, fixed in 2beb558 or answered by a measurement.** None was seen in a run.
- A texture is promoted only when the GPU renders it, after 8 draws of the tone map that sampled it (`tex_scene_float_ready`), and never once it was used as a storage image, in a resolve, in a copy to or from a buffer or in a copy into a texture with
  alpha (`tex_note_packed_use`; each logs one line). Before, such a use after the promotion was skipped or carried the shader's alpha. No such line in any run: neither texture is used that way in the scenes run.
- Storage views keep the identity swizzle (`ViewRequest::storage`). This holds with the key off too, for 0136's promoted textures; none is bound as storage in the runs. The `copy-promoted-alpha` line now also comes when both images are RGBA16F.
- `SRC_ALPHA_SATURATE` reads destination alpha as 1 too (stored alpha in the scene buffer is 1 to 7).
- Negative values, which R11G11B10F cannot store, would be NaN in the tone map's power 1/2.2. Measured: none. Smallest colour value 0.00027, over 22 traced frames (two each in `satorl-sky-banding`, `gaur-plain`, `glowing-tendrils`, `film-0027`, 14 in the
  opening cutscene); no blend into the buffer subtracts. The code does not clamp: if black or flickering pixels are ever seen with the key on, look here first. Not traced: battles, the second small view.

## Regression check
`sky_banding_0136_check.py` with the limit 0.7 for SDR and HDR (0136, Regression check). Since the default is on, the script's limit is 0.7 for both (it was 0136's 1.6 / 1.8), so a run with `gfx.scene_float=0` fails it.
Satorl fixture, headless 4K, `-DebugMode`, settings off default: `gfx.scene_float` (and for HDR `hdr.mode=on, hdr.peak_nits=1015, hdr.paper_white_nits=240`; `xc1de.fps=120`).
- SDR off `work\sandbox\scene-float\runs\20261225-010146`: R 1.23 G 0.84 **B 1.44**. SDR on `...010411`: R 0.50 G 0.53 **B 0.38** (goal 0.7 met).
- HDR off `...010803`: R 1.18 G 0.80 **B 1.67**. HDR on `...011030`: R 0.57 G 0.48 **B 0.48** (goal met).
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
`[gfx] scene_float`: the feature's own switch (debug, default on), kept as an A/B switch like `[gfx] banding_fix`. No other probes.

## Measurements
All with the OBS / GameSentenceMiner capture running (agent-run warned): frame pacing and the numbers are not clean. Runs `...20261225-012911` to `-015240`, `perf_rotate.tt`, `-Window -DisplayMode 3840x2160@120`, `xc1de.fps=120`, `am.resolution` 3840x2160 (the ini), order off/on/off/on per fixture.
- 4K: every run sits at the 120 fps cap (mean 116.0 in all 8; presented 1% low 114.4 to 115.3 off and on alike; the limiter's wait p1, the GPU headroom: gaur-plain off 4.29 / 4.31 ms, on 4.26 / 4.07; satorl off 3.94 / 4.06, on 3.86 / 3.79). So at 4K the cost is below about 0.2 ms a frame, inside the noise.
- 8K render size (`am.resolution=7680x4320`, satorl, runs `20261225-015757`, `-020102`, `-020432`, `-020801`; off/on/off/on): mean fps off 100.9 / 101.4, on 97.8 / 98.2; arrival 1% low off 87.3 / 89.4, on 86.4 / 86.3. That is about 0.3 ms a frame more (9.9 -> 10.2 ms, about 3 %) at 4 times the 4K pixels, so about 0.08 ms at 4K by scaling [guess].
- GPU time of the frame itself: the runtime has no per-frame GPU time here that I used; `gpuWait` not extracted.
- Memory (`nvn.pool: vram` lines, one sample each): 4957 / 5001 / 4993 / 5427 MiB (gaur off, off; satorl off) vs 5030 / 5482 / 5022 / 5160 (on): scatter of 400 MB between runs hides the expected ~66 MB. Not resolved.
- Pipelines on the first visit: the first on-run of each fixture logged `draws deferred 3 (14)` and `14 (14)` (linked at the draw, cache cold), later on-runs and all off-runs 0 / 0: about 14 new pipeline variants once (first-use stutter; the 10 s windows measured were not in it, the shader cache then keeps them).
- Pictures looked at (on): Event Theater cutscene 240 s SDR `...011427` and HDR `...012039` (correct, no green, no missing glow), a water-effect scene (180 s) SDR, gaur-plain `end.png` of `...013903` (correct). glowing-tendrils: not run. Warnings: off and on differ only by hitch lines; errors 1 (the known Streamline line) in both.
- Unit tests: `hdr_promote` 3 of 3 (new: `blend_dst_alpha_reads_one`); full suite 171 of 172, `gfx_limiter` timing test failed while another build ran and passes alone (14 of 14).

With the review fixes (2beb558), key on, runs in `F:\Games\XB\work\sandbox\scene-float\runs`:
- Sky, blue step: SDR 0.36 (`20261225-025250`), HDR 0.45 (`-025522`). Built-in upscaler, before the fixes: 1.38 off, 0.36 on (`-022559`, `-022845`). FSR: not tested, its DLLs are not in the install (`fsr3` falls back to the built-in one).
- Pictures off / on: `glowing-tendrils` (`-021501` / `-021732`, before the fixes) equal but for movement; opening cutscene (`-025848` / `-024736`) equal at 14 points, and as a strip around its fade to black (`-030356` / `-030802`).
- Negative values: `-023355`, `-023648`, `-024002`, `-024317`, `-024736` (scripts `tests/tt/scene_float_trace_0138.tt`, `scene_float_cutscene_0138.tt`). Unit tests 172 of 172, `check.ps1` ok. The frame rates above were not measured again.

## Verify steps
1. Nothing to set: it is on by default.
2. In Satorl Marsh look at open sky (SDR, then `[hdr] mode = on`): the faint bands left after 0136 should be gone.
3. Play a few minutes (field, a cutscene): no wrong colours, no flicker, no missing glow; frame rate as before.
4. Fight a few battles: no black or flickering pixels (battles were not traced for negative values). If there are any: `[debug] enabled = 1`, `[gfx] scene_float = 0`, restart, and say so here.

## History
- 2026-12-24 21:09: new
- 2026-12-25 (main session): scope written under Fix; behind a key, off by default. Next: xc1de-feature.
- 2026-12-25 00:51: status new -> in-progress; branch  -> feature/scene-float
- 2026-12-25 (xc1de-feature): built behind `[gfx] scene_float` (default off), measured (Implementation, Measurements). Left unmeasured: GPU time of the frame, a clean memory delta, glowing-tendrils picture, FSR / built-in upscaler inputs.
- 2026-12-25 02:13: status in-progress -> fix-ready
- 2026-12-25 (main session): reviewed, fixed (2beb558), runs repeated (Review, Measurements). Ready to merge; the user decides about the default. Recommended: on, since the cost at 4K is not measurable.
- 2026-12-25 (main session): the user decided: on by default, merge, install. Default changed (398330c), the sky check's limit is 0.7 codes: it fails the recorded off runs (1.44, 1.67) and passes the on runs. Run with no key set (`20261225-075715`): blue step 0.38, both scene buffers promoted, no guard lines.
- 2026-12-25 08:00: status fix-ready -> verifying
- 2026-12-25 08:00 (main session): merged (45a703b) and installed; the user verifies.
