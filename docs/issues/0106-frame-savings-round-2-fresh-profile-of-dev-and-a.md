---
id: 0106
title: Frame savings round 2: fresh profile of dev and a ranked list of hot game functions for host replacement
type: chore
status: resolved
severity: S3
area: fps
found_in: dev@eb9897d
branch: feature/perf-round2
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
The user (2026-12-18): "continue looking for any frame savings anywhere in our code or the game's code left on the table". Their
standing direction (2026-12-16): more host reimplementations of hot game code, like 0060 (dense grass draw fn 0x6aa520) and 0075
(native pose blend main+0x19e20), to make 120 fps solid in the **1% lows**, rather than more replay plumbing. The 0047 survey's ranked
list (items 1-9) is done or in flight (0049, 0050, 0053, 0055, 0063, 0075, MT replay 0076-0086); the last full sample profile is
`F:\Games\XB\work\prof\samples-o2.folded` (2026-12-10), from before all of that, so it no longer says where the time goes.

This is an investigation: measure, rank, and write briefs. No code change on this issue beyond diagnostics.

## Repro
1. A fresh profile of dev (HEAD of dev; build with `build-dll.ps1`) with the user's perf settings on: copy them from
   `F:\Games\XB\nxrt.ini` (`[xc1de] native_blend = 1`, `[memory] ww_hot_cold = 1`, `vamm_run_reserve = 1`, 120 fps, 4K, DLSS) via
   `agent-run.ps1 -UserIni`, plus `[prof] sample_hz` (docs/DIAGNOSTICS.md, "Frame time / perf" row; profiles land in `work\prof\*.folded`).
