---
id: 0073
title: Gaur Plain cutscene: a moment of small exploding vertices and random black texture flickers at the trigger
type: bug
status: verifying
severity: S2
area: gfx
found_in: dev@480e7f8
branch: feature/vertex-form-b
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
User, 2026-12-15 ~22:47, installed dev @ 75edcb6 after the 0060/0064 re-lift, playing with `[xc1de] grass_distance = 4`,
`grass_dense_max = 2.5`, `[memory] grass_extra_mb = 96`, `heap_probe = 5`, debug on, OBS Game Capture attached: at a cutscene
trigger on Gaur Plain (ma0301) there is a moment of small vertices "exploding" and random black texture flickers. The user saved
just before the trigger: fixture `cutscene-glitch` (tests/fixtures.tsv; user slot 1 at 22:47, chapter 4 assumed). Session log:
`F:\Games\XB\work\logs\play-1797403508.log` (ma0301, ends 22:49).

## Repro
0. (2026-12-16, the reliable one, upstream form) `agent-run.ps1 -Save film-0027 -Script tests\tt\event_theater_0073.tt
   -Seconds 300 -DebugMode -UserIni -Set hdr.mode=off,nvn.mirror_capture=0`: Event Theater 未来を掴む者, the
   "ダンバン まさか貴様!?" close-up (~3 s after the 16-56 KiB pool burst at ~237-241 s) has Dunban's hair exploded on every
   shot. With the defaults (capture on) the sandbox has not shown the milder form yet (evidence 15).
