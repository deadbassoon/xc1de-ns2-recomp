---
id: 0073
title: Gaur Plain cutscene: a moment of small exploding vertices and random black texture flickers at the trigger
type: bug
status: in-progress
severity: S2
area: gfx
found_in: dev@480e7f8
branch: feature/cutscene-vertex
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

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->
Narrowed; the race is measured (evidence 10), its link to the black spikes is not. Leading hypothesis [read in code + measured correlation]: a record/replay race on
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
- `[nvn] trace_program_rewrite` (debug key, kDebugKeys, config/key-docs.tsv): logs the first 20 replayed binds whose program was
  rewritten since recording and differs in a stage, and the first 20 (then every 1024th) SetShaders calls on programs bound in
  recorded commands. Kept as a debug key (cheap; static-bool gated).
- `[nvn] bind_snapshot` (normal key, default 1): the fix's A/B switch (0 = old live read). Remove with the issue's soak if wanted.

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1. Dev build, `grass_distance 4` etc. as before, load the Gaur Plain save before the trigger, walk forward into the cutscene several
   times (it is intermittent: 3 or more tries). The cut to Juju and the old man shows no black spikes or black patches.
2. If it still glitches: set `[debug] enabled 1`, `[nvn] trace_program_rewrite 1`, reproduce, and send the log (a `program rewrite: bind`
   line means the race was real and something else remains; none means the cause is elsewhere, next suspect `mirror_capture`
   A/B in Fix step 1).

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
