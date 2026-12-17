---
id: 0011
title: Save-slot pictures and textures sometimes garble
type: bug
status: verifying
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
Redesign after review round 2 (replaces the size-threshold write-back of 4fdc370/0edca7e).
- What the gate needs: GPU set (vs `1c5c6103b8077dba` writes 100000.0f into **all** 16 B of its binding; decompiled from
  `shader_cache\spirv\1c5c6103b8077dba.spv`; vs `e8d2e97fefaacd4b` adds the gate's x/y to the quad's position, so set =
  drawn off screen), CPU reset to 0.0f, both in submission order with present_ahead on.
- Change: the gate is identified by shader, not by size: new key `[nvn] mirror_gfx_wb_shaders` (runtime default empty;
  XC1DE NS2 `1c5c6103b8077dba` in `xc1de/src/boot.cpp`). A listed graphics shader's storage write goes the compute way:
  `cap_note_write` = write-back at the end of its submission (before its serial signals) **and** the in-flight exclusion
  (`g_cap_wr`). No other binding changes class (the 64 B bindings of fs `fbbd55a7150bd6c3` / `564c942dabc79680` stay in
  the copy; `trace_gfx_wb` lists the graphics storage writes). `mirror_gfx_wb_small_bytes` and the `wb_small` path are gone.
- The rules moved into a pure header, `runtime/src/gfx/nvn/nvn_capture_order.h` (exclusion set, copy spans, prune,
  `note_write` with its dedup, shader list, binding class), used by `nvn_gpu_pool.cpp` / `nvn_replay.cpp` and tested.
- Why race-free (per gate range R, written by submission N):
  - Finding 2 (stale page copy undoing the set): a capture taken before N completed (`done < N`) leaves R out of what it
    copies, at byte granularity (`copy_spans`), so CPU writes elsewhere on the page get in and R keeps N's value.
  - Finding 1 (late write-back over a CPU reset): N's write-back lands before N's serial signals; nvnSyncWait waits for the
    real serial (`api_device.cpp` nvnSyncWait -> `wait_serial`). A reset made after the game saw N complete is therefore
    after the write-back in the pool, and the next capture (done >= N) copies it into the copy unexcluded. A reset that
    races an in-flight N (a race on the console too) is ordered *before* N's set in both views: the capture leaves it out
    of the copy and N's write-back covers it in the pool, so pool and copy never disagree (the old path split them: copy
    0, pool 100000, then the next page capture stuck the gate). Measured: the game does not race (below).
  - Finding 3 (dedup): every write-back entry is also an in-flight entry (`note_write` adds both or neither), so a range
    the dedup skips is still excluded through the entry that covers it.
  - Finding 4: identity by shader hash; nothing else gets the class.
  - Finding 5: the DLC/film movie uses the same gate; film check run (below).
- Measured protocol (`trace_gfx_wb`, film run 130341, present_ahead=1, render_scale=3): 729 gate write-backs landing
  (0 -> 100000) and 725 CPU resets (100000 -> 0); **every reset was seen with the gate's last GPU write complete, none in
  flight**. Sets and resets pair up 1:1, so no invisible same-value reset in flight either. Load list (run 124642): 9 gate
  slots, set once each, never reset (draw once per picture).

## Regression check
- Unit: `runtime/tests/gfx/test_nvn_capture_order.cpp` (group `gfx_nvn_capture_order`, 7 tests): a model of one pool page
  (CPU writes, submit-time capture, replay records ahead of the GPU, GPU runs later) played through the real rules: the set
  reaches the CPU (copy-only rule: it does not); a capture taken in flight does not undo the set (finding 2; the 0edca7e rule
  does: draw-always); a fenced reset reaches the GPU and is not overwritten (finding 1); a racing reset is ordered before
  the set in both views (the 0edca7e rule splits the views, then sticks the gate); the dedup keeps the exclusion (finding 3);
  copy-span arithmetic; shader list and binding class. 7 passed (built with clang-cl against `build\rt\runtime\nxrt.lib`).
