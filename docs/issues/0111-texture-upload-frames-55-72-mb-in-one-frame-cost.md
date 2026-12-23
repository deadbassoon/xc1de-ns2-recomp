---
id: 0111
title: Texture-upload frames: 55-72 MB in one frame costs the render thread 14-21 ms (Gaur Plain cut at 143 s, area entries)
type: bug
status: verifying
severity: S3
area: fps
found_in: dev@eb9897d
branch: feature/texprep-color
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
From the 0106 survey (ranked item 5) and the 0110 investigation. Some frames carry a burst of texture uploads that the render thread
does inline: 61 MB of texture uploads (14 ms) plus 44 MB of pool mirror in the Gaur Plain cutscene's cut frame at 143.35 s (0106 run R6;
the frame is 22-28 ms in every run, at grass distance 1 too, so it is not grass: 0110 runs R7 / R8), and 72 MB / 18 ms at area entry
(0106 runs R1 / R3). ~4.4 GB/s suggests the cost is a plain copy, not untiling. Existing knobs: `[nvn] tex_preupload_kb` 4096,
`tex_preupload_max` 12.
Next (investigate): what the render thread does with those bytes (copy into staging, untile/swizzle, format conversion, a GPU wait),
whether the data is ready earlier (the guest writes it frames before it is used?) so it could be staged off-thread or spread, and what
the pool mirror's 44 MB are. Evidence: `F:\Games\XB\work\sandbox\perf-round2\runs` (0106 R1, R3, R6), `...\cut-stall\runs` (0110 R7, R8),
profiles `F:\Games\XB\work\prof\r2-*`, `c110-*`. Repro script: `tests/tt/cutscene_perf.tt` on the cutscene-glitch fixture.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence
Investigation 2026-12-18 (xc1de-investigator), part 1: the existing runs, no new run.
- Two bursts in the Gaur Plain cutscene, in every run [measured, hitch lines]: log t~140.7 s (frame 15626 in R6; 38-48 MB, 88-97
  textures, uploads 10.8-13.1 ms, frame 30 ms) and log t~147.8 s (frame 16446; 55-66 MB, 61-68 textures, uploads 13.9-14.9 ms, frame
  28-32 ms). The frame csv numbers the frames like the hitch line: frame 16446 = csv 143.35 s (23.8 ms start interval), frame 15626 =
  csv 136.26 s (25.4 ms; before the 0106 csv window). Area entry (R3 `perf-round2\runs\20261218-155613`): 312 textures, 72.6 MB,
  uploads 18.3 ms, 51.6 ms frame.
- `pool_mirror_chunks_mb +44` appears in R6's line of frame 16446 only (R5, R7, R8: none at that frame) [measured]: it counts
  device-local pool-mirror chunks created (`nvn_gpu_pool.cpp:1430`, `g_st_chunk_bytes_made`), not bytes copied; incidental, not
  the cost of this frame.
- R6 trace `work\prof\r2-cutscene-g1.trace`, render thread in the two burst frames [measured]:
  | frame | replay | tex.ensure (n, total) | of it tex.prepare on the render thread | tex.create | tex.preupload |
  |---|---|---|---|---|---|
  | 15626 | 23.0 ms | 33, 10.0 ms | 3 x 1.1-1.45 ms = 3.9 ms (ids 11439, 11327, 11329) | 3, 4.1 ms | 0.74 ms |
  | 16446 | 23.6 ms | 45, 13.6 ms | 3 x 1.3-1.45 ms = 4.1 ms (ids 14316, 14295, 14804) | 4, 0.3 ms | 0.52 ms |
  The other ~40 `tex.ensure` are 0.03-0.44 ms each (most 0.08 or 0.27-0.32 ms): uploads of finished background results (`take`).
  Every texture the render thread prepared itself had **no** background job anywhere in the trace (no `tex.prep.job` with its id)
  and was created (`tex.create`) in the same frame. 563 jobs ran in the 3 s before frame 16446 (0-2.9 s ahead, 111 ms in all), so
  the data of the job-prepared textures was ready long before the frame; only the hand-over is on the render thread.
  Each render-thread prepare costs a further ~0.7 ms inside `tex.ensure` after `tex.prepare` ends (staging copy + the loop below).