2. Scenes, worst 1% lows first: Colony 9 town (fixture with NPCs), Gaur Plain open field (grass, draw distance), Tephra Cave (0038),
   a battle (0013's HUD), a cutscene. Fixtures: `F:\Games\XB\work\fixtures` (docs/TESTING.md). 60-120 s each.
3. Check `tasklist` for obs64 / GameSentenceMiner before each run (memory: OBS contaminates perf); the user's game must not be running.

## Expected / Actual
- Expected:
- Actual:

## Evidence
Runs (2026-12-18, DLL `feature/perf-round2` @ fd2f70d = dev c2a45aa + issue commits, clean tree; `-UserIni` (the install's ini:
`xc1de.fps=120`, 4K, DLSS K, `shadow_scale 4`, `grass_distance 4`, `grass_dense_max 2.5`, `grass_extra_mb 96`, `native_blend 1`,
`memory.ww_hot_cold 1`, `vamm_run_reserve 1`, `mirror_capture/present_ahead auto`, `[debug] enabled 1`); `-DebugMode`; `-Set`
`prof.sample_hz=500, prof.sample_window_s=10, nvn.replay_stats=600, diag.hitch_ms=14`; `tests/tt/perf_rotate.tt`, 200 s; no OBS /
GameSentenceMiner / user game running (tasklist before each run); the display presented ~116/s (120 Hz)):
- R1 town: `film-0027` (Colony 9 commercial, night, `ma0101` loaded at 101.7 s), `sandbox\perf-round2\runs\20261218-154706`,
  profile `work\prof\r2-town.folded`.
- R2 field: `gaur-plain` (`ma0301`), `runs\20261218-155132`, profile `work\prof\r2-gaur.folded`.
Measured turns = sampler windows t150+t160 (sampler clock = log - ~2 s; PERF_MEASURE 153.5-174.5 s), 2320 frames; "ms" below =
busy (non-wait) ms per frame from 500 Hz samples [measured].

**1. Per thread (measured turns)** [measured]
| | town (R1) | field (R2) |
|---|---|---|
| hitch windows in the turns | 116.0 fps, 1% low 99.4 / 99.9, worst 11.4 / 10.6 ms, 0 over 2x | 116.0 fps, 1% low 102.2 / 103.7, worst 10.4 / 10.6 ms |
| render thread (nvn-render) busy | 5.26 ms (replay `run_list` 4.26, of it `begin_draw` 3.40; limiter spin 0.63) | 4.32 ms |
| `nvn.rstats` replay / GPU | 4.4 ms replay, GPU 5.8-5.9 ms, 1900-1985 draws, 445 passes/frame | (replay 3.6 per the hitch split) |
| frame builder guest-83 (`nvn.gprof` guest_other / present wait) | busy 4.03 ms; 4.48-4.64 / 3.7-3.9 | busy **5.57 ms**; **6.03-6.30** / 2.0-2.3 |
| main busy | 6.17 ms, of it ~4.6 ms the job-wait poll (`f_71009b1ba0` 2.54, `f_71009b24e0` 1.25, `f_71009b10e0` 0.71, `f_71009b20a0` 0.49 incl. the sdk CriticalSection Enter/Leave + LockMutex through host_import) | 6.20 ms, same shape |
| job workers guest-82/84/85/86 | 0.3-1.6 ms each (guest-86 1.6: `f_71007993c0` subtree 0.93) | 0.3-1.2 |
| guest-115 (timing thread: `f_7100979e20`, `f_710098c7e0`, sdk mutexes) | 0.53 | 0.55 |
| guest-120..123 (second pool, `f_71000458a0`) | 0.4-0.7 each | 0.5-0.65 each |
Every chain is 2.3-4.6 ms under the 8.6 ms period on average; the tightest is the builder in the field (6.3 ms).

**2. The builder (guest-83), where it goes** [measured]
- town: `app::Render` 3.8 ms = renderer model draw `f_710067a900` 2.01 + `fx_arena::wrap_draw` (-> `f_710067a040`) 1.62;
  grass `grass::LayerVisit` only 0.29. Leaves flat: top self `f_710073e7c0` 0.14, `dispatch_call` 0.13, `f_7100697cc0` 0.11,
  `f_710076dba0` 0.10, `grass::DrawDenseGroup` (native) 0.09 ms; nothing above 3.5 % of the thread.
- field: `wrap_draw` 3.61 ms, of it **grass `grass::LayerVisit` (0x742de0, from `map::FoliageFrame`) 2.50 ms = 45 % of the
  builder**: `DrawDenseGroup` 0x6aa520 0.76 (already host code: `emit` 0.51 + `run_native` 0.22), **`f_71006a6700` 0.67**
  (self 0.29 + sphere test `f_7100659f90` 0.36), **`f_71006a6ec0` 0.46** (recursive `f_71006a6f60` -> `f_71006a73c0` 0.40, of
  it `f_7100659f90` 0.19), `grass::DrawList` 0x6a87e0 0.32 (half of it the guest's lifted `sinf`/`cosf`/`round`),
  `grass::GridWalkGroups` 0.22. Model draw `f_710067a900` 1.50.
- `f_7100659f90` [read in the lift]: sphere-in-frustum test, 5 planes (dot(plane.xyz, centre) + plane.w against -radius, early
  out per plane), 61 lifted lines, called per node: 0.55 ms in the field.
- `f_71006a6700` [read in the lift, 411 lines]: walks a node list (`next` at +40, u16 flags at +0), tests each node with
  `f_7100659f90`, then appends u16 instance indices (unrolled by 8) to the list at `[x19+32]`: pointer chasing + u16 stores +
  one float test per node.

**3. Lifted game code across all threads (deepest lifted frame, ms/frame)** [measured]
town: main's job-wait poll 5.0 (0053/0065), `anim::Blender::BlendSlots` 0x19b80 0.37 (native blend under it), `f_7100979e20`
0.33, `f_71006d53a0` 0.32 (pass C model object), `f_71009cb7e0` 0.25 (guest-87..90), `f_71007c0310` 0.24; every other function
< 0.22. field: the poll 5.0, `DrawDenseGroup` 0.76, `f_7100659f90` 0.64, `f_71006a87e0` 0.32, `f_71006a6700` 0.29 (self), then
< 0.34. The guest libm (`sinf` 0.09-0.19, `cosf` 0.04-0.07, `acosf` 0.06 ms) is 0.2-0.35 ms over all threads.
Builder busy by kind (leaf): town 4.03 ms = lifted main 3.03 (75 %), runtime NVN thunks/recorder 0.52, dispatch/host_import
0.23, xc1de host code 0.12, lifted sdk 0.12; field 5.57 = lifted main 3.72, xc1de host (grass emit) 0.86, NVN 0.47, sdk 0.29,
dispatch 0.21. Outside the grass path the builder's game code is a flat tree of render passes (`f_710067a900` -> `0x67abe0` ->
`0x67b3c0` -> `0x6ddf00` -> `0x6c6ee0` ...; `wrap_draw` -> `0x67a040` -> `0x67a2c0` -> `0x67a640`): no function a host replacement
could take more than ~0.1-0.2 ms out of.

**4. What a 1% low frame is at 120 fps (R3)** [measured + read in code]
R3: town again, same DLL and ini, `-Set prof.trace=work\prof\r2-town.trace, nvn.frame_csv=work\prof\r2-town-frames.csv,
nvn.replay_stats=600, diag.hitch_ms=12` (no sampler), `runs\20261218-155613`; hitch windows in the turns: 1% low 100.5 / 100.2 fps.
- The `hitch:` ring is stamped by `diag_frame_tick()` at the **entry** of `present_on_render_thread` (`nvn_present.cpp:137`,
  `diag/watchdog.cpp:469` -> `gauge.cpp:395`), **before the frame limiter** (`nvn_present.cpp:152`). So its "1% low" is the jitter of
  the moment the render thread finishes its replay, which the limiter then absorbs; the agent-run summary and every 1% low quoted
  in issues since 0028 are this number. (0055's Fix already lists "stamping the hitch ring after the limiter" as not done.)
- The presented cadence in the same turns (frame csv, 2400 frames): limiter exit to limiter exit median 8.62, p99 8.64, p99.9 8.83,
  max 8.90 ms (mean of the worst 1 % = **114.9 fps**); present-call return to return p99 8.72, max 9.72 (113.1 fps). The present
  call takes 0.11 ms (p99 0.18). The frame trace's `frame` marks (after the limiter) agree: p99 8.64, max 8.91 ms, and the 23
  slowest frames differ from median ones by < 0.2 ms in every zone.
- Render-thread headroom = the limiter's wait: median 4.02, p5 2.98, p1 2.47, min 1.50 ms: no frame of the turns was late.
- The real slow frames after the area load (frame csv, start intervals > 10.5 ms, 13 in 70 s): the load burst at 102.5-103.1 s
  (47 ms + 8 frames of 10.5-12.5 ms: texture uploads 72 MB / 312 textures and 88 MB of pool mirror chunks in one frame,
  pipelines created); one in the warm-up turn (144.0 s, 10.5 ms: 13.6 MB first-use texture uploads, render thread `uploads` 2.8-6.2
  ms); the two `@shot` frames of the script (143.2 s 19.8 ms, 174.2 s 26.2 ms: `present back pressure` = the screenshot read-back).
- The display side (when the GPU's frame reaches the screen) is not visible to these clocks; GPU 5.8-5.9 ms a frame leaves ~2.7 ms.
So in steady play on this machine (7900X3D, 120 Hz, 4K DLSS) neither chain limits the presented frame rate or its 1% low; what
the player can see are streaming bursts (texture uploads, pool mirroring, pipeline creation) and capture interference (0038).

**5. Cutscene (R4-R6)** [measured]: fixture `cutscene-glitch` (Gaur Plain `ma0301`), a copy of `cutscene_glitch_0073.tt` without the
shot burst (walk 400 frames into the trigger, then 2400 frames measured), 210 s. R4 `runs\20261218-160210` (sampler
`work\prof\r2-cutscene.folded` + csv), R5 `runs\20261218-160546` (`prof.trace`, `prof.stall_ms=30`), R6 `runs\20261218-160936`
(R5 + `xc1de.grass_distance=1`, `stall_ms=15`). Steady part: builder 3.3 ms, render thread 4.0, main 6.6 (the poll), workers
< 1.1. Presented cadence: spikes at the camera cuts 143.3 s (23 ms), 148.8 s (57 ms), 154.8 s (23 ms), the same in R4 and R5;
presented 1% low 84.8 fps. The 57 ms one: builder 52 ms of CPU in the grass grid walk (`0x69fc60` -> `0x6a0cc0` / `0x6a3ba0`), main
waiting for the render job; at grass distance 1: 15 ms, the 154.8 one gone, 1% low 99.7. The 143.3 one: 55-61 MB of texture
uploads in one frame (render thread `uploads` 14 ms, replay 22-24 ms), in all three runs. Details: issue 0110.

## Root cause
Not a defect; the survey's answer [measured unless marked]:
- **On this machine at 120 fps nothing CPU-side limits the presented frame rate in steady play.** Render thread 4.3-5.3 ms busy
  (limiter headroom p1 2.47 ms, min 1.50 in the town turns), builder 4.5-6.3 ms, GPU 5.8-5.9 ms, all under 8.6 ms; the presented
  cadence (after the limiter) has a 1% low of 113-115 fps in the town turns.
- **The `hitch:` 1% low (~100 in town, ~103 in the field) is the render thread's arrival jitter**, stamped before the limiter
  (`nvn_present.cpp:137` vs `:152`), not presentation (Evidence 4) -> issue **0107**.
- **What the player sees as lows are bursts**: camera cuts in grassy areas (builder 52 ms in the grass grid rebuild at
  `grass_distance 4`, 15 ms at 1) -> **0110**; texture-upload bursts (55-72 MB in one frame, render thread `uploads` 14-18 ms; at
  area entry also 88 MB of pool mirroring); first-use uploads in the first turn (10.5-15 ms frames).
- Game code left to replace is flat: outside main's job poll (0053/0065) no lifted function is above 0.37 ms/frame in town; in the
  field the grass path is 45 % of the builder (2.5 ms at grass distance 4), of it 1.13 ms in two lifted cull functions -> **0108**,
  and 0.51 ms in our own native grass `emit` -> **0109**.
- Cutscene (R4, steady part): builder 3.3 ms, render thread 4.0, main 6.6 (poll), no new hot function.

## Fix
**Ranked list** (gain on this machine at 120 fps is ~0 for every CPU item, see Root cause; the gains are for the chain on weaker
CPUs (perf direction: 4 cores, Steam Deck) and for the burst frames):
| # | item | pointer | gain | risk | effort | brief |
|---|---|---|---|---|---|---|
| 1 | Measure the presented cadence and the headroom in the `hitch:` line and agent-run | `RT/src/diag/gauge.cpp:259`, `nvn_present.cpp:137/152` | 0 fps; the 1% low number stops being replay jitter (100 -> 115 in town) [measured] | low | hours | **0107** |
| 2 | Grass grid rebuild at camera cuts | `0x69fc60` -> `0x6a0cc0` / `0x6a3ba0` | cutscene presented 1% low 84.8 -> ~100 fps if the 57 + 23 ms cut frames go (distance 1 measured 99.7) [measured upper bound] | medium (popping if spread) | investigation run, then days | **0110** |
| 3 | Grass cull host replacement | `0x6a6700`, `0x6a6ec0`/`0x6a6f60`/`0x6a73c0`, sphere test `0x659f90` | builder -0.7-0.8 ms in Gaur Plain at distance 4 [guess: 3x on 1.13 ms measured]; ~0.05 in town; also shortens the cut stall | medium (re-lift for entry hooks; A/B check) | 2-4 days | **0108** |
| 4 | Native grass `emit` SIMD + hoisted per-call reads | `xc1de/src/features/grass_draw.cpp:96` | builder -0.25-0.35 ms in Gaur Plain [guess on 0.51 measured] | low (`grass_draw_ab` exists) | 1-2 days | **0109** |
| 5 | Texture-upload bursts on the render thread | render thread `uploads` 14 ms for 61 MB at a cut (R6), 18 ms for 72 MB at area entry (R1/R3); `[nvn] tex_preupload_kb` 4096 / `tex_preupload_max` 12 | the 23 ms cut frame and the area-entry frames [measured cost]; fix unknown | medium | investigation | none yet: needs its own investigation (is the data prepared off-thread and only copied, or untiled on the render thread? 4.4 GB/s says copy-bound) |
| 6 | Guest libm `sinf`/`cosf`/`acosf` as host code, bit-exact (exhaustive test over all 2^32 inputs against the lifted function) | sdk `0x75007bb2b0` / `0x75007b4da0` / `0x75007b4910` (override the sdk symbol, no re-lift) | 0.1-0.2 ms over all threads, ~0.1 on the builder in the field [guess on 0.2-0.35 measured] | medium (bit-exactness) | 1-2 days | not briefed (small) |
| 7 | Builder's lifted code in general (75 % of its busy time, flat) | the lift's codegen | the only broad lever for the builder | | | 0079 (-O3, in progress) |
| 8 | Main's job poll, 5 ms of main's time | `f_71009b1ba0`/`0x9b24e0`/`0x9b10e0`/`0x9b20a0` + sdk CriticalSection via host_import | frees a core, no fps here | | | 0053 / 0065 (unchanged) |
| 9 | Render thread replay (`begin_draw` 3.4 ms, `run_list` 4.3) | `nvn_gpu` replay | headroom on weaker CPUs | | | 0051 / 0086 |
Cross-check of the open fps issues: **0055**'s premise (a 0.5 ms loss on the builder or render thread shows in the 1% low) rests
on the arrival-stamped number; with 2-4 ms headroom here it does not hold at 120 on this machine (it still may on 4 cores).
**0051** MT replay: not needed for 120 here (headroom p1 2.5 ms), still the lever for weaker CPUs. **0065 / 0053**: main's poll
unchanged at 5 ms of main. **0014** item 3 (host_import fast path): dispatch + host_import are 0.21-0.23 ms of the builder.
**0038**: no stall without a capture (R1-R6 had none attached). **0013** (battle HUD) and Tephra Cave: not measured (no
battle or cave fixture; tests/fixtures.tsv lists the gaps). **0071**: not touched.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
None. Analysis scripts used (scratch, not committed): per-thread busy / top functions from the folded stacks, slow-vs-median
frame zones from the frame trace, frame-csv cadence; the cutscene script without shots is described in 0110's Repro.

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-18 15:43: new
- 2026-12-18 15:43: status new -> triaged
- 2026-12-18 15:43: status triaged -> in-progress; branch  -> feature/perf-round2
- 2026-12-18 16:20: investigation done (xc1de-investigator): 6 runs (town, field, town trace, cutscene x3 incl. grass distance 1),
  Evidence 1-5, ranked list; briefs 0107 (hitch 1% low before the limiter), 0108 (grass cull host), 0109 (grass emit SIMD), 0110
  (grass rebuild at camera cuts); docs/re/grass.md + symbols.tsv. Not measured: battle, Tephra Cave (no fixtures). Status left for the lead.
- 2026-12-18 16:15: status in-progress -> fix-ready
- 2026-12-23 10:43: status fix-ready -> verifying
- 2026-12-23: resolved by the main session (rule 7): the survey is delivered; its findings are issues of their own (0107 to 0111).
- 2026-12-23 12:25: status verifying -> resolved
