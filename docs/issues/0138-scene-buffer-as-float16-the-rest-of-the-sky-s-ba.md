---
id: 0138
title: Scene buffer as float16: the rest of the sky's bands, in SDR and HDR
type: feature
status: in-progress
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
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
1. Behind a key, off by default; measure GPU time with `perf_rotate.tt` at 4K, nothing else building or running.
2. Default on only if the cost is small; the user decides otherwise.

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

## Regression check
`sky_banding_0136_check.py` with the limit 0.7 for SDR and HDR (0136, Regression check).
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-24 21:09: new
- 2026-12-25 (main session): scope written under Fix; behind a key, off by default. Next: xc1de-feature.
- 2026-12-25 00:51: status new -> in-progress; branch  -> feature/scene-float