- Stall stacks (`r2-cutscene-g1.trace.stacks`): the samples taken in both bursts (16-17 ms into the frame) have the render thread at
  `tex_ensure_current+0xdce` and `+0xdff` (from `prepare_textures`, i.e. at a draw, not in the pre-upload) [measured]. Disassembly
  of that DLL (`work\sandbox\cut-stall\xc1de_rt.dll`, fd2f70d, RVA 0x293774-0x2937cc) [read in code]: the inlined loop
  `for (i < min(size, 1 MiB)) nz += prep.data[i] != 0` of `nvn_gpu_texture.cpp:2280` (the texdump history line's "nonzero" count),
  compiled to 4 bytes per iteration with two 16-bit loads and 64-bit lane accumulators (~1 cycle a byte: ~0.2-0.25 ms per MiB). It
  runs on every upload whose data did not come staged (background results under `[nvn] tex_prep_stage_kb` 1024, and every render-
  thread prepare), always, although its only reader is the F11 texdump (`nvn_gpu_texture.cpp:2961`).
- What else `tex_ensure_current` does per background result [read in code, `nvn_gpu_texture.cpp:2196-2300`, `nvn_texprep.cpp:520-545`]:
  `take` re-hashes the whole storage on the render thread (`hash_guarded`, a scalar XXH64-style hash, `nvn_texdata.cpp:61`: the guard
  against unreported writes since the job), then for results under 1 MiB a `memcpy` into the frame's upload ring (write-combined), the nz
  loop, and the copy commands; results >= 1 MiB come with their own staging buffer (`adopt_staging`, no copy, no loop).

Part 2: two runs of the same DLL (eb9897d, clean, `build\rt` of the main checkout; no texture-path change between eb9897d and dev
f0bc87b), fixture `cutscene-glitch`, `tests/tt/cutscene_perf.tt`, 210 s, `-UserIni -DebugMode` (install ini: 3840x2160 DLSS K,
`grass_distance 4`; `xc1de.fps 120` from agent-run). No OBS / GSM / other game running (checked before each run). Place: log has
`ma0301/bin` grass load and `PERF_MEASURE`.
- **A** `F:\Games\XB\work\sandbox\dev\runs\20261218-183151`, `-Set nvn.tex_prep_log=1, prof.trace=work\prof\u111-a.trace,
  prof.stall_ms=15, nvn.frame_csv=u111-a-frames.csv, diag.hitch_ms=14, prof.sample_hz=2000, prof.sample_window_s=1,
  prof.sample_out=u111-a.folded` + env `NXRT_PROF_SAMPLE_THREADS=nvn-render`.
- **B** `...\runs\20261218-183657`: as A without the sampler, plus `nvn.tex_prep_stage_kb=64` (background results from 64 KiB come
  staged by the job: no render-thread copy, no nz loop for them).

| | A (baseline) | B (stage from 64 KiB) |
|---|---|---|
| cut 143.4 s: frame interval (csv) | 25.6 ms | **21.2 ms** |
| same frame: `tex.ensure` / hitch `uploads` | 14.4 ms (40) / 14.8 ms | **9.5 ms** (32) / 10.1 ms |
| same frame: `tex.prepare` (render thread) | 5.8 ms (3) | 4.8 ms (3) |
| burst 136.3 s: `tex.ensure` / interval | 13.6 ms / 33.3 ms | 10.1 ms / 32.5 ms (render thread idle 9.4 ms: builder-bound there) |
| cutscene window 136-157.6 s: mean / 1% low | 114.6 / 56.4 fps (sampler on) | 115.2 / 67.8 fps |
(The 148.9 s spike, 63-83 ms, is the grass cut of 0110; not this issue.)

What the 143.4 s burst uploads (A, `tex_prep_log`, the 65 uploads at log 148.015 s, 52.8 MB storage) [measured]:
| source | n | storage | time logged in take / prepare |
|---|---|---|---|
| background, < 1 MiB (memcpy to the ring + nz loop) | 48 | 10.1 MB | 0.64 ms |
| background, >= 1 MiB (staged by the job) | 14 | 26.7 MB | 1.61 ms (the re-hash: ~16 GB/s) |
| **render thread: RGBA8 1024x1024, 11 levels, 5.3 MB each** | 3 | 16.0 MB | **5.79 ms** (1.9-2.0 ms each) |
The 136.3 s burst: the same picture (76 + 10 background, 3 RGBA8 1024x1024 L11 at 1.4-2.8 ms each, 6 small RGBA8 on the render
thread). Every render-thread upload in the cutscene is RGBA8 (1024x1024 L11, 512x512 L10, 256x256 L9 ...); every background one is
DXT1 / BC7 / RGTC2. `texprep::eligible` (`nvn_texprep.cpp:390`) admits only ASTC and BC formats, so the uncompressed mipmapped
asset textures are never prepared in the background, and the GPU untile path (`gpu_untile`, `nvn_gpu_texture.cpp:1993`) takes only
single-level textures [read in code].

Render-thread samples inside `tex_ensure_current` in the two burst seconds (A, `u111-a.folded`, windows t140 + t148) [measured, ~60
samples, so shares are rough]: the function itself (the inlined nz loop) 25, `take` > `hash_seeded` 17, `prepare_texture` >
`memset_repstos` 9 (the zero fill of `make_linear`, `nvn_texdata.cpp:330`, which pays the first-touch page faults) and
`tegra::untile_level` 5, `memcpy` 3. Quiet second t146: 2 samples in all.

nz loop speed [measured, microbenchmark of the same source line with clang-cl /O2 on this machine,
`scratchpad\nzbench.cpp`]: 0.28-0.30 ms per MiB. Per burst it scans the small background results (7-10 MB) + 1 MiB of each
render-thread prepare: ~3-3.7 ms. B (which takes the small results off the render thread) cut `tex.ensure` by 4.9 ms = the loop
(~3 ms) + the ring memcpy (~1-2 ms).

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->
Not a copy bound and not a GPU wait: the background preparation (texprep) already has the BC/BC7/RGTC data ready 0-3 s ahead; the
render thread loses its time to three things it does at the first draw of each texture (143.4 s cut, A: 14.8 ms of uploads):
1. **Uncompressed mipmapped asset textures are prepared on the render thread** (~6-8 ms of the 14.8): 3 RGBA8 1024x1024 L11 (5.3 MB)
   per burst, untiled synchronously (`prepare_texture` 1.9-2.8 ms each, a third of it the zero fill of `make_linear`), then 5.3 MB
   copied into the ring and 1 MiB scanned by the nz loop. Cause: `texprep::eligible` (`nvn_texprep.cpp:390`) requires `fmt->astc ||
   fmt->bc`; `gpu_untile` (`nvn_gpu_texture.cpp:1993`) needs one level. [measured + read in code]
2. **A diagnostic loop on every non-staged upload** (~3-3.7 ms): `nvn_gpu_texture.cpp:2273-2284` counts the nonzero bytes of up to
   1 MiB of the prepared data at 0.28 ms/MiB, always, for the F11 texdump's history line only (`nvn_gpu_texture.cpp:2961`). [measured]
3. The ring memcpy of results under `tex_prep_stage_kb` (1 MiB) (~1-2 ms) and `take`'s re-hash of the whole storage (`hash_guarded`,
   `nvn_texprep.cpp:97`, ~2.2 ms for 37 MB at ~16 GB/s; it is the correctness guard against unreported writes). [measured]