1. `agent-run.ps1 -Save cutscene-glitch` with the user's settings above (and without the capture), load slot 1, walk straight
   forward ~5 s (the user's direction, 2026-12-15) into the trigger, watch the cutscene start; shots around it.
2. Scripted: `agent-run.ps1 -Save cutscene-glitch -Script tests\tt\cutscene_glitch_0073.tt -Seconds 190 -DebugMode -UserIni`
   (add `-Build <main checkout>\build\rt` for the installed DLL). The glitch is on the first frames after the cut from the wide
   shot to Juju and the old man (~7 s after the trigger's fade), shot c58-c60; it showed in 1 of 4 sandbox runs.

## Expected / Actual
- Expected: the cut to Juju and the old man (Otharon) draws them as on the next frames.
- Actual: on a frame right after the cut, black triangles stretched from Juju's back and hair across to the old man (one spike
  ~850 px long at 1080p) and a black quad on her hair: a character mesh with wrong vertex positions / black shading, not grass.

## Evidence
Sandbox runs on the installed DLL (`-Build <main>\build\rt`, dev 75edcb6 clean, the install's re-lifted exe), `-UserIni` (the
user's nxrt.ini: 3840x2160, shadow_scale 4, DLSS preset K, fps 120, grass_distance 4, grass_dense_max 2.5, grass_extra_mb 96,
heap_probe 5, nvn mirror_capture / present_ahead / snapshot_instances auto, mirror_gfx_storage_writeback 0), `-DebugMode`, no OBS.
Script `tests/tt/cutscene_glitch_0073.tt` (slot 1, walk forward; the trigger fades to black at ~340 frames of walking, the cut to
Juju at walk frame 808-830). Runs in `F:\Games\XB\work\sandbox\cutscene-glitch\runs\`.

1. [measured] 20261215-230132 (user settings, a shot every 10 frames): reproduced. `c60.png` (first shot after the cut to Juju)
   shows the black spike across Juju's back and a black quad on her hair; `c59` (before the cut) and `c61` (10 frames later) are
   clean. The rest of the cutscene's first 7 s (c01-c72) is clean. Log: ma0301 loaded, `grass draw: first call` (host draw on).
2. [measured] 20261215-230645 (grass off: grass_dense_max 1.5, grass_extra_mb 0, native_grass_draw 0, grass_distance 1; shots
   every 2 frames through the cut): clean (cut at d38).
3. [measured] 20261215-230944 (user settings again, shots every 2 frames): clean (cut at d35). So run 2 proves nothing alone.
4. [measured] 20261215-231251 (user settings, a shot on every frame for 70 frames through the cut): clean on every frame (cut at
   d24). The glitch is intermittent in the sandbox, or dense shots (a GPU readback each frame) hide it: a timing race.
5. [measured] 20261215-231617 (user settings, the run-1 cadence again): clean (c60 dark-pixel count 17.7k like its neighbours;
   run 1's c60: 53k). Baseline: 1 glitch in 4 runs. summary.json `settings` of runs 1/3-5: the install's ini values (`(ini)`),
   `xc1de.fps 120 (agent-run)`; run 2 adds `grass_distance 1, grass_dense_max 1.5, native_grass_draw 0, grass_extra_mb 0 (-Set)`.
6. [measured] Only run 1 logs `W nvn.replay: draw without a vertex shader skipped` (log_once), at 145.505 s, between the
   capture of c59 and c60, i.e. on the glitch frame; runs 2-5 have none. The user's three Gaur Plain sessions tonight
   (play-1797401997 / -403104 / -403508) have none either, so a skipped draw is not the only form the glitch takes.
7. [measured] The `nvn.gpl: libraries ahead: programs set N` counter (nvnProgramSetShaders calls) in run 1: 2499 at 140.5 s,
   2719 at 144.5 s (cutscene start), 2777 at 146.5 s (the cut to Juju at ~145.3 s), 2837 at 148.5 s. The game sets program
   shaders right at the cut, while frames recorded before it are still being replayed.
8. [read in code] `nvnCommandBufferBindProgram` (RT `src/gfx/nvn/api_cmd_state.cpp:155-163`) records only the `Program*`
   (`P_BindProgram`, `nvn_cmd.h:46`); the replay reads `p.program->stage[st]` when it replays the bind
   (`nvn_replay.cpp:7622-7626` and `7841-7848`), i.e. the program's shaders at replay time, not at record time. On the game
   thread `nvnProgramSetShaders` (`api_program.cpp:143-185`) rewrites the same object in place: it first sets all six
   `p->stage[]` to null, then fills them one by one, with no lock or atomic publish. A bind recorded before a SetShaders on the
   same program and replayed after (or during) it draws with the new (or no) shaders: wrong vertex layout / attribute meaning
   -> stretched triangles, black shading; caught mid-update -> `stage[kVertex] == nullptr` -> evidence 6. On NVN hardware a
   bind copies the program's state into the command memory at record time, so rewriting a program later does not touch
   recorded commands. `Program::serial` is incremented by SetShaders but read nowhere.
9. [read] Grass: the glitch frame's grass is right and the broken geometry is the character models; the dense grass draw
   (0060) and the pool / stream (0064) write only grass instance records. Run 2 (all grass changes off) was clean, but so were
   3 of 4 baseline runs, so it neither convicts nor clears grass by itself.
10. [measured] 2026-12-16 loop of the repro script with `nvn.bind_snapshot=0, nvn.trace_program_rewrite=1` (old live-read
   behaviour, user ini, -DebugMode; settings: those two keys `(-Set)` over the user ini), shots every 10 frames, scanned with a
   dark-pixel outlier test per shot (the glitch frame had 3x its neighbours' count) plus the log. 5 runs completed (the machine's
   run queue was busy with other agents' soaks; runs 6-8 did not start in reasonable time and were cancelled):
   | run | glitch in shots | `program rewrite: bind` lines | SetShaders-on-bound lines (first 20 logged only) | where |
   |---|---|---|---|---|
   | 20261216-004122 | no | 1 (stage 0, live = null) | 20 | 103.5 s, map load |
   | 20261216-005017 | no | 0 | 20 | |
   | 20261216-005531 | no | 2 (stage 1, live = null) | 20 | 146.68 s, ~1.4 s after walk end = the cut to Juju |
   | 20261216-011611 | no | 0 | 20 | |
   | 20261216-012602 | no | 1 (stage 0, live = null) | 20 | 146.28 s, the cut window |
   No `draw without a vertex shader` line in any. So: no glitch in 5 runs (the base rate ~1 in 4 makes that unremarkable), but
   in 3 of 5 runs the replay read a program whose live stage was null (caught between SetShaders' null-out and fill) for a bind
   recorded under the previous serial, two of them in the cutscene's cut window. The race of evidence 8 is real and fires at the
   cut. What it did on screen in those runs (one dropped draw, 10-frame shot cadence) was not visible. The black-spike form
   needs the live program to hold another program's shaders instead of null, not seen yet.

11. [user] 2026-12-16 ~12:29, installed dev @ 480e7f8 (bind_snapshot on by default; push_uniforms, ubo_only_rebind on),
   user ini (shadow_scale 4, DLSS, grass x4, mirror_capture on, present_ahead 1), OBS open, once through the cutscene: still
   exploding vertices, "less egregiously": a bit on Sharla at the cutscene's start, a bit on the far background cliffs, and on
   Reyn's body. Log `F:\Games\XB\work\logs\play-1797452822.log` (ma0301 from 105.9 s, exit 263 s): no `draw without a vertex
   shader`, no warning but one hitch at 161.5 s (61.6 ms, texture uploads). The cliffs are static terrain, not characters:
   the program-rewrite race (evidence 8) is at most part of it. Suspects left: `mirror_capture` (Fix step 1), and the newer
   `[nvn] push_uniforms` / `ubo_only_rebind` (the user also saw brief flashes at a warp to the Soldiers' Training Ground
   the same day, unconfirmed). Fix still on dev as an NVN-correct change.

12. [read] Upstream issue MorpheusCode117/xc1de-ns2-recomp#13 "Vertex Explosions in cutscenes" (2026-12-13, open, no
   replies): upstream release 0.0.3 (f814202), RTX 5080, 60 fps, render scale 1.5, DLSS; in the Event Theater cutscenes
   "Seizing The Future" (ch. 1), "The Sword of Future Sight" (ch. 2) and "The Youths Set Out", four videos. Their log
   (downloaded to the session scratchpad, not kept): `push_uniforms = false` (descriptor sets), pool mirrors in use, no
   `bind_snapshot` (not in 0.0.3), no 4K / shadow_scale 4 / grass x4, no OBS mentioned. So the glitch is in the upstream
   runtime, independent of push_uniforms / ubo_only_rebind and of our grass, shadow and MT-replay work, and the bind snapshot
   does not cover it. Better repro: the Event Theater (main menu > Extras) replays a named cutscene on demand.
13. [measured] 2026-12-16 (investigator, cutscene-vertex): the four upstream #13 videos (960x540 60 fps, downloaded to the session
   scratchpad, not kept) frame by frame: (a) Dunban close-up after the Monado scene ("Seizing The Future"): thin black
   slivers from his hair to the screen edge on 5 of 20 consecutive frames, clean frames between; (b) the cut from a wide
   battle shot to a Dunban close-up: one frame with a huge dark triangle; (c) Dickson / Dunban / Mumkhar two-shot: for ~1 s,
   whole-screen dark-navy (the scene's fog colour) wedges on about half the frames, alternating with clean frames. So the
   form is: vertices thrown to infinity (w ~ 0 or huge: triangles across the screen, filled with fog colour / black), on some
   frames of a shot and not on the next ones, alternating. Alternating good / bad frames point at per-frame data (ring
   buffers) read in the wrong frame, not at a broken mesh or a CPU math error (those would be steady). The upstream log
   says `nvn.pool: mirror_capture: off` (so acquire_wait on, present_ahead 0 there): **the glitch does not need
   mirror_capture**. Repro place: "Seizing The Future" = 未来を掴む者 = Event Theater > メインストーリー > 第一章, second entry,
   reachable with fixture `film-0027` and the menu path of `tests/tt/film_0027.tt` (issue 0027).
14. [read in code] Where a GPU read can see bytes of the wrong frame with mirror_capture on (RT `src/gfx/nvn/nvn_gpu_pool.cpp`):
   pages the CPU wrote are captured on the game thread at each submit call (`mirror_capture_take`, :1695), but (a) a page's
   **first use** is copied from the pool's live bytes on the render thread at replay time (`cap_ensure_slow`, :1325-1361,
   `std::memcpy(u.ptr, m.pg->base + p * kPageBytes, ...)`), so with the render thread behind the game the copy can hold a
   later frame's bytes; pages become "first use" again after `[nvn] mirror_valid_s` (60 s unused) or Map/UnmapPhysicalMemory;
   (b) heap (non-VAMM) mirrors are skipped by the submit capture (:1712, "heap pools: the replay") and are read at replay;
   (c) any escape (`LIVE reads (escapes)` in the 10 s `mirror_capture` log line) reads the live pool at GPU time. In the
   user's session of evidence 11 (`play-1797452822.log`) all escape counters are 0 every 10 s, first-use copies 0.1-33 MiB
   per 10 s (33 MiB at the map load, 1-2 MiB during the cutscene). [read] / [measured: log]
15. [measured] Event Theater repro runs (installed DLL dev 480e7f8 = `-Build <main>\build\rt`, `-Save film-0027`, `-UserIni`,
   `-DebugMode`, script = the menu path of `tests/tt/film_0027.tt` then `@shot` every 10 frames for 1700 shots through
   未来を掴む者; scanned with a transient-pixel test: pixels unlike both neighbour shots while the neighbours agree, top
   candidates looked at). summary.json `settings`: the install's ini values `(ini)` (3840x2160, DLSS K, shadow_scale 4,
   grass_distance 4, grass_dense_max 2.5, mirror_capture / present_ahead / snapshot_instances `auto`,
   mirror_gfx_storage_writeback 0), `xc1de.fps 120 (agent-run)`, plus the `-Set` keys below. Runs in
   `F:\Games\XB\work\sandbox\cutscene-vertex\runs\`.
   | run | -Set | result |
   |---|---|---|
   | 20261216-132747 | (none) | unusable: the display reports HDR now, `-UserIni` runs in HDR, every shot is an HDR capture that holds the present ~2.7 s |
   | 20261216-133426 | `hdr.mode=off` | 1700 shots, 99.5 fps: **no exploded geometry** in any top candidate (motion, flashes and Dunban's breathing only) |
   | 20261216-134240 | `hdr.mode=off`, no shots, desktop recording | unusable: the sandbox game is not on the visible desktop (the recording was deleted) |
   | 20261216-135027 | `hdr.mode=off, nvn.mirror_capture=0` | **reproduced, heavily**: shots s0884-s0895 (the "ダンバン まさか貴様!?" close-up, ~120 frames) all show Dunban's hair shattered into black polygons over his face and black wedges to the screen edge, every shot; the upstream #13 form. Kept: `keep\s0884-s0895.png` |
   | 20261216-135723 | `hdr.mode=off, nvn.mirror_capture_at=replay` | clean, the same close-up too (`keep\s1237-s1249.png`): taking the CPU's writes at replay instead of at submit does **not** bring it back, so it is not "the CPU wrote the next frame before the replay" |
   | 20261216-140435 | `hdr.mode=off, nvn.mirror_capture=0, nvn.mirror_cpu_snapshot=0` | **clean**, the same close-up too (`keep\s0838-s0847.png`): with the copies off, the replay-time CPU snapshot is what breaks the hair |
   The close-up starts right after a burst of small new pools (16-56 KiB, flags 0x64, at ~237.3 s in every run: `device-local
   copy` lines), so the broken mesh is fresh per-scene data.
   Note: a shot waits for the GPU to finish its frame (`vk_renderer.cpp:1013-1020`, `vkWaitForFences`), so shots drain the
   render thread's lead every 10 frames: the sandbox shots understate anything that needs the render thread to lag.

16. [measured] 2026-12-16 (xc1de-feature, cutscene-vertex, Fix 1-2 attempt). All runs: `-Save film-0027 -Script
   tests\tt\event_theater_0073.tt -Seconds 270-420 -DebugMode -UserIni`, branch DLL; summary.json `settings`: the install's ini
   (`(ini)`: mirror_capture / present_ahead / snapshot_instances `auto`, mirror_gfx_storage_writeback 0), `hdr.mode off (-Set)`,
   `nvn.mirror_capture 0 (-Set)`, plus the keys below. The script never reaches `@pass` in 300 s (shots are slow), so agent-run says
   FAIL "no testtools result.json"; frames, errors 0 and the shots are fine. Scan: shots whose subtitle matches the close-up, share of
   near-black pixels in the left half (clean ~0.02-0.03, broken 0.1-0.8), the worst ones looked at. Run 143033 had the user's OBS
   capture attached (closed ~14:50); the rest ran without it. Runs in `F:\Games\XB\work\sandbox\cutscene-vertex\runs\`, close-up
   frames in each `keep\`.
   | run | build | extra -Set | close-up |
   |---|---|---|---|
   | 143033 | bd9ce04 probe only | trace_vb_clobber=1 | **broken** (s0898-0902, dark up to 0.68) |
   | 144448 | 457843f Fix 2 (refuse snapshot over in-flight GPU writes; rebind after a GPU write over a served snapshot) | trace_vb_clobber=1 | **broken** (s0887-0890) |
   | 145404 | 517e266 + compute copy-backs mark gpu_wr, held results (gpu_new) refuse snapshots | trace_vb_clobber=1 | **broken** (s0835, smaller wedge) |
   | 150526 | 6ae77be | snap_paths=2 (only the uniform-block snapshots) | **broken** (s0903-0908): the UBO snapshot path alone breaks it |
   | 151550 | ca3cb86 | snap_paths=2, trace_vb_clobber=1 | did not reach the close-up (probe slowed it); kind 5 = 0 over ~1M UBO block snapshots |
   | 152139 | 25cc1cf | same, -Seconds 420 | close-up not matched by the scan; kind 6 fires constantly (millions): not discriminating |
   | 153104 | 38757ef | submit_at_flush=1 | **broken** (s0890-0896: hair shards over the face) |
   | 153903 | 6b8a2b3 uniform blocks resolved with the 64 B slack | (none) | **broken** (s0893-0897) |
   Probe findings (trace_vb_clobber, capture off): [0] ~10k "snapshot over in-flight GPU write" in 300 s, all uniform reads (use 2) of
   pool 0x2144F80000 +0x1c00 64 B (the issue-0011 draw-once gate page, written by a graphics storage write earlier in the same
   submission) and of pool 0x2145182000 +0x31e2xx/+0x3900 16 B; [1] ~5k "GPU write over a served snapshot", the gate (storage) and
   transform-feedback writes at 0x2145182000 +0x31e400 256 B (xfb buffer 0x2145185a00 region). Neither is a vertex read, neither
   bursts at the close-up (steady ~10/s from the title on), and fixing both (457843f) did not change the close-up: they are real
   ordering errors of the snapshot path but not this glitch. [5] = 0: the bytes a uniform snapshot served never changed before its
   submission's recording ended (no concurrent CPU write during the replay). [2]-[4] are capture-mode kinds (0 here; capture-on runs
   not made, see History).
   So [measured]: the culprit is the uniform-block CPU snapshot (`resolve_read` with kReadUniform, 4 KiB page blocks + exact
   snapshots, nvn_gpu_pool.cpp); not the VB/IB snapshot, not concurrency during the recording, not "game writes after submit, before
   flush" (submit_at_flush did not help), not the 64 B over-read clip of an exact snapshot. [read, not tested] candidates left:
   (a) the pool's GPU import and its host view `m->pg->base` differ for these pages (VAMM alias window: a snapshot reads the alias view,
   the GPU reads the pool import); (b) the shader reads more than 64 B past the declared block size (the pool binding then still has
   real bytes behind it within `br.avail`, a snapshot has the upload ring's next allocation or the page end); a probe: for UBO binds served from a snapshot,
   log shaders whose reflected block size exceeds bind.size + 64; A/B: resolve uniform blocks with the shader's reflected size (or the
   full 64 KiB like the pool); (c) uniform data the GPU itself writes with a path that sets neither gpu_wr nor gpu_new.
17. [measured] 2026-12-16 (xc1de-feature leg 2, cutscene-vertex). New script `tests/tt/event_theater_0073_closeup.tt` (menu path,
   110 s without shots, then 400 shots every 10 frames; the scene runs on the clock, so frame waits do not place it): the close-up is
   s0122-s0141, ~4 min per run. All runs `-Save film-0027 -DebugMode -UserIni`; summary.json `settings`: the install's ini (`(ini)`,
   mirror_capture / present_ahead / snapshot_instances `auto`, mirror_gfx_storage_writeback 0), `xc1de.fps 120 (agent-run)`,
   `hdr.mode off (-Set)`, plus the keys below. Verdict: near-black share of the upper right of each close-up shot (clean 0.03-0.10,
   broken 0.3-0.9) and the frames looked at. Runs in `F:\Games\XB\work\sandbox\cutscene-vertex\runs\`, sample frames in `keep\`.
   | run | build | extra -Set | close-up (s0122-s0141) |
   |---|---|---|---|
   | 155123 | kind 6 reworked | mirror_capture=0, trace_vb_clobber=1 | not reached by the shots (first script timing); probe data below |
   | 161200 | same | mirror_capture=0 | **broken**, alternating: 9 of 16 shots (s0126/7, 132, 134-137, 139/40), clean between (the upstream #13 form) |
   | 161840 | + snap_paths bit 16 | mirror_capture=0, snap_paths=31 (uniform snapshots copied by the GPU from the pool at the start of the submission, not memcpy at record time) | **broken** (s0124, 131, 133/4, 136, 138) |
   | 162458 | + snap_paths bit 32 | mirror_capture=0, snap_paths=47 (no uniform snapshot over any page a GPU write ever touched: 57k reads, the gate page and pool 0x2145182000 +0x3c00 next to the xfb buffer) | **broken** (s0124-6, 128, 130-133, 135, 137) |
   Conclusions: (b) refuted [read]: the descriptor range is `min(bind.size + 64, br.avail, 65536)` in both the pool and the snapshot
   path (a block snapshot's avail >= the read when it fits the page, an exact one's avail = the read), and robust UBO access is on
   (`uboRobustness 2` in the log), so a read past the range gives zero in both; the reflection has no block size anyway (the
   translator declares every c[] bank as the full 64 KiB). Not "bytes as of the recording": a snapshot of the pool's bytes as of
   the GPU's start of the submission (run 161840) breaks it the same. Not tracked GPU writes (run 162458). Left: the bytes change
   between the submission's GPU start and the draw's execution, by (1) a GPU write in the submission that sets no `gpu_wr`
   (an untracked path: storage writes past the bound size, a second queue, ...) or (2) the CPU writing the pool while the GPU runs
   the submission (the pool path then reads those late bytes, and they are the right ones). Kind 6 reworked (in-flight check
   at every recording end) shows (2) happens all the time for camera-like blocks (0x2146715100 304 B: the next frame's view data
   written ~20 ms after the recording, while its submission is still on the GPU), i.e. the game's double buffering is one frame
   short of our GPU lag; which block the hair reads is not identified. Open contradiction: capture mode (bytes captured at submit,
   or at replay) is clean in the sandbox, so if (2) were the cause capture mode should break too, unless its copies of these pages
   are refreshed in GPU order after the late writes. Next step: find the hair's draw (trace the close-up frame: `[nvn] trace_frame`)
   and its uniform blocks, then compare, per block, snapshot vs pool at GPU completion.

18. [measured] 2026-12-16 (xc1de-feature leg 3, cutscene-vertex). Same script/fixture/flags as evidence 17 (`-Save film-0027 -Script
   tests\tt\event_theater_0073_closeup.tt -Seconds 300 -DebugMode -UserIni`); summary.json `settings`: the install's ini (`(ini)`,
   mirror_capture / present_ahead / snapshot_instances `auto`, mirror_gfx_storage_writeback 0, DLSS K, 3840x2160, shadow_scale 4),
   `xc1de.fps 120 (agent-run)`, `hdr.mode off (-Set)`, `nvn.mirror_capture 0 (-Set)`, plus the keys below. Verdict: contact sheets of
   the close-up shots looked at (the close-up's shot numbers move between runs; the probe runs are slower, see the column).
   | run | extra -Set | close-up |
   |---|---|---|
   | 165539 | snap_paths=79 (bit 64: read-only graphics storage buffers also from a CPU snapshot, so a draw's UBO and SSBO bytes are of one moment) | **broken** (s0126/7, 130-132, 134, 137-140) |
   | 170136 | sync_scope=0 (queue fences / acquire syncs cover every queue's newest work) | **broken** (s0107-111, 114) |
   | 170945 | trace_vb_clobber=228 (kind 7, window 228-268 s) | close-up between two shots (probe slows the game); probe data below |
   | 171716 | trace_vb_clobber=230 (kind 7 + slack counts) | probe data below |
   | 172415 | trace_vb_clobber=230 (kind 7 + snapshot-memory check) | probe data below |
   | 173037 | mirror_cpu_snapshot=0, snap_paths=143 (bit 128: no 64 B slack: uniform blocks bound with their declared size) | **broken** (s0133, 134, 136, 137; smaller shards): the pool path, clean with the slack (evidence 15 run 140435), breaks without it |
   Kind 7 (probe, trace_vb_clobber = N >= 2): every uniform read served from a snapshot in the window, compared with the pool over its
   declared size at the end of its recording and at every later recording end while its submission is in flight: **0 of 761,567 reads**
   (873 shader/stage/slot/size classes) changed in their declared bytes, before or after the recording. The 64 B **slack** past the
   declared size changes in flight for about half the reads of the vertex-stage 240 B blocks (slots 1-3, dozens of shaders; first
   difference at +0x100, i.e. the next 256 B allocation: matrix rows of another object or of the next frame). The snapshot's own memory
   (upload ring) never changed while its submission was in flight (the "by GPU completion" lines are slot reuse after a 160 ms+ stall,
   72 slots ~ 6 frames: false positives).
   So [measured]: the declared bytes of the snapshot and of the pool are the same; what differs is the slack, and the hair's vertex
   shader reads past its declared block (zeros there break it, run 173037; the record-time bytes there break it, every snapshot run;
   the bytes at GPU time are clean, run 140435). Not the cause: SSBO/UBO time mixing (165539), the NVN2 sync scope (170136), a CPU
   or GPU write over the snapshot memory (172415), CPU writes to declared uniform bytes in flight (kind 7).
   Open [not measured]: why capture mode (copy refreshed at submit) is clean when the record-time snapshot is not; which shader is the
   hair (not needed for the fix below).

19. [user] 2026-12-16 ~20:55-21:05, installed dev @ 16d31b8, user ini (capture on, auto), Gaur Plain cutscene (logs
   play-1797483291 / -483323 / -483448): after Shulk's vision, camera to Sharla: background cliff textures flicker (z-fighting-like);
   then from Juju's shot through Sharla embracing Juju: quick vertex explosions, all in that stretch. With
   `[nvn] mirror_gfx_storage_writeback = 1`: worse, same stretch. With `[nvn] present_ahead = 0`: **none in the cutscene**, some
   after control returned. So form B depends on present_ahead (the render thread presenting a frame ahead): a timing-dependent
   read of game memory. Also: grass pokes through Juju's buggy in that cutscene (not compared with the console). Correction
   (user, 21:45): the checklist's step 2 was the **Event Theater** close-up check of part A, not Gaur Plain: with mirror_capture 0 +
   present_ahead 0 + mirror_gfx_storage_writeback 1 on 16d31b8 (log play-1797483826): graphical artifacts already on the title
   screen and **severe vertex explosions in the Event Theater cutscene**. So part A's fix is NOT confirmed in real play: the sandbox
   regression runs (mirror_capture 0, present_ahead auto = 0) were clean, but their shots wait for the GPU every ~10 frames
   (vk_renderer.cpp:1013-1020), which removes the render-thread lag of real play; the user's run also had writeback 1. Every sandbox
   "clean" verdict on this issue is therefore weak: a detection method without a GPU wait is needed (issue 0089 / vertex-explosion
   plan).

20. [user + log] 2026-12-16 ~22:02-22:08, dev 16d31b8, defaults (mirror_capture on, present_ahead 1), `[hdr] mode = off` in
   controls.ini, while streaming to the Ayn Thor: no explosions in the Gaur Plain cutscene nor at the start of the Event Theater's
   "Seizing The Future". Log play-1797487379: `scene SDR`, swapchain **1920x1080** sdr8 (window on the stream's virtual display),
   render scale 3.000, 115 fps mean, 1% low 80. Two things changed at once vs the failing sessions (play-1797484167: HDR10 3840x2160
   swapchain, scene HDR): HDR off AND the output 1080p instead of 2160p. Every sandbox run so far was also SDR 1080p (issue 0091:
   the sandbox window opens on the virtual display, the HDR monitor is off), which fits form B never reproducing there. Next split
   (user, at the 4K monitor): HDR off at 3840x2160; and the sandbox with the HDR monitor on and primary.

21. [user + log] 2026-12-17 ~08:17-08:21, dev 16d31b8, defaults (mirror_capture on, present_ahead 1), at the 4K monitor with HDR
   off: **explosions still seen** (Gaur Plain). Log play-1797524279: `HDR: mode 0, scene SDR`, swapchain **3840x2160** sdr8, render
   scale 3.000, ma0301, 115.7 fps mean, 1% low 90-101. HDR is ruled out. The clean Thor run (evidence 20) had the same render scale
   3.000 and fps; only the swapchain (1920x1080) and the final output pass differed, so the 4K output is a weak suspect and that
   clean run may have been chance (form B is intermittent). The one switch that removed form B in real play is still present_ahead 0
   (evidence 19). (The user had also edited the repository's development copy of controls.ini, which the game does not read; the
   install's copy, written by the F1 page, already had `mode = off`.)

22. [measured] 2026-12-17 (xc1de-investigator, vertex-form-b). **Form B reproduces in the sandbox at 4K, with present_ahead 1 AND 0.**
   DLL: `-Build <frame-strip worktree>\build\rt` (dev 16d31b8 code + the 0091 strip, build-info 576ba12 + review fixes, the installed
   code plus the strip; no build in this leg). All runs `-Save cutscene-glitch -Seconds 250 -DebugMode -UserIni -Strip 2 -Set
   shot.strip_from=13500,shot.strip_to=25500` and a strip variant of the fixture script (the input path of `cutscene_glitch_0073.tt`, no
   `@shot` between `@shot loaded` and the end: `stick left 0 1`, `wait 600`, `stick left 0 0`, then `wait 9600`; the next leg should
   commit it as `tests/tt/cutscene_glitch_0073_strip.tt`). summary.json `settings` (all runs): the install's nxrt.ini (`(ini)`: am.resolution
   / window 3840x2160, shadow_scale 4, DLSS K, grass_distance 4, grass_dense_max 2.5, grass_extra_mb 96, heap_probe 5, mirror_capture /
   present_ahead / snapshot_instances `auto`, mirror_gfx_storage_writeback 0), `xc1de.fps 120 (agent-run)`, `debug.enabled 1 (agent-run)`,
   memory.limit_gb 24 / earlyz / quad_split / front_face_mode (launch.env), `shot.strip_from/to (-Set)`, plus the key below. First log
   lines of every run: `HDR: mode 0, scene SDR`, `swapchain 3840x2160 ... (sdr8)`, `mirror_capture: on (auto ...)`; WALK start at ~139 s
   (~frame 14800), the cutscene from ~frame 15600 to the end of the strip.
   Detection: `strip_scan.py --min-px 150` (the default 2000 flags only camera cuts, walking and particles: 201 flags in run 1, none an
   explosion), then **isolated one-frame flags** (no other flag within +-6 frames) with >= 400 outlier pixels, each looked at as a
   prev|frame|next triplet (strip frames are 480x270).
   | run (sandbox vertex-form-b) | extra -Set | fps mean (10 s lines) | isolated flags >= 400 px | explosion |
   |---|---|---|---|---|
   | 20261217-082518 | (none: present_ahead 1) | ~116 | 19480 (1093 px) | **yes**: frame 19480, Juju in the buggy (the user's "Juju's shot"): a long brown bar from his face to the right and blue strands down his chest; frames 19478 / 19482 clean (`strip\explosion_019480.png`) |
   | 20261217-083252 | `nvn.present_ahead=0` (log: `present_ahead = 0`) | ~107 | 16532 (camera cut in the vision), 17390 (1160 px), 17536 (blink) | **yes**: frame 17390, Juju bent over the wheel: stretched brown triangles from his hair down to the wheel; 17388 / 17392 clean (`strip\explosion_017390.png`) |
   | 20261217-084009 | `nvn.mirror_capture_at=replay` (present_ahead 1) | ~116 | 17574 (camera cut in the vision) | not seen (1 run: weak) |
   So [measured]: present_ahead 0 does **not** remove form B (one counterexample is enough); the user's clean present_ahead 0 cutscene
   (evidence 19) and the clean Thor run (evidence 20) were most likely chance: the sandbox shows about one explosion frame per cutscene
   at strip 2 (half the frames looked at), i.e. one or two per cutscene, easy to miss or not to get in one try. Every earlier "form B does
   not reproduce in the sandbox" verdict used GPU-waiting `@shot`s; with the strip it reproduces in the first run. The broken mesh is again
   **hair** (Juju's), like part A's Dunban hair, and it is one frame long. Strip files deleted (3 GB each); the run folders keep
   `strip\scan_min150.txt` and the triplet PNGs.

23. [measured] 2026-12-17 (xc1de-feature, vertex-form-b, DLL 0f532cc: dev 16d31b8 + strip + `cap_ubo_slack`). **H1 (uniform slack in
   capture mode) is refuted; the capture's uniform bytes must stay (binding them from the pool is far worse).** Every run:
   `agent-run -Save cutscene-glitch -Script tests\tt\cutscene_glitch_0073_strip.tt -Seconds 250 -DebugMode -UserIni -Strip 1 -Set
   shot.strip_from=16500,shot.strip_to=21000[,key]`; summary.json `settings` as evidence 22 (the install's nxrt.ini: 3840x2160, DLSS K,
   shadow_scale 4, grass_distance 4, mirror_capture / present_ahead `auto` (on / 1), mirror_gfx_storage_writeback 0; `xc1de.fps 120`,
   `debug.enabled 1`, `shot.strip*`) plus the key below; all PASS, errors 0, ~116 fps (10 s lines), swapchain 3840x2160 sdr8.
   Detection: `strip_scan.py --singles` (new: isolated one-frame flags >= 400 px, no flag >= 150 px within +-6 frames; triplets in
   `strip\singles`), every single looked at by eye. The `ジュジュー!` dust shot (~17080-17250) gives 1-2 false singles per run (dust).
   | key | runs | strip_singles | real one-frame explosions seen |
   |---|---|---|---|
   | (default) | 085320, 090528, 091727 | 1, 3, 3 | **1 in each run**: Sharla's hair, a brown wedge to the right (19338); Juju's hair, a brown wedge down to the wheel (18429, 18541) |
   | `nvn.cap_ubo_slack=1` (copy ensured over declared + 64 B slack) | 090127, 091328, 092524 | 4, 6, 1 | **6**: Juju's hair bar (19660, 18717), black spikes beside Sharla (20372, 20380), blue strands on Shulk's hair (17887, 17994) |
   | `nvn.cap_ubo_slack=2` (vertex-stage blocks from the pool) | 085723, 090928, 092125 | 7, 3, 7 | **much worse**: whole-frame garbage (streaks, flat colour) on 7 frames, Juju's hair wedge (19705, 19701) |
   | `nvn.mirror_gfx_storage_writeback=1` | 093018, 093417, 093816 | 2, 3, 2 | **4**: Juju's hair bar (20132, 18630), the buggy's roll cage flat blue (19376), small (19471) |
   | `nvn.mirror_capture_at=replay` | 094256, 094655, 095053 | 5, 1, 3 | **6**: Juju's hair wedges (18661, 18692, 19543), brown wedges beside Sharla (19187, 19026, 19044) |
   So [measured]: (1) the slack is not the cause in capture mode (`cap_ubo_slack=1` is no better); (2) in capture mode the declared
   uniform bytes do change in flight (pool at GPU time = garbage), so the capture is needed for uniforms and part A's snapshot-mode
   finding does not carry over; (3) graphics storage write-back (opening (1) of Root cause B) does not remove it; (4) when the CPU's
   writes are captured (submit vs replay) does not matter either (evidence 22's one clean replay run was chance). The broken meshes are
   not only hair: the buggy's roll cage drew flat blue for one frame (a material / colour input, not only positions), Shulk's hair got
   blue strands. Base rate with the strip at every frame: about one real explosion per run (3 of 3 default runs).
   Without the capture: run 20261217-095526, `nvn.mirror_capture=0,nvn.mirror_cpu_snapshot=0` (log: `mirror_capture: off`,
   `present_ahead: 0 (auto: mirror_capture is off)`), ~74 fps, so the strip covered frames 16500-19334 only (agent-run died at the timeout,
   issue 0092: no summary.json; scanned by hand): singles 17936 (a black wedge across Shulk's jacket, real) and 18769 (a strand of Sharla's
   hair displaced, small). **Form B shows without the capture and without CPU snapshots too** (1 run; device copies of valid pages are
   still served in that mode). `nvn.pool_mirror=off` (no mirror at all) is no A/B: device lost in all 3 runs (100049, 100511, 100956;
   `devicelost ... no_chunk`), strip empty.

24. [measured] 2026-12-17 (xc1de-investigator, vertex-form-b, DLL b0b5d46 of evidence 23, no build). **H2 "the 120 fps patch" and
   native_blend are both refuted: form B shows at 60 fps (framerate feature not armed) and with `native_blend=0`.** Every run
   `agent-run -Save cutscene-glitch -Seconds 250 -DebugMode -UserIni -Strip 1`; summary.json `settings`: the install's nxrt.ini (`(ini)`:
   3840x2160, DLSS K, shadow_scale 4, grass_distance 4, grass_dense_max 2.5, **native_blend 1**, mirror_capture / present_ahead `auto`,
   mirror_gfx_storage_writeback 0, debug.enabled 1), controls.ini copied (`[display] fps_limit 116`), plus the `-Set` keys below. fps in
   effect, from the logs: at `xc1de.fps=60` env `NXRT_NVN_PRESENT_INTERVAL_HZ=60`, no `frame rate: XC1 DE NS2 main recognised` line and no
   load guard (framerate.cpp leaves the game as it is at 60, framerate.cpp:438), hitch lines 59.4-59.8 fps; at 120 the `nominal rate ... =
   120` line, 115-116 fps. Native blend in effect: the `pose blend: host code` line is in the native_blend 1 runs only.
   Detection: `--singles` undercounts bursts (a cluster of explosions is not "isolated"; run 102738: 5 singles, 16 real), so each strip
   was rescanned for **peaks**: outlier count >= 300 px and >= 2x both neighbours (per-frame counts in `strip\counts.csv`, peaks in
   `strip\peaks.txt`, triplets in `strip\trip`; scratch scripts, not committed). At 120 fps the peaks were all explosions except the
   `ジュジュー!` dust shot (~17200-17410); at 60 fps the walk's 30 Hz leg motion also peaks (every other frame, 8604-8632). Looked at by eye.
   | run | keys (`-Set`) | strip window | real one-frame explosions |
   |---|---|---|---|
   | 101947 | `xc1de.fps=60` (native_blend 1) | 7500-11500 | **0** (7 peaks, all walk motion). FAIL "no testtools result.json": the script's `wait N` counts frames, so at 60 it did not reach `@pass`; the buggy shots were covered (frame 8612 seen) |
   | 103319 | `xc1de.fps=60` (native_blend 1), script with halved waits | 7500-11500 | **10**: Sharla's black hair, wedges / spikes beside her face (8649, 8653, 8670, 8676, 8687, 8698, 8705, 8730, 10896, 10905) |
   | 102738 | `xc1de.fps=120` (native_blend 1) | 16500-21000 | **16** in 2 s, Juju's hair close-up: brown wedges / bars to the wheel, blue strands (18511-18731) |
   | 104815 | `xc1de.fps=120` (native_blend 1) | 16500-21000 | **0** (2 peaks, both dust) |
   | 103813 | `xc1de.fps=120,xc1de.native_blend=0` | 16500-21000 | **1**: Juju's hair bar to the right (18639) |
   | 104332 | `xc1de.fps=120,xc1de.native_blend=0` | 16500-21000 | **~40** (46 peaks; 8 looked at, 7 real, 1 dust): Juju's hair wedges in Sharla's shots, a flat-blue patch on Juju's back (18746-20668) |
   So [measured]: (1) 60 fps with the game's own timing explodes too (103319), so the 120 fps patch (limiter period, nominal rate, load
   guard) is not needed for form B; (2) the host pose blend is not needed either (104332); (3) **the count is bursty per run**: a run has
   0-1 or a burst of 10-40 (one every 5-30 frames for several seconds, always the same character's hair in that run: Juju in 102738 and
   104332, Sharla in 103319). Per-run rates cannot separate the settings with 2 runs each; nothing here says native_blend or 120 fps make
   it worse or better. Strip raws deleted after the scans.

25. [measured] 2026-12-17 (xc1de-feature, vertex-form-b, DLL b0b5d46 of evidence 23; tools c2eecf0: `strip_scan.py --peaks`,
   `strip_peaks` in summary.json). **H3 (a dropped or narrowed NVN barrier) first arm: with full barriers no run exploded.** Every run
   `agent-run -Save cutscene-glitch -Script tests\tt\cutscene_glitch_0073_strip.tt -Seconds 250 -DebugMode -UserIni -Strip 1 -Set
   shot.strip_from=16500,shot.strip_to=21000[,keys]`, arms interleaved; summary.json `settings`: the install's nxrt.ini as evidence 24
   (3840x2160, DLSS K, shadow_scale 4, grass_distance 4, native_blend 1, mirror_capture / present_ahead `auto`,
   mirror_gfx_storage_writeback 0), `xc1de.fps 120 (agent-run)`, `debug.enabled 1`, `shot.strip*`, plus the keys below. Neither barrier
   key is in nxrt.ini; the install's controls.ini has `[display] fewer_gpu_waits = 1`, so arm 0 runs `pass_barriers = tracked`
   (play.cpp:1557) and `barrier_keeps_pass` at its default 1. All PASS, errors 0, ~115.7 fps (10 s lines). Peaks (`strip_peaks`) looked at by
   eye as triplets (`strip\peaks`); the dust shot (~17200-17410) and Reyn waving in the buggy shot (~16600-16640) peak in every run.
   | arm | runs | strip_peaks | real explosions |
   |---|---|---|---|
   | 0: defaults | 105728, 110553, 111350, 112149 | 3, 6, 6, 4 | 0, 0, **6** (Juju's hair: brown wedges / bars to the wheel, 18525-18662), **1** (Juju's hair bar, 18665) |
   | 1: `nvn.pass_barriers=full,nvn.barrier_keeps_pass=0` | 110126, 110951, 111749, 112548 | 0, 2, 0, 2 | **0** in all 4 (peaks: dust 17255, Reyn waving 16623-16634) |
   With the default runs of evidence 23-25 (6 of 9 exploded), 4 clean runs in a row by chance is ~1-6% (p 0.5-0.67 per run); suggestive, not proof. Cost of
   arm 1: none visible in the 10 s lines of this cutscene (115.5-115.7 fps both). Strip raws deleted after the scans.

26. [measured] 2026-12-17 (xc1de-feature, vertex-form-b, same DLL, runs and settings as evidence 25, interleaved). **Bisection: the
   dropped in-pass barrier (`barrier_keeps_pass`) is the trigger, not `pass_barriers`.**
   | keys (`-Set`) | runs | strip_peaks | real explosions |
   |---|---|---|---|
   | `nvn.pass_barriers=full` (barrier_keeps_pass 1) | 113010, 113811, 114606, 115357 | 11, 5, 4, 1 | **7** (Juju's hair wedges 18467-18607, a blue strand on the buggy 17928), 0, **1** (a brown wedge beside Sharla's face, 19688), 0 |
   | `nvn.barrier_keeps_pass=0` (pass_barriers tracked) | 113412, 114210, 115002, 115753 | 0, 4, 2, 6 | **0** in all 4 (peaks: dust 17211-17425, Reyn waving 16622-16630) |
   Together with evidence 25: `barrier_keeps_pass=0` 8 of 8 runs clean; `barrier_keeps_pass=1` 4 of 8 exploded (defaults 2/4, full
   pass barriers 2/4). Chance of 8 clean runs at p = 0.5: 0.4%. Fps the same in the 10 s lines (115.5-115.7).
   Reading (nvn_replay.cpp Op::Barrier, `barrier_in_pass` in nvn_replay_stats.h): a barrier in an open pass is dropped when no draw of
   the pass so far wrote memory (`g_pass_unsafe` false), no attachment is general / feedback and no report waits. That judges only
   the writes *before* the barrier (read-after-write); it does not see that a draw *after* it may write memory the draws before it
   still read (write-after-read). XC1DE barriers around its skinning draws (the comment at `barrier_keeps_pass`: a draw that writes the
   blended bone matrices the character draws read): the barrier before the next skinning draw orders the previous character draws'
   palette reads against its writes; dropped, the GPU may overwrite the palette while an earlier draw of the same pass is still being
   shaded (a burst: it holds while the same draws share one pass). Hypothesis, tested by the fix in evidence 27.

27. [measured] 2026-12-17 (xc1de-feature, vertex-form-b, DLL 982154a: the fix, see Fix). **With the owed barrier paid before the next
   writing draw, defaults (barrier_keeps_pass 1, pass_barriers tracked) are clean: 6 of 6 runs, 0 explosions.** Runs and settings as
   evidence 25 (no barrier key set).
   | runs | strip_peaks | real explosions |
   |---|---|---|
   | 120435, 120838, 121237, 121637, 122036, 122436 (the last with `nvn.replay_stats=600`) | 1, 2, 4, 4, 3, 2 | **0** in all 6 (peaks: the dust / sparkle shot 17208-17431, Shulk's hand at 17070 / 17093, Sharla talking 20990 (306 px, no wedge)) |
   `replay_stats` (run 122436, the cutscene's last three 600-frame windows): barriers/frame 283-341, of them **pass kept 95-114, paid
   before a writing draw 32-55** (so about half of the dropped barriers were followed by a memory-writing draw in the same pass or
   before the next full barrier), pass ended because its draws wrote memory 44-68, feedback attachment 107-124. All PASS, errors 0,
   115.4-115.8 fps (10 s lines, the 116 cap). Chance of 6 clean runs at the old rate (p = 0.5): 1.6%.

29. [measured] 2026-12-17 (xc1de-investigator, perf leg; recorded by the main session because the vertex-form-b worktree was
   removed mid-leg by another session's issue review). **The form B fix costs no fps in the Event Theater cutscene.** Script
   tests/tt/event_theater_0091_strip.tt on film-0027, `-UserIni -DebugMode`, `xc1de.fps=120`, 3840x2160 SDR fifo, no strip/shots,
   `nvn.frame_csv` on; window = "skip to the close-up" + 2 s to "shots end" (146.3 s, same in every run); OBS/GSM not running.
   Runs F:\Games\XB\work\sandbox\vertex-form-b\runs\ (csv in F:\Games\XB\work\perf0073\), interleaved:
   | arm | runs | cutscene mean fps | 1% low | worst ms | limiter wait ms/frame |
   |---|---|---|---|---|---|
   | (a) fix c8c6679 | 144502, 145917, 151341 | 115.6, 115.6, 115.5 | 83.4, 85.3, 80.7 | 45.7, 44.1, 60.9 | 5.12, 5.16, 5.11 |
   | (b) pre-fix (frame-strip DLL, 16d31b8 + strip) | 145006, 150403 | 115.4, 115.2 | 76.6, 67.9 | 81.5, 110.8 | 5.13, 5.12 |
   | (c) fix + `barrier_keeps_pass=0` | 145430, 150851 | 115.6, 113.9 | 82.6, 45.0 | 47.8, 249.7 | 5.12, 4.79 |
   1% low / worst swing by one-off streaming stalls (c2: one 255 ms replay frame on a 2.7 MB texture upload); mean and limiter wait
   hold within 0.2 fps / 0.05 ms. All arms hold the 116 cap with ~5.1 ms spare per frame. Not run: uncapped arms (`xc1de.fps=240,
   gfx.present_mode=immediate`), b3/c3, a replay_stats run for a9dc374 (optional; nothing points at the fix).
   The user's slower session (play-1797546486, ma1401 100-111 fps) was game-thread-bound: render thread idle 3-6 ms/frame, present
   0.4-2.8 ms, replay ~3.2 ms as in the sandbox (sandbox: idle 0.1, present 5.4 = limiter). Entered from in-game (Colony 9, 460 s)
   rather than the title; cause not established, not the fix (it changes replay/GPU work only). Next time: `[nvn] frame_csv` on and
   note the path into the cutscene.

30. [measured] 2026-12-17 (xc1de-investigator, perf leg 2). **Fix vs pre-fix again, with a clean pre-fix build: no difference.** Pre-fix
   DLL rebuilt from 44e8635 (the last commit before 982154a; throwaway worktree prefix-0073, removed after), so arm (b) of evidence 29
   no longer depends on the dirty frame-strip DLL. Same script, window and settings as evidence 29, plus `-Set xc1de.fps=240,
   gfx.present_mode=immediate` (swapchain present mode immediate, frame-rate target 240 confirmed in the log). Interleaved:
   | arm | runs | cutscene mean fps | 1% low | worst ms | limiter wait ms/frame | close-up fps / 1% low |
   |---|---|---|---|---|---|---|
   | fix c8c6679 | 152232, 153147 | 115.5, 115.7 | 79.8, 88.8 | 44.8, 40.3 | 4.90, 5.30 | 115.9 / 99.9, 103.6 |
   | pre-fix 44e8635 | 152701, 153634 | 115.5, 115.7 | 81.6, 89.8 | 50.0, 48.2 | 5.16, 5.37 | 115.9 / 102.1, 102.4 |
   **These runs were still capped at 116**: the install's controls.ini has `[display] fps_limit = 116`, which agent-run copies into
   the sandbox and no `-Set` key overrides (fps_limit is read only from controls.ini, play_config.cpp:459). So GPU time under the cap
   stays hidden. Bound [measured]: at the cap with present mode immediate, the presenting thread still waits ~5 ms per frame in the
   limiter in both arms, so GPU work per frame stays under ~8.6 ms with or without the fix. Uncapping needs a tooling change (an
   agent-run switch that writes `fps_limit = 0` into the sandbox controls.ini) or the user's own A/B. Not worth it for this issue:
   7 capped and 4 immediate runs show no difference, so the remaining question is only GPU headroom.
   **Correction to evidence 29 (the user's session):** play-1797546486 went back to the title map (ma0000 loaded at 439.6 s) and
   entered the Event Theater from the title, as the sandbox does (ma1401 at 460.7 s, the process ended at 582.7 s, i.e. the first
   ~122 s of the same cutscene). Config dump: same as the sandbox (only `fs.save_dir` and where `debug.enabled` came from differ);
   same swapchain (3840x2160 sdr8 fifo), DLSS output 2560x1440 preset 5, mirror_capture/present_ahead auto (on/1). The sandbox also
   sets `audio.volume=0` (sink still runs) and `nvn.shader_pack=0`. 10 s hitch lines aligned to the ma1401 load: user 100.5-110.9 fps
   with render thread idle 2.3-5.8 ms, present 0.4-3.6 ms, replay 3.1-3.7 ms; sandbox (run 145917, same DLL) 115.5-115.9 fps with
   idle 0.1-0.4, present 4.7-5.6 (the limiter), replay 2.9-3.6. Same replay cost, so the gap is upstream of the replay: the render
   thread waits for the game's frames. Cause [guess]: CPU contention in the user's session (OBS/GSM capture, other sessions'
   builds or runs at 14:28-14:37; no sandbox run of this leg overlapped it), or audio on. Not the fix: the fix changes replay/GPU work only, and
   the user's replay time matches the sandbox's.

## Root cause
**2026-12-17 leg 3 (vertex-form-b, evidence 25-27): form B is a dropped GPU barrier in the replay [measured: bisected and fixed].**
`[nvn] barrier_keeps_pass` (issue 0058, default on) drops a game barrier that arrives in an open render pass when no draw of the pass
so far wrote memory (`barrier_in_pass`: `g_pass_unsafe` false, no general / feedback attachment, no report waiting). That checks only
read-after-write. XC1DE barriers around its skinning draws (draws that write the blended bone matrices the character draws read): the
barrier before the next skinning draw orders the earlier draws' reads of the palette against that draw's writes (write-after-read).
Dropped, a later skinning draw in the same pass can overwrite matrices an earlier hair / body draw is still reading: one-frame wedges
and strands, in bursts while the same draws share a pass, at 60 and 120 fps, with or without native_blend or the capture (evidence
22-24), and on stock upstream (it has the same key). `barrier_keeps_pass=0` was clean in 8 of 8 runs against 4 of 8 exploding with it on
(evidence 25-26); `pass_barriers` (tracked / full) does not matter. With the fix, defaults are clean in 6 of 6 (evidence 27).
Not established: which resource exactly (palette UBO vs an SSBO) and whether every paid barrier is needed; the fix pays all of them.

**2026-12-17 leg 2 (vertex-form-b, evidence 24): not the frame rate, not the host pose blend [measured].** Form B shows at 60 fps with
the framerate feature not armed and at 120 with `native_blend=0`, and the other XC1 DE NS2 project on NVN-HLE reports explosions too
(upstream scan A5), so the game side is still the leading direction. New fact: **the explosions come in bursts per run** (0-1 or 10-40,
the same character's hair throughout the burst). A per-frame random race would spread them evenly; a burst fits a condition that holds
for seconds once it arises [guess]: an allocation / ring-slot placement of that character's skinning data (e.g. the palette lands
where something else is also written, or across the boundary the copy / pool page logic splits), or a phase lock between the game's
30 Hz animation tick (`anim::Blender::BlendSlots` blends tick poses at `t = (1/30 - s0) * 30`, docs/re/animation.md) and the frame.
Ruled out in the lifted code's memory model [read in code]: DMB/DSB are lifted as a seq_cst fence and LDAR/STLR as acquire / SC store
(`third_party/fefw-recomp/recomp/nxrecomp/lift/a64.py:253`, `:379`). Open, unchanged: which buffer the hair's skinning reads and whether
its guest bytes are already bad when the draw is recorded.


**2026-12-17 leg (vertex-form-b, evidence 23): H1 refuted [measured].** Neither the uniform slack (`cap_ubo_slack` 1: the copy over the
slack; 2: vertex blocks from the pool, far worse), graphics storage write-back, the capture's timing (submit / replay) nor present_ahead
(evidence 22) removes form B, and it shows with `mirror_capture=0, mirror_cpu_snapshot=0` (1 run). So the capture copy's staleness is no
longer the leading suspect. What the frames show [seen, 19 explosions]: always one frame; mostly hair (Juju, Reyn, Sharla, Shulk) stretched
into a wedge toward a point below or beside the character (the seat, the wheel, the hands); twice a flat-blue mesh or blue strands (the
buggy's roll cage, Shulk's hair). Wedges to a fixed point fit skinned vertices whose bone matrix reads as zero or garbage for one frame
(position collapses to the model origin) [guess]; blue fits a wrong colour / material input in the same draw [guess]. Open: which buffer
the hair's skinning reads (uniform palette, storage buffer, a GPU-written vertex buffer) and who writes it (CPU, a compute or vertex-stage
write earlier in the frame).

<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->
**2026-12-17 (vertex-form-b, evidence 22): form B narrowed [measured + read in code].** Form B reproduces in the sandbox at 3840x2160 with
the frame strip (no GPU waits): one-frame explosions of **Juju's hair** in the buggy shots, with `present_ahead` 1 (run 082518, frame
19480) **and 0** (run 083252, frame 17390). So it is not the render thread's lead (evidence 19's clean present_ahead 0 cutscene was chance),
not HDR (evidence 21), not 1080p vs 4K (never tested fairly: the earlier sandbox runs used GPU-waiting shots). Leading hypothesis H1
[read in code, not measured in capture mode]: part A's mechanism in capture mode. A hair vertex shader reads its uniform block past the
declared size (the 64 B slack, nvn_replay.cpp:3360-3361 `want = bind.size + kBlockSlack`); in capture mode `resolve_read`
(nvn_gpu_pool.cpp:2204) binds the capture copy via `mirror_capture_bind(gpu_address, size)` with the **declared** size, so the pages the
capture keeps valid (`cap_ensure`) and the bytes it copied (at the submit) are those of the declared block; the slack, the next 256 B
allocation, is in the copy as of the last capture of its page (or never copied when it lies on the next page), while the game writes it
later (evidence 18: the slack of 240 B vertex blocks changes in flight for about half of the reads). One run with
`mirror_capture_at=replay` (captures later) showed no explosion: consistent with H1, too weak alone (1 run, ~1 explosion per run baseline).
Open alternatives: [guess] a CPU write to the hair's vertex or skinning data that the capture of that submission misses (the strip cannot
tell the two apart; the probe below can).

**2026-12-16 leg 3 (evidence 18): part A narrowed [measured].** The hair's vertex shader reads its uniform block past the size the
game declared (the 64 B slack of nvn_replay.cpp's UniformBlock case, `kBlockSlack`); the bytes there belong to the next 256 B
allocation, which the game writes after our recording and before the GPU draws. The pool path reads them at GPU time (clean); a CPU
snapshot (`resolve_read`, kReadUniform, nvn_gpu_pool.cpp) serves them as of the recording (broken); zeros (no slack) break it too. The
declared bytes themselves never differ (kind 7, 0 of 761k reads). The text below is the earlier state.

**2026-12-16 (cutscene-vertex), two parts.**

A. The upstream #13 form (the heavy one) is found [measured, evidence 15: 1 run each way, the broken close-up on all 12
shots vs on none]: with `mirror_capture` off (upstream 0.0.3's default, and ours on a card whose copies' budget is under
1536 MiB) the replay-time CPU snapshot `[nvn] mirror_cpu_snapshot` breaks per-frame character geometry (Dunban's hair in
未来を掴む者); with the snapshot off the same scene is clean. Mechanism [read, not proven by a probe]: `resolve_read`
(RT `src/gfx/nvn/nvn_gpu_pool.cpp:1950-2020`) serves a vertex range that has a recently CPU-written page in its 512 KiB block
from a copy of the pool's host bytes taken when the draw is recorded. Vertex data the GPU itself writes in the same
submission (graphics-stage storage writes, XC1DE's per-frame skinned / morphed meshes, issue 0011's notes) is in host memory
only after the GPU ran, so the copy holds stale or other bytes. `gpu_wr_done` (:752) keeps out pages whose `gpu_wr` serial is
not complete, but `gpu_wrote` (nvn_replay.cpp:475, :3513) marks them only when the writing draw is recorded, and a block
already snapshotted earlier in the submission is served again from `blk_map` / the MRU (:1958-1976) without that check.
Which of the two applies here is [guess]; the probe below tells.

B. Our build (mirror_capture on, the user's) still shows a milder form (evidence 11) that the sandbox has not reproduced:
4 capture-on runs of the same cutscene were clean (default; `mirror_capture_at=replay`; `mirror_gfx_subpage=0`; plus
the 0073 Gaur runs, 1 in ~9). Shots drain the render lead (evidence 15 note), the user's play does not. In capture mode the
same class of fault has two openings [read, not measured]: (1) a capture of a page the CPU wrote also copies the pool's
stale bytes over GPU-written vertices that live only in the copy (`mirror_gfx_storage_writeback = 0`, XC1DE's default,
xc1de/src/boot.cpp:146); `mirror_gfx_subpage` (nvn_gpu_pool.cpp:1369-1507) protects only head/tail sub-pages of ranges
already seen as a vertex buffer, in the same submission, without recent CPU writes inside: the first frames of a new
mesh (a cut, a new LOD) are not covered; (2) first-use copies at replay (`cap_ensure_slow`, :1325) of new pools (bursts of
16-56 KiB pools at scene changes, evidence 15) read the pool's live bytes at replay time, after the game moved on.
Not the cause in capture mode: CPU writes landing between submit and replay in general (`mirror_capture_at=replay` clean).

Earlier hypothesis (program rewrite race, below) stays as hardening; it does not explain A (bind_snapshot is not in 0.0.3
either way, and the snapshot toggle alone flips A).

Narrowed (2026-12-15); the race is measured (evidence 10), its link to the black spikes is not. Leading hypothesis [read in code + measured correlation]: a record/replay race on
program objects in the RT's NVN back end. Draws recorded before the cut bind programs by pointer; when the cut loads Juju's and
Otharon's materials the game calls nvnProgramSetShaders (evidence 7) on program objects, possibly ones bound in frames the render
thread has not replayed yet; the replay then reads their new or half-written `stage[]` (evidence 8): characters drawn with another
program's vertex shader for 1-3 frames (the black spikes / black patches), or a draw dropped when caught between the null-out and
the fill (evidence 6). Intermittent because it needs the render thread to lag the game thread across the SetShaders; a GPU
readback on every frame (shots) removes the lag (evidence 3-4); the user's GPU load (4K + DLSS + OBS capture) makes the lag usual,
hence "every time". Not grass (evidence 9) [guess on the last point: grass is not excluded by measurement].
Open: whether XC1DE really rewrites programs that are still referenced by unreplayed frames (Initialize over a live program makes
a new `Program`, which is safe: the command list holds the old one), and "new tonight" (likely the first time the user saw this
cutscene on the recomp; the gaur-plain fixture is after meeting Juju, so ask).

## Fix
**2026-12-17 leg 3 (implemented, 982154a, RT nvn_replay.cpp / nvn_replay_stats.h).** A barrier dropped by `barrier_keeps_pass` is
now owed (`g_barrier_owed`) and paid before the next draw that writes memory (`pay_owed_barrier` in `begin_draw`, when the bound
program writes storage or transform feedback is active: the pass ends with a full barrier and the draw opens the next), or by
`end_pass()` before any command outside a pass (dispatch, copy). Any full barrier clears it (end_pass, a non-kept barrier, the
submission start). Draws that write nothing keep the pass going as before, so the issue 0058 saving stays for them: in the cutscene
95-114 barriers/frame are kept, 32-55 of them are later paid (replay_stats). No cost visible at the 116 fps cap (perf_rotate below).
Tools (c2eecf0): `strip_scan.py --peaks` (bursts), `strip_peaks` in agent-run's summary.json. Docs: keys.tsv / key-docs.tsv
(`barrier_keeps_pass`), MODIFICATIONS.md.

**Proposed 2026-12-17 leg 2 (after evidence 24; nothing implemented). Supersedes step 1 below (capture off is already shown in 23).**
1. Detection (xc1de-feature, small): give `tools/dev/strip_scan.py` a `--peaks` mode (outlier count >= 300 px and >= 2x both
   neighbours; `strip\counts.csv` per frame) and put its count in summary.json next to `strip_singles`; `--singles` misses bursts.
   A 60 fps variant of the strip script needs every `wait N` halved (they count frames).
2. Identify the hair draw (one run, existing keys): `[nvn] trace_frame` on a few frames of the Juju close-up (at 120: 18550,18600,18650,
   window from evidence 24) with the strip on; the trace logs per draw the VS hash, the `ubo`/`ssbo` bindings with address / size and
   their first words (nvn_replay.cpp:5482, :5517). Juju's hair draws: VS hash, which binding is the bone palette (size = bones x 48 or
   64 B), its pool and whether a compute dispatch or a copy wrote it earlier in the frame. If a traced frame is a strip peak, compare its
   palette words with the neighbour frame's.
3. Guest-side probe (proposal for xc1de-feature, does not depend on the copy): debug key `[nvn] palette_check = <VS hash>`. At record
   time (the game thread's draw call into the command buffer, api_cmd_work.cpp) read the guest bytes of that VS's palette binding
   straight from guest memory and test each 3x4 / 4x4 matrix: all zero, non-finite, or |m| > 1e3 when the same slot's matrix was sane the
   frame before; log `palette_check: present N stage record ubo slot S addr A matrix i`. Same test at replay on the bytes the draw is
   served (copy or pool). Compare with strip peaks: bad at record = the game produced or had not yet written the palette (game side:
   animation job vs the draw, or the 30 Hz tick phase); good at record but bad at replay = the runtime's bytes.
4. Burst trigger: in a run with a burst, log the palette binding's address per present (same key, level 2) to see whether the burst
   starts and stops with an address change (placement) or with the 30 Hz tick phase (log `t` of BlendSlots for that blender).
Regression check stays: the strip script, 3 runs, 0 hair explosions by `--peaks`.

**Proposed 2026-12-17 (after H1, for the next leg; nothing implemented).** The copy-vs-pool probe of step 3 below is not built: with form B
present without the capture, a probe of the capture alone would not separate the suspects. Instead:
1. Firm up evidence 23's capture-off result: 2 more runs `-Set nvn.mirror_capture=0,nvn.mirror_cpu_snapshot=0` with `-Seconds 330` (74 fps)
   and `shot.strip_from=16500,shot.strip_to=21000`. If form B stays, the mirror is out and the hunt moves to the draw itself.
2. Identify the hair draw: a frame trace (`[nvn] trace_frame`, docs/DIAGNOSTICS.md) of one buggy-shot frame (any frame: the draw is the
   same every frame), list Juju's hair draws: VS hash, uniform / storage bindings (size, pool, CPU- or GPU-written), vertex buffers, and
   whether a compute or vertex-stage write produced any of them earlier in the frame. Check the VS for a bone palette indexed past its
   binding (robust access returns zeros: the vertex goes to the model origin).
3. Then a probe narrowed to those bindings (by VS hash): per present, a hash of the bytes the draw is served and of the pool at the
   submission's completion; log the presents where they differ and compare with `strip_singles` (strip frame = present number).
**Proposed 2026-12-17 (vertex-form-b), for xc1de-feature; nothing implemented:**
1. Detection first (cheap, no game code): commit the strip variant of the fixture script (`tests/tt/cutscene_glitch_0073_strip.tt`,
   evidence 22) and give `tools/dev/strip_scan.py` a `--singles` mode (isolated one-frame flags at `--min-px 150`, reported when >= 400
   px, triplets saved), put its count in summary.json. Use `-Strip 1 -Set shot.strip_from=16500,shot.strip_to=21000` (Juju's buggy shots,
   ~2.3 GB at 4K, every frame) so a run sees every frame of the stretch.
2. A/B debug key (kDebugKeys) `[nvn] cap_ubo_slack` (nvn_replay.cpp UniformBlock case + nvn_gpu_pool.cpp `mirror_capture_bind`):
   `1` = in capture mode resolve uniform blocks over `bind.size + kBlockSlack` (the slack pages are ensured / captured with the block);
   `2` = in capture mode bind vertex-stage uniform blocks from the pool import (GPU-time bytes, as snap_paths 13 does in snapshot mode).
   Runs: 3 x default, 3 x each value (strip window above). H1 holds if 2 (and probably 1) has no Juju-hair singles while the default has
   them in most runs.
3. If both stay broken: probe kind 8 of `[nvn] trace_vb_clobber` (capture mode): for each vertex-stage uniform bind, compare the copy's
   declared bytes + slack with the pool at the submission's GPU completion and log shader hash / slot / size / offset of the first
   difference (the hair's shader shows at the explosion frame); same for vertex-buffer binds of CPU-written pages.
Fix if H1 holds: capture mode reads uniform blocks with their slack in the same capture as the declared bytes, or binds them from the pool
at GPU time (then check kind 7's finding, 0 declared-byte changes in flight, in capture mode before making it the default: the capture
exists because XC1DE rewrites per-frame data while the GPU runs). Regression check: the strip script, 3 runs, 0 Juju-hair singles
(before: runs 082518 / 083252 of evidence 22, one each), plus perf_rotate.

**Implemented 2026-12-16 (leg 4), part A:** `[nvn] snap_paths` now defaults to 13 (was 15): a uniform block is no longer served from a
record-time CPU snapshot in the snapshot mode (mirror_capture off); `resolve_read` returns the pool, read at GPU time, with the 64 B slack
(`kBlockSlack`, nvn_replay.cpp) so the hair's over-read sees the next allocation as the game wrote it. Vertex / index snapshots stay
(and the `gpu_wr_done` guards of 457843f / 517e266). `snap_paths=15` is the old behaviour, for A/B. The perf cost is nil (below).
Removed: snap_paths bits 16, 32, 64, 128 (experiments of legs 2-3). Not addressed: form B (the user's, capture on) stays open as written.
**Proposed 2026-12-16 leg 3 (not implemented):** serve uniform reads from the pool, not from a CPU snapshot, in the snapshot mode
(mirror_capture off): kind 7 found no declared uniform byte the CPU changes in flight (acquire_wait is on in that mode), so the UBO
snapshot protects nothing measured and loses the bytes past the declared size. Concretely: `resolve_read` skips the snapshot for
kReadUniform by default (today's `[nvn] snap_paths` without bit 2 = 13; make it a real default, not the debug key), VB/IB snapshots
stay. Regression check: the close-up script with `nvn.mirror_capture=0`: before (default) broken, run 20261216-161200; after, clean
(run not made yet: first step of the next leg is that run with `-Set nvn.mirror_capture=0,nvn.snap_paths=13` on this branch's DLL).
If a UBO snapshot is wanted for safety with `acquire_wait off`: take it only when the slack is not in a page written since the
recording began (hard), or snapshot the declared size + slack and refuse the snapshot when the slack page is hot.
Form B (capture on, the user's): check whether the capture copy's slack can be older than the pool at GPU time (the same mechanism);
a fix candidate is binding uniform blocks from the pool in capture mode too when their slack page is CPU-written.

**Proposed 2026-12-16 (for xc1de-feature; nothing changed yet):**
1. Probe first (debug key `[nvn] trace_vb_clobber` in `kDebugKeys`, `nvn_gpu_pool.cpp`): count and log (first 50, then
   every 1024th; pool, range, frame, the writer's shader hash from `mirror_gfx_write_probe`) every time a copy of the pool's
   host bytes is served over a range a graphics storage write produced: (A) `resolve_read` block / exact snapshots and
   `blk_map` / MRU hits whose pages have `gpu_wr` == the current serial or a not-complete one; (B) in capture mode,
   `cap_put` runs (CPU-write captures) and `cap_ensure_slow` first-use copies that overlap a CopyOnly (`gfx_no_wb`) range
   written in the last N submissions. Run `tests/tt/event_theater_0073.tt` with `nvn.mirror_capture=0` (A must count at
   ~237-243 s) and with defaults (B: any count at all is the residual's opening).
2. Fix A (deterministic, small): a range written on the GPU in the current submission is never served from a CPU snapshot:
   when `gpu_wrote` marks pages, drop the overlapping `blk_map` / MRU / `g_snap_cache` entries (bump `blk_map.gen`), and check
   `gpu_wr_done` on cache hits too. Also hardens our low-VRAM fallback (capture off under 1536 MiB of copies), and is the fix
   for upstream #13 (offer it upstream).
3. Fix B, by what the probe shows: a capture of a CPU-written page keeps the copy's bytes in byte ranges a CopyOnly GPU write
   produced (exclusion like the in-flight `excl_for` ranges, but until the CPU writes inside the range) instead of the
   sub-page heuristic; first-use copies of new pools taken at submit (a pre-scan of the submitted lists' vertex / index /
   uniform ranges in `mirror_capture_take`) rather than at replay.
Regression check: `tests/tt/event_theater_0073.tt` with `-Set hdr.mode=off,nvn.mirror_capture=0`: before, the
"ダンバン まさか貴様!?" close-up is broken on every shot (run 20261216-135027); after fix 2, clean. For B: the probe count 0
over the same script with defaults, and the user's Gaur Plain verify (below).

Done (feature/cutscene-glitch): `P_BindProgram` now carries the program's six `stage[]` pointers and `serial` as of record time
(`api_cmd_state.cpp` nvnCommandBufferBindProgram); the replay (`apply_bind_program`, `bind_is_same`, the run_list BindProgram) reads
them through `bind_program_stage` (`api_program.cpp`), as NVN hardware's bind copies state. `[nvn] bind_snapshot` (default 1; 0 =
old live read, for A/B). SetShaders itself is unchanged (the null-then-fill window no longer matters: no replay reads the live
`stage[]`). The cause is NOT confirmed by a game run (see Root cause); the change is correct by NVN semantics regardless.

Step 1 (xc1de-feature, probe, debug key `[nvn] trace_program_rewrite` in `kDebugKeys`): in `nvnCommandBufferBindProgram` store
`prog->serial` in `P_BindProgram.pad`; in `apply_bind_program` and the `same_binds` path (`nvn_replay.cpp:7622`, `:7841`) count
binds whose `p.pad != p.program->serial` (the program was rewritten after the bind was recorded), and log the first ~20 with
the old/new vertex shader hash and the frame; in `nvnProgramSetShaders` count calls on a program whose `gpl_bound` is 1 (bound in
a recorded command buffer). Run `tests/tt/cutscene_glitch_0073.tt` once: a mismatch count > 0 at the cut confirms the cause
(without needing the glitch to show in the shots); 0 rejects it, and the next suspect is the pool capture of GPU-written morph
vertex buffers (`nvn_gpu_pool.cpp:1369-1440`, `mirror_gfx_subpage`), A/B `nvn.mirror_capture=0` with the user.
If the glitch still shows with the snapshot (bind_snapshot=1, the default): A/B `nvn.mirror_capture=0` with the user (next step, not implemented here).
Step 2 (fix, if confirmed): snapshot the six `stage[]` pointers (ShaderInfo lives in the shader cache) into the recorded bind
(a larger `P_BindProgram`) and replay from the snapshot, as NVN hardware does; build `stage[]` in a local array in
`nvnProgramSetShaders` and publish it whole. Keep `linked` / `missing` consistent with the snapshot. Unit test in the RT tests:
record a bind, SetShaders, replay -> the recorded shaders are used.

Original triage suspects: split the suspects with A/B runs on the fixture before any code reading.
- 0064 / 0060 (new tonight): `grass_dense_max = 1.5` + `grass_extra_mb = 0`, and `[xc1de] native_grass_draw = 0`. Exploding small
  vertices near grass at a scene cut fit grass instances drawn from a stale or reused stream/list (a cutscene changes the camera
  and may rebuild the grid).
- 0026 (a cutscene crash in the grass list fn f_71006a87e0), 0011 (texture garble), 0046 / 0061 (shadow_scale 4) and the
  upscaler (DLSS on a camera cut) as the other suspects; also whether it shows without OBS.

## Regression check
**Leg 3 (form B, the fix)**: `agent-run -Save cutscene-glitch -Script tests\tt\cutscene_glitch_0073_strip.tt -Seconds 250 -DebugMode -UserIni -Strip 1
-Set shot.strip_from=16500,shot.strip_to=21000`, at least 4 runs (the rate before was 1 in 2 runs, in bursts); every `strip_peaks`
triplet (`strip\peaks`) looked at: the dust / sparkle shot (~17050-17450) and Reyn waving (~16600-16640) peak in every run and are not
explosions. Not automatable as pass/fail yet (false peaks need an eye). Settings: the install's nxrt.ini (3840x2160, DLSS K,
shadow_scale 4, grass_distance 4, native_blend 1, mirror_capture / present_ahead auto), `xc1de.fps 120`, `debug.enabled 1`, `shot.strip*`.
- Before (DLL b0b5d46, behaviour = `barrier_keeps_pass` dropping without paying): 105728, 110553, 111350, 112149 (defaults) and 113010,
  113811, 114606, 115357 (`nvn.pass_barriers=full`): **4 of 8 runs with explosions** (6, 1, 7, 1 real; Juju's / Sharla's hair).
  Summaries: `F:\Games\XB\work\sandbox\vertex-form-b\runs\<stamp>\summary.json` (stamps 20261217-*).
- After (DLL 982154a, defaults): 120435, 120838, 121237, 121637, 122036, 122436: **0 of 6**, every peak a false one (evidence 27).
- perf_rotate (film-0027, ma0101 loaded, `-UserIni -Set xc1de.fps=120`): fixed 20261217-122915 115.7-115.8 fps, 1% low 82.7 / 98.2 / 98.0;
  `barrier_keeps_pass=0` (every in-pass barrier ends the pass, the upper bound) 20261217-123214 115.6-115.8, 1% low 80.6 / 97.5 / 89.2.
  Both at the 116 cap, so GPU time saved or spent is hidden; no visible cost.

**Leg 4 (part A)**: `tests/tt/event_theater_0073_closeup.tt -Save film-0027 -Seconds 300 -DebugMode -UserIni -Set hdr.mode=off,nvn.mirror_capture=0`,
shots s0124-s0141 judged on a contact sheet (3840x2160 shots).
- Before (`nvn.snap_paths=15`, the old behaviour, this branch's DLL): run 20261216-173916 PASS, errors 0: broken, 12 of the 15 close-up shots
  have large black spikes/planes (baseline 161200: 9 of 16).
- After (default, 13): run 20261216-174419 PASS, errors 0: no large spikes; small dark shards at Dunban's chin/eye/neck in about 6 of 15
  shots (a milder residue, see below). Run 20261216-174915 PASS, errors 0: clean but one tiny chin shard in one shot.
- Residue: the small shards are not the heavy form; not diagnosed (candidates: the vertex/index snapshot, i.e. the same class as form B).
  It was clean with `mirror_cpu_snapshot=0` in evidence 15, so the next A/B is `nvn.mirror_cpu_snapshot=0` on this script.
- perf_rotate (mirror_capture=0, xc1de.fps=120, user ini, film-0027, ma0101 loaded, PERF_WARMUP..END present): old 20261216-175443 mean
  99.3 fps, 1% low 75.5, worst 25.2 ms; new 20261216-175753 mean 99.3, 1% low 75.2, worst 28.6 ms: no cost. Settings: xc1de.fps 120 (agent-run), nvn.mirror_capture=0, nvn.snap_paths (-Set), debug mode.
- Smoke with defaults 20261216-180342 PASS, errors 0, 116 fps mean. Unit tests 171/171 (tools\ci\unit-tests.ps1); check.ps1 ok.
Run with mirror_capture=0 only: the user plays capture on, where the UBO path is the capture's copy (unchanged).
Unit test `program_and_pool_objects_are_held` (RT tests/gfx/test_nvn_cmd_state.cpp) extended: records a bind, then rewrites the
program (stage[0] = null, serial++), and checks the recorded payload and `bind_program_stage` still give the recorded shader. It
cannot be built against the old payload (no `stage[]` field): before the fix a replay read the live program by construction.
ctest: 166/166 pass (tools\ci\unit-tests.ps1). Game: 5 further old-behaviour runs, evidence 10 (3 of 5 replayed a bind against a null live stage; none glitched, so outcome (c): the visible glitch was not reproduced, the cause is not confirmed). Run 20261215-234811 (`nvn.trace_program_rewrite=1, nvn.bind_snapshot=0`, user
ini, fixture script): PASS, 0 rewritten binds replayed, no glitch in the shots (1 in 4 baseline), so the old behaviour did not
mismatch in that run either; the race is unconfirmed in game. Snapshot on (default) + probe: run 20261216-000044 PASS, 0 errors, settings `nvn.trace_program_rewrite=1 (-Set)` over the user ini. See Root cause.
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->
The RT unit test of step 2 (deterministic), plus `tests/tt/cutscene_glitch_0073.tt` with the step-1 probe on: rewritten-bind
count 0 after the fix. The shots alone are not a check: the glitch showed in 1 of 4 runs before any fix.

## Diagnostics added
- Leg 3: none added to the RT. `replay_stats` gained a count (`paid before a writing draw`) on the existing `barriers/frame` line (kept).
  Promoted tool: `strip_scan.py --peaks`, `strip_peaks` (docs/DIAGNOSTICS.md).
- 2026-12-17 leg: `[nvn] cap_ubo_slack` (debug key, A/B of H1) added in 0f532cc and removed in bce5b5a (H1 refuted). Kept as a tool
  (promoted, docs/DIAGNOSTICS.md): `strip_scan.py --singles`, `strip_singles` in agent-run's summary.json, `tests/tt/cutscene_glitch_0073_strip.tt`.
- Leg 4 cleanup: snap_paths bits 16, 32, 64, 128 removed (code gone). Kept as debug keys: `trace_vb_clobber` (kinds 0-7; kinds 5-7 are
  slow, diagnosis only), `snap_paths` (bits 1, 2, 4, 8; default 13), `trace_program_rewrite`. `bind_snapshot` stays a normal key (default 1).
  Remove the debug keys at resolve if form B is closed.
- Leg 3: `[nvn] trace_vb_clobber = N >= 2` (kind 7, nvn_gpu_pool.cpp `clob_window_end`, context from `snap_ubo_ctx` in
  nvn_replay.cpp): snapshot uniform reads of the window [N, N+40) s compared with the pool (declared bytes, slack, snapshot memory),
  a table per shader/stage/slot/size at the window's end. `[nvn] snap_paths` bit 64 (read-only graphics SSBOs from a CPU snapshot,
  nvn_replay.cpp StorageBuffer case) and bit 128 (no 64 B uniform slack). All diagnosis only: remove at resolve.
- `[nvn] trace_vb_clobber` (debug key, kDebugKeys, key-docs): kinds [0]-[6] (nvn_gpu_pool.cpp, see its comment). Kind 6 (leg 2):
  a copy of each snapshot-served uniform read, compared with the pool at every later recording end while its submission is in
  flight. Kinds 5/6 slow the replay a lot (the game ran at ~44 fps with them): diagnosis only. To be removed or reduced before resolve.
- `[nvn] snap_paths` (debug key): bisection of the snapshot paths (1 VB/IB, 2 UBO, 4 mirror_fill, 8 begin_submit); leg 2 added
  16 (uniform snapshots copied by the GPU from the pool in the submission's prologue; the upload ring buffers got TRANSFER_DST for
  it, nvn_gpu.cpp) and 32 (no uniform snapshot over pages any GPU write touched, with a log line). Remove at resolve.
- `[nvn] submit_at_flush` (debug key, api_device.cpp): submitted lists held until the queue flush. Did not help; removed in leg 2
  (commits 4a2c852 / 38757ef reverted).
- `[nvn] trace_program_rewrite` (debug key, kDebugKeys, config/key-docs.tsv): logs the first 20 replayed binds whose program was
  rewritten since recording and differs in a stage, and the first 20 (then every 1024th) SetShaders calls on programs bound in
  recorded commands. Kept as a debug key (cheap; static-bool gated).
- `[nvn] bind_snapshot` (normal key, default 1): the fix's A/B switch (0 = old live read). Remove with the issue's soak if wanted.

## Verify steps
0. (leg 4, part A only, needs `[nvn] mirror_capture 0`, i.e. not your normal setup) Event Theater, Dunban's close-up "ダンバン まさか貴様!?":
   his hair shows no big black spikes. With your normal capture-on setup nothing is expected to change: form B (Sharla / Reyn / cliffs
   in the Gaur Plain cutscene) is not addressed by this fix; steps below remain.
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
**Leg 3 (form B), your normal settings, nothing to change:** Gaur Plain, the buggy cutscene with Juju (and the Sharla close-ups after
it): watch Juju's and Sharla's hair, 3 or more times (it came in bursts in about half the runs before). Expected: no brown wedges,
bars or blue strands from the hair for single frames. Also look once at the earlier spots (Dunban close-up in Event Theater).
1. Dev build, `grass_distance 4` etc. as before, load the Gaur Plain save before the trigger, walk forward into the cutscene several
   times (it is intermittent: 3 or more tries). The cut to Juju and the old man shows no black spikes or black patches.
2. If it still glitches: set `[debug] enabled 1`, `[nvn] trace_program_rewrite 1`, reproduce, and send the log (a `program rewrite: bind`
   line means the race was real and something else remains; none means the cause is elsewhere, next suspect `mirror_capture`
   A/B in Fix step 1).
3. (2026-12-16, optional, helps part B of the Root cause before the probe lands) Gaur Plain save, walk into the trigger 3 times
   each with: (a) the defaults; (b) `[nvn] mirror_gfx_storage_writeback = 1` (the waterfall mist blink of issue 0011 may come
   back: that is expected); (c) `[nvn] present_ahead = 0`. Note per setting whether Sharla / Reyn / the cliffs still break, and
   send the three logs. (b) clean = the CPU captures over GPU-written vertices; (c) clean = it needs the render thread's lead.

## History
- 2026-12-15 22:56: new
- 2026-12-15 (main session): user: walk straight forward ~5 s from the save; never seen before tonight (before the 0060/0064
  re-lift); happens every time. Next: xc1de-investigator.
- 2026-12-15 23:00: status new -> triaged
- 2026-12-15 23:00: status triaged -> in-progress; branch  -> feature/cutscene-glitch
- 2026-12-15 23:30 (xc1de-investigator): reproduced once in 4 sandbox runs (user ini, installed DLL): black spikes on Juju at
  the cut to her, a character mesh, not grass. Leading cause: program shaders read at replay time while the game rewrites them
  (record/replay race, RT api_program.cpp / nvn_replay.cpp). Next: xc1de-feature adds the `trace_program_rewrite` probe (Fix
  step 1). Script tests/tt/cutscene_glitch_0073.tt added. Ask the user whether this cutscene was ever seen on the recomp before.
- 2026-12-15 (main session): user: tonight was the first time they watched this cutscene on the recomp, so "new tonight" is
  not a regression signal (not tied to 0060/0064). Next (fresh session): xc1de-feature, Fix step 1 (the
  `[nvn] trace_program_rewrite` probe), then step 2 if confirmed.
- 2026-12-15 23:41: status in-progress -> in-progress; branch feature/cutscene-glitch -> feature/cutscene-glitch
- 2026-12-16 (xc1de-feature): probe + snapshot fix + unit test built and checked (check.ps1 ok, 166/166 ctest). Probe run: 0 rewritten binds, glitch did not show; cause unconfirmed, fix is NVN-correct hardening. Status fix-ready for the user's try.
- 2026-12-16 00:18: status in-progress -> fix-ready
- 2026-12-16 (xc1de-feature, coordinator request): 5 old-behaviour runs, no glitch, 3 with a replayed rewritten bind (evidence 10); 3 more cancelled (queue). Snapshot kept (NVN semantics). Next if it recurs: mirror_capture A/B.
- 2026-12-16: reopened: user still sees exploding vertices in the cutscene on dev @ 480e7f8 (evidence 11)
- 2026-12-16 12:34: status fix-ready -> reopened; found_in dev@75edcb6 -> dev@480e7f8
- 2026-12-16 13:20: status reopened -> in-progress; branch feature/cutscene-glitch -> feature/cutscene-vertex
- 2026-12-16 (xc1de-investigator, cutscene-vertex): reliable repro of the upstream #13 form: Event Theater 未来を掴む者
  (`tests/tt/event_theater_0073.tt`, fixture film-0027) with `nvn.mirror_capture=0` breaks Dunban's hair on every shot of one close-up;
  `nvn.mirror_cpu_snapshot=0` makes it clean (cause A, nvn_gpu_pool.cpp resolve_read snapshot). Capture-on (our default) clean in 4
  runs, the user's milder form not reproduced (cause B narrowed to host-byte copies over GPU-written vertices). Next: xc1de-feature,
  probe `[nvn] trace_vb_clobber` + fix A (Fix 1-2); optional user A/B (Verify 3).
- 2026-12-16 15:45 (xc1de-feature, cutscene-vertex): Fix 1 (probe) and Fix 2 built and run; Fix 2 does NOT clear the close-up
  (evidence 16). Bisected to the uniform-block CPU snapshot (`[nvn] snap_paths=2` alone breaks it); ruled out: in-flight GPU writes,
  compute copy-backs / held results, CPU writes during the recording, writes between submit and flush, the 64 B over-read clip.
  Branch commits 457843f, 517e266, 6b8a2b3 are NVN-correct hardening but unproven against this glitch; the probe and experiment keys
  (bd9ce04, 6ae77be, ca3cb86, 25cc1cf, 4a2c852/38757ef) are diagnosis only. Unit test tests/gfx/test_nvn_snap_rules.cpp written, not
  built yet (the runtime test build was not run). Fix 3 probe on capture-on runs not made (turn budget). Next (fresh agent): candidates
  (a)-(c) of evidence 16, starting with (b) (reflected UBO block size vs bind.size for snapshot-served binds) and (a).
- 2026-12-16 (xc1de-feature leg 2, cutscene-vertex): evidence 17. (b) refuted by reading (same descriptor range in both paths, robust
  UBO access on); GPU-copied snapshots at the submission's start (snap_paths 16) and no snapshots over GPU-written pages (snap_paths 32)
  both still break the close-up, so the bytes change between the GPU's start of the submission and the draw (an untracked GPU write
  or the CPU writing during the GPU's run); the hair's uniform block is not identified yet. Capture on (the user's mode), same script
  with `trace_vb_clobber=1` (run 20261216-163124, PASS, errors 0): close-up clean (s0180-s0200); kinds [2] 124 (all at boot, 14.6 s,
  shader 3d7352b1bd6dc293), [3] 7872 (steady, shaders 4bc9cdd034edfd72 / 66795c2bd63770d2), [4] 0, i.e. no capture-path burst at the
  close-up; the user's milder form is still not reproduced. Hardening kept (each fixes a measured or read ordering error, none fixes this
  glitch): 457843f (kind 0 measured ~10k/300 s: host bytes served over a pending GPU write), 517e266 (same for compute copy-backs and held
  results), 6b8a2b3 (an exact snapshot clipped the bound 64 B slack). Debug keys kept for the next leg: trace_vb_clobber, snap_paths,
  trace_program_rewrite; submit_at_flush removed. Next (fresh agent): trace the close-up frame (`[nvn] trace_frame` at a broken shot of
  run 161200's timing) to find the hair draw and its uniform blocks; then for those blocks compare snapshot vs pool at GPU completion
  (narrow kind 6 to them), and check for an untracked GPU write (storage writes past the bound size, a second queue's work).
- 2026-12-16 (leg 2, end): submit_at_flush reverted (cae07bb, 315d69d); unit tests 171/171 (tools\ci\unit-tests.ps1, includes test_nvn_snap_rules.cpp); check.ps1 ok; smoke run 20261216-164710 PASS, errors 0 (reference.ini defaults, `xc1de.fps 120 (agent-run)`). Status stays in-progress: no fix for part A yet.
- 2026-12-16 (xc1de-feature leg 3, cutscene-vertex): evidence 18. Cause of part A measured: the hair's vertex shader reads past its
  declared uniform block; the bytes there (next allocation) are written after our recording, so the record-time CPU snapshot (and zeros)
  break it while the pool at GPU time is clean; declared bytes never differ (kind 7). Ruled out: SSBO/UBO mixing (snap_paths 64),
  sync_scope, snapshot memory overwrites. Probe code committed (debug only). Next (fresh agent): implement the Fix proposal (no UBO
  snapshot in snapshot mode), run the close-up with `nvn.mirror_capture=0` (regression check) and a perf_rotate run; then form B.
- 2026-12-16 (xc1de-feature leg 4): fix of part A implemented (snap_paths default 13), regression check recorded (heavy form gone; small
  residual shards in about 6 of 15 shots in one run, 1 in the other), perf identical, unit/check/smoke ok. Form B open. Status fix-ready for part A.
- 2026-12-16 18:05: status in-progress -> fix-ready
- 2026-12-16 (xc1de-feature, review-fix leg, cutscene-vertex): the four review findings, each checked against the code, all four right.
  (1) `compute_out_guard` set `g_dirty` only; the draw's end resets it, so a guard inside a draw's setup lost the dirty bits: now also `g_mirror_stale = true` (as gpu_wrote).
  (2) Measured, not changed (below). (3) `record_copies` takes `stamp`: gpu_wr is stamped only by `out_flush` and `out_end_submit` (render thread), not by `out_fetch`'s synchronous `submit_once` copy-back (a game thread with by_fault; the copy has completed when it returns). (4) Reverted 6b8a2b3 (it did not fix the glitch in leg 1; with snap_paths 13 the uniform blocks are not snapshots, so the slack needs no resolve; resolving over bind.size + 64 could span a granule chunk (skip path) or an invalid slack page (host path) that out_draw_read, which flushes bind.size only, did not cover). The 64 B slack stays the binding's range (kBlockSlack); resolve and out_draw_read use the declared size again.
  Finding 2 measurement: `agent-run -Save film-0027 -Script tests\tt\perf_rotate.tt -Seconds 240 -Set xc1de.fps=120,debug.enabled=1,nvn.mirror_capture=0,nvn.snap_paths=15,nvn.trace_vb_clobber=135`, run 20261216-181009 (PASS, errors 0; settings xc1de.fps 120 (-Set), nvn.mirror_capture 0 (-Set), nvn.snap_paths 15, nvn.trace_vb_clobber 135, debug.enabled 1). Snapshots forced ON (bit 2) so kind 7 compares what a snapshot would have held with the pool; Colony 9 (ma0101 loaded at 105 s; kind 7 window ~138-175 s covers the warm-up turn): 935 shader/stage/slot/size classes, **287,928 uniform reads, 0 changed before the recording ended, 0 changed in flight, 0 changed in the slack, 0 snapshot-memory changes**. Together with leg 3 (0 of 761,567 in the close-up window) the declared bytes never changed in flight, so snap_paths 13 (uniform blocks read from the pool) cannot read a half-updated ring in any measured scene; the default 13 stays. Not measured: a battle (no battle fixture in tests/fixtures.tsv; Gap). A ring rewritten in flight would show as kind 7 "changed in flight" with the default off, so a later battle run with `snap_paths=15, trace_vb_clobber=N` answers it.
  Checks: unit tests 171/171; check.ps1 ok; close-up regression run 20261216-181411 (`-Save film-0027 -Script tests\tt\event_theater_0073.tt -Seconds 300 -DebugMode -UserIni -Set hdr.mode=off,nvn.mirror_capture=0`, default snap_paths; settings in its summary.json): the "ダンバン まさか貴様" close-up and the following Dunban close-ups (s0880-s1000) show the hair intact (contact sheet looked at). The verdict reads FAIL only because the script had not reached @pass in 300 s (no result.json; errors 0, 24447 frames): the shots cover the scene. Smoke with defaults 20261216-182142 PASS, errors 0. One transition frame (about s0976, a camera cut with armour/cloth pieces) looked odd in the sheet; not the hair, not examined further.
- 2026-12-16 18:22: status fix-ready -> fix-ready
- 2026-12-16 21:25: user checklist: form B unchanged on 16d31b8; present_ahead 0 removes it from the cutscene (evidence 19)

- 2026-12-16 21:45: part A NOT confirmed: user saw severe explosions in the Event Theater with mirror_capture 0 on 16d31b8 (evidence 19 correction); status reopened
- 2026-12-16 21:23: status fix-ready -> reopened
- 2026-12-16 22:15: user: HDR off + 1080p (Thor stream): no explosions in Gaur Plain / Seizing The Future start (evidence 20)
- 2026-12-17 08:30: user: HDR off at 4K still shows explosions; HDR ruled out (evidence 21)
- 2026-12-17 08:22: status reopened -> in-progress; branch feature/cutscene-vertex -> feature/vertex-form-b
- 2026-12-17 (xc1de-investigator, vertex-form-b): evidence 22. Form B reproduced in the sandbox at 4K with the frame strip (Juju's hair, one
  frame) with present_ahead 1 and also 0: present_ahead is not the switch. H1: the hair shader's uniform slack served from the capture copy
  (part A's mechanism in capture mode). Next: xc1de-feature, Fix steps 1-2 of 2026-12-17 (strip singles detection, `cap_ubo_slack` A/B).
- 2026-12-17 (xc1de-feature, vertex-form-b): evidence 23. Strip singles detection + the strip script committed; `cap_ubo_slack` A/B (3 runs
  per value) refutes H1, write-back and capture timing do not matter either, and form B shows with mirror_capture=0 + no snapshots (1 run).
  Key removed. Not fix-ready. Next: Fix "Proposed 2026-12-17 (after H1)" (capture-off runs, then the hair draw from a frame trace). Filed 0092.
- 2026-12-17 (xc1de-investigator, vertex-form-b, leg 2): evidence 24. 6 runs, no build: form B at 60 fps (framerate feature not armed,
  10 explosions in 1 of 2 runs) and at 120 with `native_blend=0` (1 and ~40); H2 "120 fps patch" and the host pose blend refuted. The
  explosions come in bursts per run; `--singles` undercounts them (peak rescan). Next: Fix "Proposed 2026-12-17 leg 2" (peaks mode,
  trace of the hair draw, guest-side palette check probe for xc1de-feature).
- 2026-12-17 (xc1de-feature, vertex-form-b, leg 3): evidence 25-27. `strip_scan.py --peaks` + `strip_peaks` (c2eecf0). Arms: full barriers
  clean 4/4 vs defaults 2/4 exploding; bisection: `barrier_keeps_pass=0` clean 4/4, `pass_barriers=full` 2/4 exploding. Fix 982154a: a
  dropped barrier is owed and paid before the next memory-writing draw (or outside-pass command); defaults clean 6/6. perf_rotate at the
  116 cap, no visible cost. check.ps1 ok; unit tests 170/171 (`gfx_scene` flaky, unrelated: filed 0103); smoke 20261217-124302 PASS,
  errors 0, 116 fps (reference.ini defaults; the DLL's build-info says 44e8635 dirty: built from the fix's tree before its commit).
  docs/re/misc.md fact added. Issue 0089 (Colony 9 Armu explosions) may be the same cause: check it after install. Status fix-ready.
- 2026-12-17 12:44: status in-progress -> fix-ready
- 2026-12-17 (xc1de-feature, vertex-form-b, review-fix leg; PAUSED for the user's meeting): the three review findings were right, all fixed in one commit. (1) `ensure_pass` pays `g_barrier_owed` (`pay_owed_barrier`) before ending the pass to open one on other targets (nvn_replay.cpp), in addition to the pay before a writing draw. (2) `strip_scan.py` `--single-gap` now counts strip entries like `--peak-gap` (frames = gap x median strip step; counts are collected for singles too). (3) exit code 1 only for min-px flags; singles and peaks are reported, never fail; documented in docs/DIAGNOSTICS.md. Done: build ok (below normal), check.ps1 ok, unit tests 170/171 (gfx_scene flaky, issue 0103), strip_scan selftest ok. STILL TO RUN (no game run done this leg): 3 strip runs of the cutscene with defaults (command in Regression check, Leg 3; every peak by eye, delete strip.raw after scanning), 1 perf_rotate run at 120, 1 smoke run; then record the evidence here and in Regression check.
- 2026-12-17 (xc1de-feature, vertex-form-b, review-fix leg, resumed; DLL a9dc374): evidence 28. Strip runs (Regression check command, defaults, settings: the install's nxrt.ini, `xc1de.fps 120`, `debug.enabled 1`, `shot.strip_from/to`): 20261217-135620, -140015, -140412 (`F:\Games\XB\work\sandbox\vertex-form-b\runs\`): **0 of 3 with explosions**, singles 0 in all; peaks 1 / 2 / 2, every triplet looked at: 17408-17418 is the sparkle/dust shot (particles), 17222-17229 is Juju's hair close-up, the three frames identical to the eye (a sub-threshold shimmer, not an explosion). strip.raw deleted. perf_rotate (film-0027, `-UserIni -Set xc1de.fps=120`) 20261217-141023: 115.8 fps, 1% low 99.1 (before the review fix 115.7-115.8): no fps loss. Smoke 20261217-141323 PASS, errors 0, 116.0 fps. check.ps1 ok, unit tests 170/171 (gfx_scene flaky, 0103). Status stays fix-ready.
- 2026-12-17 14:16: status fix-ready -> verifying
- 2026-12-17 ~15:00: user verified dev @ c8c6679 (defaults, 4K SDR): Gaur Plain cutscene clean, Event Theater Dunban close-up clean, Colony 9 Armu save clean (shadow unchanged, 0087). User thinks the Event Theater cutscene ran slower than before: play-1797546486, ma1401 segment 100-111 fps mean, 1% low 64-84; perf A/B pending before resolving.
- 2026-12-17: Issue review: 0089 is the same symptom (proposed duplicate). Related subsystem: 0011 (gate write-back; step 3(b) here may bring its waterfall-mist blink back, expected) and the scan items 0093/0094/0098. The Event Theater cutscene running slower (100-111 fps) needs its own issue if it reproduces.
- 2026-12-17 ~15:50: evidence 29: no fps cost of the fix in the Event Theater (7 runs, 4K); the user session at 100-111 fps was game-thread-bound. Status stays verifying (part A check with mirror_capture 0 pending, user).
- 2026-12-17 (xc1de-investigator, vertex-form-b, perf leg 2): evidence 30. Pre-fix rebuilt from 44e8635; fix vs pre-fix at `xc1de.fps=240, gfx.present_mode=immediate`, 2 runs each: 115.5-115.7 fps in both, still capped by controls.ini `fps_limit = 116` (no -Set override), so no cost and GPU headroom unmeasured. The user's session took the same path through the title (corrects evidence 29) with the same replay time; its render thread waited on the game. Status stays verifying.
- 2026-12-17 ~17:00: user verified part A in play (dev @ c8c6679, nxrt.ini `mirror_capture = 0`, Event Theater Dunban close-up): no explosions. Frame rate was the lowest they have seen: expected from `mirror_capture = 0` itself (acquire_wait auto -> on, present_ahead auto -> 0, snapshot_instances auto -> on: the path auto takes on cards under ~16 GB, in upstream and here alike), not from the fix. Upstream #13 comment + PR now unblocked (draft shown to the user before posting). Status stays verifying (user soak; debug keys trace_vb_clobber / snap_paths / trace_program_rewrite to be removed at resolve).
- 2026-12-17 ~17:30 (main session, upstream port): part A ported onto `pr/snapshot-uniform-slack` 84857bb (origin/main d566fdf, no
  probes, no TRANSFER_DST leftover; worktree `.claude/worktrees/pr-snap-uniforms`). DLL builds; upstream's ctest needs A1 (registry
  static-init crash) applied locally, then gfx_nvn_snap_rules / bind_plan / cmd_state / pool_import pass. Close-up script,
  `-UserIni -Set hdr.mode=off,nvn.mirror_capture=0[,xc1de.fps=120]` (runs in `F:\Games\XB\work\sandbox\dev\runs\`): upstream main
  165229 / 165833 / 170355 **clean** (54-55 fps, 16.7 ms median: the 4K monitor was not driving the desktop, a 1080p virtual display
  was; upstream presents FIFO); the port 170944 clean, `ubo_blocks 0`, same fps; dev c8c6679 with `snap_paths=15` (the old behaviour,
  12/15 broken on 2026-12-16) 171834 **clean** too (70.8 fps). So that display setup does not reproduce form A on either codebase;
  the before/after on upstream code is still owed. The reporter's log (#13): `mirror_capture: off`, 60 fps, 4K HDR10, DLSS.
  PR and comment drafts: `docs/plans/upstream-pr-texts.md` F1. Nothing pushed or posted.
- 2026-12-17 ~18:30 (main session): the 4K monitor was the main display all along (user), so the 60 Hz guess above is wrong;
  upstream's DLL simply runs ~55 fps here (dev ~71-83). Yesterday's broken dev runs (173916, 161200) and today's clean dev run
  171834 have the same settings and frame counts (~25k): the difference is code, i.e. c8c6679 (form B, the dropped barriers of
  `barrier_keeps_pass`, our default on) is in today's build. So the 2026-12-16 'before' of part A may have needed form B too.
  Upstream main: 181535 clean (4 of 4), 182045 with `nvn.barrier_keeps_pass=1` clean (the key's effect not confirmed in the log).
  F1 draft updated to say main did not reproduce here; the PR rests on the mechanism, the unit test and the report.
- 2026-12-17 ~18:40 (main session, user's go): `pr/snapshot-uniform-slack` pushed to `mine`; upstream PR #22 opened ("Aims to fix #13",
  states main did not reproduce here); softened comment posted on #13 asking the reporter to test.
- 2026-12-17 (main session): its sandbox runs were deleted for disk space (F: was filling up); the numbers quoted here are what remains.
- 2026-12-18 (issue 0099 round 2): upstream merged this fix as #22 (172eb3d). Dev keeps its own (larger) form; upstream's nvn_snap_rules.h and test_nvn_snap_rules.cpp are identical to dev's apart from comments, so nothing to take.