- Game: `tests/tt/save_pictures_0011.tt` + `tests/tt/save_pictures_0011_check.py <run>` (> 0.7 correlation per picture).
  Same DLL (this branch @ 7ad3c5f; the run log names fd4c69e, the HEAD before the commit of the same tree), fixture film-0027,
  `-Seconds 110 -DebugMode -Wait 1800`; settings off defaults from summary.json: reference.ini (`nvn.mirror_capture=auto`,
  `nvn.present_ahead=auto`, `nvn.mirror_gfx_storage_writeback=0`, DLSS K, 3840x2160), `xc1de.fps=120`,
  `system.language=Japanese` (agent-run), debug.enabled=1.
  - After (`-Set nvn.trace_gfx_wb=1`): `F:\Games\XB\work\sandbox\save-pictures\runs\20261214-124642`: corr 0.959 / 0.906 / 0.844, PASS.
  - Before (`-Set nvn.mirror_gfx_wb_shaders=none`): `...\runs\20261214-125723`: corr 0.015 / -0.040 / 0.844, FAIL (slots 1-2 black).
- Movie: `tests/tt/film_0027.tt` + `py -3 tools\dev\film_slots.py <run>`, `-Seconds 440 -DebugMode -Set
  xc1de.fps=120,nvn.present_ahead=1,gfx.render_scale=3,nvn.film_slot_trace=1,nvn.trace_gfx_wb=1` (reference.ini otherwise):
  `...\runs\20261214-130341`: agent-run PASS (0 errors), film_slots PASS (steps back 0, not matched inside 0; 2 films,
  2817 presents); the film binds the gate (vs `1c5c6103b8077dba`, 6 slots watched).
- Particles: `tests/tt/perf_rotate.tt` (film-0027, Colony 9 at night, particles on screen; no waterfall fixture exists), `-Seconds 260
  -DebugMode -Set nvn.present_ahead=1,gfx.render_scale=3` (reference.ini otherwise): `...\runs\20261214-131028`: agent-run
  PASS, PERF_END reached, 0 errors. Statistics "mirror_capture, last 10 s", last four windows: written back 14074 / 19033 /
  17150 / 19980 KiB, in-flight bytes left out 242 / 285 / 290 / 290 KiB: the same as the earlier runs with the gate off
  (17353 / 15515 / 16172 KiB, 286 / 239 / 283 KiB, run 122908), far from the ~65 MB/s of writing the particle ranges back.
  The mist itself stays a user check.
- `tools\ci\check.ps1`: ok.

## Diagnostics added
- `[nvn] trace_tex_size = 320x180,240x180,256x144` and `[nvn] trace_tex_heal = 1` (investigator; debug keys, still in;
  remove at resolve or keep as the texture tracer).
- `[nvn] trace_gfx_wb = 1` (debug key, this fix): promoted, documented in `config/key-docs.tsv` and the tools table of
  `docs/DIAGNOSTICS.md` (the tool for "which graphics storage writes exist" and for the gate's ordering).

## Verify steps
1. Install, load the game, open Load from the title: all slot pictures show their screenshots (not black/noise); repeat
   after a save and an autosave.
2. Play a DLC opening movie (Future Connected) and an Event Theater film: the picture runs to the end, no freeze.
3. Go to a waterfall (render scale 3 if you used it for the blink): the mist does not blink.
4. The rare clothes-texture flash is not covered; note it if it still happens.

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
- 2026-12-14 (xc1de-feature, redesign after review round 2): gate identified by shader (`[nvn] mirror_gfx_wb_shaders`,
  XC1DE NS2 `1c5c6103b8077dba`) and routed through the normal write path (write-back + in-flight exclusion); rules in
  `nvn_capture_order.h` with unit tests (7 pass); `mirror_gfx_wb_small_bytes` removed. Measured with the new `trace_gfx_wb`
  probe: the game resets the gate only after the setting submission completed (725 of 725 resets, film at
  present_ahead=1 + render_scale=3). Pictures before/after FAIL/PASS (125723 / 124642), film_slots PASS (130341),
  particles unchanged (131028), check.ps1 ok.
- 2026-12-14 13:20: status fix-ready -> fix-ready
- 2026-12-14 15:12: status fix-ready -> verifying
- 2026-12-14 evening (user, dev @ 477f590): save pictures correct. Films / DLC movie and the waterfall mist not tried yet (regression checks of the gate write-back); stays verifying for those and the soak.
- 2026-12-17: Issue review: same subsystem as 0073 (mirror capture / mirror_gfx_storage_writeback); 0073 verify step 3(b) can bring the waterfall-mist blink back on purpose.