The 44 MB `pool_mirror_chunks_mb` of R6 is incidental (device-local mirror chunks created in that frame, absent in R5/R7/R8/A).

## Fix
Proposed for `xc1de-feature` (runtime, `third_party/fefw-recomp/runtime`; log the change in `MODIFICATIONS.md`), in this order:
1. **nz loop off the hot path** (`nvn_gpu_texture.cpp:2273-2284`): count only when something reads it (the texture is traced, or the
   texdump / `[nvn] tex_prep_log` debug key is on); otherwise store `~0` ("not counted", as the staged path already does). Expected
   -3 ms per burst (0.28 ms per MiB of non-staged upload, also every first-use upload in normal play). Risk: none (diagnostic only;
   the texdump line says "not counted").
2. **Background preparation for uncompressed asset textures** (`nvn_texprep.cpp:388-394`): admit color formats without ASTC/BC when
   `levels > 1` (or storage >= some size) and `t->b.flags` has none of COMPRESSIBLE / DISPLAY / VIDEO_DECODE / IMAGE / SPARSE (render
   targets and video planes stay out; the `prep_gen` + content-hash check of `take` keeps correctness for anything the CPU rewrites).
   Results >= 1 MiB come staged, so the render thread keeps only the re-hash (~0.3 ms per 5.3 MB). Check with `tex_prep_log` that the
   RGBA8 1024x1024 L11 uploads say `background` (their jobs must start before the cut: big ones on pool registration via
   `tex_prep_early_kb`; [guess] that they are registered early like the BC ones). Expected -5 to -7 ms per burst. Risk: medium-low:
   worker time and `tex_prep_mb` budget for textures that were cheap before; `caps.upgrade` must yield the image's format (take
   rejects a mismatch, so the worst case is today's path); extend the unit test `gfx_nvn_texgpu.texprep_background_upload` with an
   RGBA8 mipmapped texture.
