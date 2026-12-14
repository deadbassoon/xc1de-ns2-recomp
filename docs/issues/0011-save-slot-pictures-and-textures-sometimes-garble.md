---
id: 0011
title: Save-slot pictures and textures sometimes garble
type: bug
status: fix-ready
severity: S2
area: gfx
found_in: dev@2b8dbda
branch: feature/save-pictures
plan: docs/plans/xc1de-tex-garble.md
reports: []
soak: 3 sessions
---

## Summary
Save-slot pictures on the save/load screen sometimes show random colours and noise (sometimes only the top part; the
bottom rows are right). Rarely, a model's clothes texture garbles for a moment (seen at 120 fps in a cutscene and in
town). The diagnostic trace is merged into dev; the cause is unknown. Details: the plan.

## Repro
1. Load and save a few times (after loads, after autosaves), open the save/load screen: now and then a picture garbles.
No reliable repro yet; per the user (2026-12-14, Evidence) the pictures load wrong each time, so opening the save/load
screen from a fixture with several saves may be enough.

## Expected / Actual
- Expected: the pictures as saved (the `.tmb` files decode cleanly: 320x180 RGB).
- Actual: noise in what the screen draws.

## Evidence
Plan "What is known": the game's GPU pools are MapPhysicalMemory alias pages, CPU cached; the runtime learns of CPU
writes only from flush calls. The picture pattern fits an upload taken while the game was still writing.

User observation (2026-12-14, dev@55194a0) [reported, not measured]: the pictures seem to load wrong every time, not now and
then; saving sometimes fixes them, and then **all** slots' pictures are right, not only the slot just saved (user, same day).
[guess] The CPU copies of every picture are right; what goes wrong is when the GPU copies are taken. Something on the save
path (a flush or invalidate covering the whole picture memory, a re-creation of all slot textures, or the screen reloading
every `.tmb` through another path) makes the runtime upload them all again, while the path that fills them when the screen
first opens writes memory the runtime is never told about (or tells it before the writes finish). Check with the trace: the
init / CPU-write / flush / upload lines of every slot texture, on opening the screen vs right after a save.

### Investigator, 2026-12-14 (sandbox runs, dev@55194a0 DLL = this branch's code; fixture film-0027)
Run A `F:\Games\XB\work\sandbox\save-pictures\runs\20261214-103102` (script: title -> load list, out, in again, load, PLUS;
`-DebugMode -Set nvn.trace_tex_size=320x180`; settings off their defaults, from summary.json: tests\ini\reference.ini
(`nvn.mirror_capture=auto`, `nvn.present_ahead=auto`, `nvn.mirror_gfx_storage_writeback=0`, DLSS K, 3840x2160),
agent-run `xc1de.fps=120`, `system.language=Japanese`, launch.env defaults).
- [measured] Reproduces every time, no save needed: the load list (both openings, 1.5 s and 6.5 s after it opens) shows
  slot 1 (AutoSave, `bfsgame00a`) and slot 2 (`bfsgame00`) **black**, slot 3 (`bfsgame01`, the newest save, Colony 9 at
  night) **correct**, slot 4 (`bfsgame02`) the Xenoblade logo. The four `.tmb` files decode cleanly (two field views, Colony 9,
  a sky). Black, not noise: a fresh sandbox has no older content in that memory; the user's noise fits the same miss with
  stale memory under it [guess].
- [measured] Opening the list creates **three** RGBA8 320x180 block-linear textures (t2594-t2596; reopened: t2653-t2655 at
  the same addresses, pool offsets 0xac1a000 / 0xac6c000 / 0xacbe000, 0x52000 apart), from game code
  `0x71007618ec <- 0x71007ac2dc <- 0x71007a346c <- 0x7100677a70`. Not coherent (CPU-cached pool). Each gets exactly two
  events: `init`, then `gpu_drawn` ~8 ms later (first GPU write: a render pass with it as colour target, or a clear), then
  `finalize` when the list closes. **No** `cpu_wrote` (no flush overlaps it), no `write_texels`, no `copy_buffer_to_texture`,
  no upload, no `readback_landed`, and no "is drawn from" line (the draw into it samples no texture).