3. Optional, measure after 1+2: `[nvn] tex_prep_stage_kb` 1024 -> 64 measured -4.9 ms `tex.ensure` / -4.4 ms frame at the cut
   (run B) with no other change in the cutscene window; after fix 1 its remaining gain is the ring memcpy (~1-2 ms) at the price of
   one upload buffer per result (VMA allocation on the workers, destruction on the render thread). Not a substitute for fix 1:
   render-thread prepares still run the loop.
4. Later, small: `hash_guarded` with a faster hash (it is only compared with itself; the BC7 cache key `cache_key_of` must keep
   `hash_seeded`), ~1 ms per burst; and drop the zero fill in `make_linear` when the untile writes every byte.
Expected with 1+2: render-thread uploads at the cut 14.8 -> ~4-5 ms, the 143.4 s frame ~25 -> ~15 ms; the area-entry bursts
(312 textures, 72 MB) gain in proportion to their non-staged and RGBA8 share (not measured here: A's area entry was only 12 MB).

Implemented on feature/texprep-color (fixes 1 and 2; fix 4 not done; fix 3 measured only, default unchanged):
- 1: `nvn_gpu_texture.cpp` (the "what the copy was given" block): the nz loop runs only with `[nvn] tex_prep_log`; otherwise `h_last_nonzero` = ~0 ("not counted").
- 2: `nvn_texprep.cpp` `eligible`: a format that is not ASTC/BC is admitted when it is uncompressed colour, `levels >= 2` and `b.flags` has none of COMPRESSIBLE / DISPLAY / VIDEO_DECODE / IMAGE / SPARSE (the job takes the Passthrough path; take's generation + content-hash check stays the guard). Logged in `MODIFICATIONS.md`.
- 3 (measured, not changed): `tex_prep_stage_kb` 64 on top of 1+2 gives uploads 3.8 / 2.9 ms against 3.6 / 3.1 ms with the default: no gain once the nz loop is gone and the big RGBA8 come staged. Not worth a default flip.

## Regression check
Unit test `gfx_nvn_texgpu.texprep_background_upload`, new case 7 (RGBA8 256x256 L9 and 1024x1024 L11 prepared in the background and read back bit exact; RGBA8 one level and RGBA8 COMPRESSIBLE stay on the render thread; `hits` +2). Built by hand (clang-cl against `build\rt` libs, sources of the branch):
- before (`nvn_gpu_texture.cpp` / `nvn_texprep.cpp` of dev 03caebc): FAILED `tp::stats().hits - s7b.hits == 2ull left 0`, 36 passed 1 failed.
- after: `gfx_nvn_texgpu`: 37 passed, 0 failed.
Game: `tests/tt/cutscene_perf.tt`, `-Save cutscene-glitch -UserIni -DebugMode -Seconds 210`, `-Set diag.hitch_ms=14,nvn.frame_csv=...` (no sampler, no OBS / GSM running; settings off defaults: xc1de.fps 120, debug.enabled 1, diag.hitch_ms 14, nvn.frame_csv, the install ini). Runs in `F:\Games\XB\work\sandbox\texprep-color\runs`:
| run | DLL | big burst frame (kb, hitch line) | uploads | replay | frame | burst 2 |
|---|---|---|---|---|---|---|
| 20261218-184935 | dev eb9897d (before) | 16371, 59842 KB | **13.6 ms** | 21.6 | 27.7 | 15551: 44494 KB, uploads 10.9, frame 29.5 |
| 20261218-185227 | 81af467 (fix 1+2) | 16434, 48322 KB | **3.6 ms** | 11.1 | 16.8 | 15611: 33475 KB, uploads 3.1, frame 20.3 |
| 20261218-185538 | fix + `tex_prep_stage_kb=64` | 16470, 58221 KB | 3.8 ms | 11.2 | 17.0 | 15647: 38094 KB, uploads 2.9, frame 20.5 |
| 20261218-185849 | fix + `tex_prep_log=1` | 16458, 65047 KB | 7.9 ms (log + nz loop on) | 15.4 | 21.1 | 15636: 43810 KB, uploads 5.8 |
Window 140.8-150.8 s (the cut): before `1% low 80.8 fps, worst 29.5 ms` (the arrival line; run predates the 0107 `presented:` line); fix `presented: 1% low 115.1 fps, worst 15.6 ms` (arrival 1% low 98.0, worst 20.3); stage64 `presented: 1% low 115.7 fps, worst 11.4 ms`. Window 130.8-140.8: fix `presented: 1% low 115.6, worst 18.6 ms`. Place: all runs loaded the cutscene (same hitch frames at 140.7 / 147.8 s). With `tex_prep_log` (run 185849): 5847 uploads with L9-L11 say `background`, 2 render-thread ones, both BPTC (not RGBA8); no RGBA8 L11 on the render thread. The 1 MiB-scale 148 s frame no longer exceeds the 7 ms bound (3.6 ms).
## Diagnostics added
None added (the existing `[nvn] tex_prep_log` is now also what turns the nonzero count on).
## Verify steps
1. Play to the Gaur Plain cutscene (the cut to Juju at ~2:25 into the scene, or enter a new area) with the new build: the cut and the area entry should no longer hitch (before: 25-30 ms frames at the cut).
2. F11 texture dump history lines now say "nonzero 18446744073709551615" (not counted) unless `[nvn] tex_prep_log = 1`: expected.
3. Textures with mip chains (grass, rocks, UI-free assets) must look as before: no black or garbled textures after area changes.
## History
- 2026-12-18 18:06: new
- 2026-12-18 18:06: status new -> triaged
- 2026-12-18 18:27: status triaged -> in-progress; branch  -> feature/upload-burst
- 2026-12-18 18:45: investigated (runs dev\runs\20261218-183151 A, -183657 B): cause found (RGBA8 mipmapped textures prepared on the render thread; always-on nz-count loop; ring memcpy + re-hash); fixes 1-4 proposed for xc1de-feature
- 2026-12-18 18:41: status triaged -> in-progress; branch feature/upload-burst -> feature/texprep-color
- 2026-12-18 19:05: fixes 1 and 2 implemented on feature/texprep-color; unit test + runs recorded; status in-progress -> fix-ready
- 2026-12-18 19:04: status in-progress -> fix-ready
- 2026-12-23 10:43: status fix-ready -> verifying