- [read in code] The "memory changed since the upload" check (`tev_check_unreported`, nvn_gpu_texture.cpp) only runs for a
  texture that was uploaded; these never are (GPU-written from the start), so the check is blind to them.
- [measured] t378 (RGBA8 320x180, created at boot, offset 0x89b14000) has no event after `init`.
- Run B (`...\runs\20261214-103656`, 60 `@shot nvntrace_<n>` one frame apart): useless. Each HDR `@shot` holds the present
  ~2.6 s, the list never opened in time, and no `nvn.trace` frame fired. Do not trace frames that way.
- Run C (`...\runs\20261214-111000`, `-Set nvn.pool_mirror=off`): DEVICE LOST at 16.7 s (before the title; a 240x138 pass,
  fs 7f43f36e5aa00367), while the log still says `mirror_capture: on (auto ...)`. pool_mirror=off with mirror_capture=auto is
  not a usable variant [measured]; a side finding, not this issue.
- **Run D (`...\runs\20261214-113132`, `-Set nvn.mirror_capture=false`, else as run A): all three pictures correct**
  (slots 1-3 show their `.tmb`; slot 4 still the logo, so the logo is the game's own choice for that save) [measured].
  Same three textures, same addresses, same `init` + `gpu_drawn` events: the textures are made the same way; what differs
  is what the GPU reads while it renders them. **The miss is in the `mirror_capture` path** (pool copies the GPU reads
  instead of the pool, CPU writes copied in at each submit, `nvn_gpu_pool.cpp` "[nvn] mirror_capture").
- Run E (`...\runs\20261214-113817`, as run A plus a frame trace of presents 9050-9550 given as the environment variable
  `NXRT_NVN_TRACE_FRAME` in the shell that started agent-run (inherited by the game; `-Set` splits on commas), and
  `-Set nvn.trace_targets=999999` so no target PNGs are written) [measured]:
  - each picture texture is cleared to 0 once, then **redrawn every frame** by draw `vs e8d2e97fefaacd4b fs ba3df9cb52953aa0`
    (a 320x180 quad, blend SRC_ALPHA/1-SRC_ALPHA), followed by `vs 1c5c6103b8077dba fs e66bea550a81c984` (1 vertex). The
    fragment shader samples no texture: it reads the picture from **fs ssbo0, 172800 bytes = the raw RGB `.tmb`**, plus
    ssbo1 (48 B: 0x30 0x2d 0x3c0 0x21c ...) and ssbo2 (76800 B, 0x218b99a200).
  - ssbo0 cycles over three buffers per picture, one per frame, 0x2A400 apart in one alias-window (VAMM) pool
    (0x218c452f00 .. 0x218c5a4f00). In guest memory exactly one of each three holds the `.tmb` bytes (t2595 <- `bfsgame00a`
    at 0x218c4a7700, t2596 <- `bfsgame00` at 0x218c4fbf00, t2597 <- `bfsgame01` at 0x218c550700, first words match the
    files); the other two start `f3f3f3f3 x4` then zeros (the shader presumably outputs alpha 0 for those, so the picture
    survives the blend) [guess for the alpha]. `bfsgame02` gets no texture: slot 4's logo is the game's own fallback.
  - The picture bytes are in guest memory from the first frame that binds them (frame 9091) and stay there; with capture on
    the GPU still draws black for slots 1-2 (run A), so **the pool copy the GPU reads never receives those bytes**, while
    slot 3's copy does.
  - Each picture's draw pair also uses a 16-byte storage buffer per frame (vs ssbo2, a ring of three per picture in the
    2 MiB pool 0x2144F80000: 0x2144f81b00/1c00/1d00 for t2595, ...): the point draw `vs 1c5c6103b8077dba` (mode 0, 1 vertex)
    is bound to the slot that the picture's vertex shader `e8d2e97fefaacd4b` reads two frames later. That is the
    "draw-once gate" shader the runtime already names (`nvn_gpu_pool.cpp`, the `mirror_gfx_subpage` comment: "movie
    draw-once gate 1c5c6103b8077dba resetting 16 B from 100000.0f back to 0.0f"). In guest memory all those gate words stay 0
    in every traced frame [measured]: what the GPU writes there never reaches the pool.
- **Run F (`...\runs\20261214-114742`, capture on as run A, `-Set nvn.mirror_gfx_storage_writeback=1`): all three
  pictures correct** [measured]. So the miss is the XC1DE NS2 default `[nvn] mirror_gfx_storage_writeback = 0`
  (`xc1de/src/boot.cpp:142`; also in the user's `F:\Games\XB\nxrt.ini` line 49 and `tests\ini\reference.ini`).

## Root cause
Found (save/load pictures; the rare clothes-texture flash is not covered by these runs). With `[nvn] mirror_capture` on
(XC1DE NS2 `auto`, on for every card with >= 1536 MiB of copy budget) and the XC1DE NS2 default
`[nvn] mirror_gfx_storage_writeback = 0`, a storage write from a graphics stage stays in the pool's device-local copy and
is never written back to the pool (`nvn_replay.cpp` ~3330: `gpu_written && !wr` -> `gfx_no_wb`; `mirror_capture_bind`
records no write-back for it) [read in code]. The slot picture is drawn into its RGBA8 320x180 target each frame from the
raw `.tmb` bytes in an SSBO, gated by a 16-byte draw-once flag that the point draw `vs 1c5c6103b8077dba` writes from the
vertex stage [measured: trace]. With no write-back the flag the GPU sets lives only in the copy: the game never sees it in
memory, so it never resets it, and the copy keeps saying "drawn" [guess: the game's side of the gate is not traced]. A
picture whose first gated draws ran before its `.tmb` bytes were in place (slots 1-2 here; slot 3 was in place in time)
stays as it was then: black in a fresh sandbox, stale bytes (noise, a part right) in a long session [guess for the noise].
Variants: capture off -> right; capture on + write-back on -> right; capture on + write-back off (shipped) -> slots 1-2
black, every time [measured, runs A/D/F]. A save that "fixes all slots" fits a path that rewrites the gates (or makes
the pictures anew) on the CPU, which the capture then copies [guess, not run].

## Fix
For `xc1de-feature` (runtime, `nvn_replay.cpp` StorageBuffer bind + `nvn_gpu_pool.cpp` capture):
1. Preferred: keep `mirror_gfx_storage_writeback = 0` for the big ranges it was made for (the ~300 KiB particle buffers,
   waterfall mist) but write back **small** graphics-stage storage bindings: when `gfx_no_wb` and the bound range is
   below a threshold (e.g. <= 4 KiB; the gate is 16 B), take the `wr` path (`cap_note_write`: write-back at the end of the
   submission + in-flight exclusion), so the gate the GPU sets reaches the pool as on the console. A config key for the
   threshold (`[nvn] mirror_gfx_wb_small_bytes`, 0 = off) in `config/key-docs.tsv`.
2. Alternative (narrower, hackier): always write back the bindings of the gate shader `1c5c6103b8077dba`.
3. Not: `mirror_gfx_storage_writeback = 1` for XC1DE NS2 as a whole: it brings back the waterfall-mist blink it was
   turned off for (boot.cpp:141).
Before coding, the feature agent may confirm the gate binding is the one: `-Set nvn.mirror_gfx_storage_writeback=0` plus a
build where only ranges <= 4 KiB are written back; the pictures must come out right (one run).

## Regression check
`tests/tt/save_pictures_0011.tt` (= the scratch script of runs C/D/F: boot film-0027, title, A, A, wait 6 s, `@shot list1`)
plus a check script that crops the three picture boxes (at 3840x2160: x 600-1200, rows of slots 1-3 as in run D's shot)
and compares each with its `.tmb` (decoded 320x180 RGB, scaled): fails today with the reference ini (slots 1-2 black,
runs A/E), passes with the fix. Also rerun the waterfall-mist case that motivated write-back off (boot.cpp:141; render
scale 3, `present_ahead`) to show it stays fixed, and one `perf_rotate.tt` run if the threshold path costs anything.
The script used (run with `-Save film-0027 -Seconds 110 -DebugMode`):
```
@timeout 0
@sleep 75000
press A for 12
@sleep 6000
press A for 12
@log P0011: load list opened (1)
@sleep 6000
@shot list1
@sleep 1000
@pass
```

## Fix
Runtime `nvn_replay.cpp` (StorageBuffer bind): new key `[nvn] mirror_gfx_wb_small_bytes` (default 0 = off in the runtime;
XC1DE NS2 sets **64** in `xc1de/src/boot.cpp`: the gate is 16 B; 64 covers it with margin and no other graphics storage
binding of a size seen in the traces (particle ranges ~300 KiB, morph VBs ~60 KiB) comes near; a per-shader match was not
used because the runtime binding code has no shader hash at hand and a size bound is the same selection here). A
graphics-stage storage binding of at most that many bytes is written back to the pool at the submission's end
(`g_cap_wb`) even with `mirror_gfx_storage_writeback = 0`, but is NOT entered in the in-flight exclusion (`g_cap_wr`).
Review fix 1: the exclusion is what would keep a CPU next-frame reset (100000.0f -> 0.0f, MODIFICATIONS.md DLC movie freeze)
out of the copy while the GPU work is in flight; without it the CPU's reset is copied in after the submission (queue order),
so the GPU's value cannot override it. The ~300 KiB particle ranges stay unwritten. Documented in `config/key-docs.tsv`,
`config/keys.tsv` regenerated.

## Regression check
`tests/tt/save_pictures_0011.tt` + `tests/tt/save_pictures_0011_check.py <run>` (crops the three picture boxes of
`shots\list1.png`, correlates each with its `.tmb`, > 0.7 passes; right pictures score 0.84-0.96, black 0).
Both runs are the same DLL (this branch @ 1425781+), fixture film-0027, `-DebugMode -Wait 1800`; settings off defaults per
summary: reference.ini (mirror_capture=auto, present_ahead=auto, mirror_gfx_storage_writeback=0, DLSS K, 3840x2160),
xc1de.fps=120 / language Japanese from agent-run.
- After (default 64, no exclusion): `F:\Games\XB\work\sandbox\save-pictures\runs\20261214-120515`: corr 0.959 / 0.906 / 0.844, PASS.
- Before (`-Set nvn.mirror_gfx_wb_small_bytes=0` = the old behaviour): `...\runs\20261214-120729`: corr 0.015 / -0.040 / 0.844 (slots 1-2
  black), FAIL.
- Waterfall mist [measured only as a proxy; no recorded repro location/fixture for the blink exists]: the mist's cause was
  ~300 KiB particle ranges written back. The runtime's own stats line (`mirror_capture, last 10 s: written back`) in steady
  state: 1386 KiB / 4724 ranges (fix on) vs 1346 KiB / 2715 ranges (old, run 120729): +40 KiB per 10 s, ~2000 more
  ranges, i.e. only small bindings; the old ~65 MB/s of the all-write-back variant is not back. So the large buffers are
  untouched by construction. A real mist look in game stays for the user (Verify).

## Diagnostics added
- `[nvn] trace_tex_size = 320x180,240x180,256x144`: `nvn.tev` lines per texture of those sizes (init, CPU writes,
  upload path, hash), and a Warning "its memory changed since the upload with no write reported" at use (debug key).
- `[nvn] trace_tex_heal = 1`: re-upload such a texture (stopgap test; debug key).

## Verify steps
1. Install, load the game, open Load from the title: all slot pictures show their screenshots (not black/noise); repeat
   after a save and an autosave.
2. Go to a waterfall (render scale 3 if you used it for the blink): the mist does not blink.
3. The rare clothes-texture flash is not covered; note it if it still happens.

## History
- 2026-12-09: plan opened on feature/xc1de-tex-garble; diagnostic merged into dev (WIP)
- 2026-12-11 10:50: converted to an issue (triaged); next action: needs-info (a garbled picture with the trace on)
- 2026-12-14 (main session): the user reports the pictures load wrong each time and a save sometimes fixes them (Evidence).
  Next action: xc1de-investigator tries the repro in a sandbox (agent-run, a fixture with several saves, debug mode,
  `nvn.trace_tex_size`), comparing the open-screen path with the after-save path; the user's capture is no longer needed first.
- 2026-12-14 10:29: status triaged -> in-progress; branch feature/xc1de-tex-garble -> feature/save-pictures
- 2026-12-14 (xc1de-investigator, 6 sandbox runs): reproduced every time from film-0027 (slots 1-2 black); cause: the
  pictures' draw-once gate is a graphics-stage storage write that `mirror_gfx_storage_writeback = 0` keeps out of the pool
  (capture off or write-back on: right). Next action: xc1de-feature implements Fix 1 with the regression check. Side
  finding: `nvn.pool_mirror=off` with `mirror_capture=auto` lost the device at 16.7 s (run C). No probes added; the
  0011 trace keys (`trace_tex_size`, `trace_tex_heal`) can go with the fix.
- 2026-12-14 (xc1de-feature): Fix 1 implemented (`mirror_gfx_wb_small_bytes`, 4096 for XC1DE NS2); check fails before (run 120729) and passes after (run 120515); mist verified by write-back statistics only, user to confirm in game. Left for resolve: the investigator's `trace_tex_size` / `trace_tex_heal` probes remain.
- 2026-12-14 12:09: status in-progress -> fix-ready
- 2026-12-14 (xc1de-feature, review fixes): threshold 4096 -> 64 and the small write-back no longer enters the in-flight exclusion (see Fix). Regression check with the new code: `...\runs\20261214-121518` (default 64): corr 0.959 / 0.906 / 0.844, PASS (4733 ranges written back in the last 10 s, 1386 KiB: as before). Before = run 120729 (`-Set nvn.mirror_gfx_wb_small_bytes=0`), FAIL. present_ahead + render_scale 3 runs: see below.
- 2026-12-14 (xc1de-feature, review check): present_ahead=1 + gfx.render_scale=3, `tests/tt/perf_rotate.tt` (film-0027 Colony 9 field, particles on screen; there is no waterfall fixture), `-Seconds 160 -DebugMode`, settings from summary: reference.ini + `gfx.render_scale=3`, `nvn.present_ahead=1`, `nvn.mirror_gfx_wb_small_bytes` 64 vs 0 (all -Set). Both verdicts FAIL only with "no testtools result.json" (160 s cut the script short; 0 errors, 266 vs 265 warnings): runs `...\runs\20261214-121909` (64) and `...\runs\20261214-122908` (0). The statistics line "mirror_capture, last 10 s" in the last three windows: written back 18359 / 13727 / 17171 KiB (64) vs 17353 / 15515 / 16172 KiB (0); in-flight GPU bytes left out 288 / 233 / 283 vs 286 / 239 / 283 KiB: no change beyond noise (the ~300 KiB ranges are not written back, so no ~65 MB/s). No blink log lines exist; the blink itself is visual, so it stays a user check. Not a mist proof, no waterfall fixture.
- 2026-12-14 (review round 2 of the size-threshold write-back, all important; recorded by xc1de-feature before the redesign):
  1. `nvn_gpu_pool.cpp:1525`: the present_ahead race is still open in the pool: submission N's end-of-submission
     write-back of the gate (100000.0f) can land after the CPU already wrote 0.0f for N+1, and N+1's capture then copies
     the clobbered value -> gate stuck (black slot pictures, frozen DLC movie).
  2. Same line, other direction: the small range is not in `g_cap_wr`, so a CPU write elsewhere on the same 4 KiB page
     while N is in flight makes N+1's capture copy the pre-N gate bytes back into the mirror, undoing the GPU's set ->
     draw-once becomes draw-always.
  3. `nvn_gpu_pool.cpp:1347`: wb_small entries in `g_cap_wb` make `cap_note_write`'s dedup skip a later real write binding
     inside them, which then loses its in-flight exclusion. Keep them separate or tagged.
  4. `nvn_replay.cpp:3347`: a size bound (64 B) is not a gate identity; any small CPU-and-GPU-written binding gets the
     clobber class back. Restrict to the known gate (vs `1c5c6103b8077dba` / its binding) or prove otherwise; at least log
     distinct small bindings once (debug key).
  5. The same 16 B gate is the DLC movie gate (MODIFICATIONS.md:414; keys.tsv `mirror_gfx_subpage` says it is left
     untouched); no movie regression check was run.
  Requirement restated: gate semantics (GPU set, CPU reset, ordered per submission) with present_ahead on, not write-back
  as such. Next: redesign (per-submission ordered merge with write stamps, or the identified gate specially), race
  argument in the issue, runtime unit tests for both race directions and the dedup case, save_pictures_0011 before/after,
  film_0027 movie check (present_ahead=1, render_scale=3), a particle run, check.ps1.
