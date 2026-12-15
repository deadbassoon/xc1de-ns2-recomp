---
id: 0047
title: Performance survey: ranked speed-ups for weaker hardware (render thread, game threads, compile)
type: chore
status: resolved
severity: S3
area: fps
found_in: dev@55194a0
branch: feature/perf-survey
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
The user, 2026-12-14: have we exhausted the performance we can get, and is there safe ground for reimplementing parts of
the game's rendering natively, for players on weaker hardware? A **no-code survey**: profile where the time goes and return a
ranked list of speed-ups (expected gain, risk, effort, the test that would guard each). Follows issue 0014's open list (items
2 -O3, 3 host_import fast path in game, 4 name lifted functions / host-replacement candidates); fold its answers in.

## Repro
1. Colony 9 town and field (fixture film-0027 or the 0037/0046 fixtures), `xc1de.fps=120` and 60, reference ini; turn and walk
   scripts (`tests/tt/perf_rotate.tt`, the walking script in `docs/plans/grass-ring-2.md`).
2. Weaker-CPU stand-in: the sandbox game pinned to 4 cores (set the process affinity of the sandbox xc1de_boot.exe after start,
   or `start /affinity`), also 6; note SMT. No GPU stand-in exists: say so, and size GPU work from the GPU timestamps instead.

## Expected / Actual
- Expected: a ranked list with numbers.
- Actual: only scattered numbers (below).

## Evidence
Known 2026-12-14 (this PC: Ryzen 9 7900X3D, RTX 4090, driver 610.88; 4K DLSS at native, 120 fps):
- GPU ~5.5 ms/frame (DLSS 1.57, shadows at shadow_scale 4 0.63): the GPU is not the limit here (0046 run 113512).
- Render thread 6.5-7.6 ms/frame (NVN command replay into Vulkan) holds the frame (0046).
- Game threads: grass instance lists fn 0x6a00c0 -> 0x6a87e0 and fn 0x742de0 -> 0x6a6ec0 ~0.4 ms (x1) to ~1.25 ms (x8)/frame;
  at x8 the render thread starts waiting on the game thread (0037 plan, walking runs).
- 0014 plan: import dispatch overhead, wake latency; B1 (-O2 native) measured equal to -O1 and dropped (0028 plan).

### Survey findings (xc1de-investigator, 2026-12-14)
Conditions: DLL dev@55194a0 clean (copy of the main checkout's `build\rt`, the installed code), install exe (lift `-O2 -mcpu=znver4`,
headers a98d59a2ab2d6512), `tests\ini\reference.ini` (4K, DLSS native, shadow_scale 4), fixture film-0027 (Colony 9 at night),
`tests/tt/perf_rotate.tt`. Other agents' sandbox games (grass-ring-2, save-pictures) ran during much of this; each number says.

**Compile (item 3)** [measured]
- `-O3` exe: `F:\Games\XB\work\measure\o3\xc1de_boot.exe`, built by a scratch copy of setup's compile/link (same flags but `-O3`,
  16 jobs at idle priority): 101 files in 189 s + 1 s link, same size as the `-O2` exe within 512 bytes. In-game A/B below.
- LTO with zig 0.17.1 (clang 22.1.8): `-flto` / `-flto=thin` on the link line fails (`lld-link: undefined symbol: nanl` in
  `zigc.lib`: zig LTO-compiles its own libc too). Objects compiled with `-flto` and linked *without* it link and run (tiny test),
  so lift-wide ThinLTO is possible as "compile with -flto=thin, link plain". Untested on the 120 MB lift (link time/RAM).
- PGO: `-fprofile-instr-generate` fails to link under zig (`__llvm_profile_runtime` missing: zig ships no profile runtime);
  `-fprofile-use=<file>` is accepted. The system LLVM (`C:\Program Files\LLVM`) is the same clang 22.1.8 and has
  `clang_rt.profile-x86_64.lib` + `llvm-profdata`: an instrumented build linked against that lib (MSVC ABI under a gnu target:
  untested) could produce a profile that zig's clang then reads. Feasible as an experiment, not as a player-side step.

**R1: render thread, unpinned, 120 fps** [measured] run `work\sandbox\perf-survey\runs\20261214-121807` (PASS; settings off
default besides the reference ini: `xc1de.fps=120 (agent-run)`, `debug.enabled=1`, `prof.sample_hz=500`, `prof.sample_window_s=10`,
`prof.trace=r1.ftrace`, `nvn.replay_stats=600` (-Set); no other game ran, the O3 build had ended). Place checked: `loaded` shot is
Colony 9 commercial district, daytime (10:27). Measured turn window 160-170 s: 114.1 fps, 1% low 74.8, worst 14.3 ms.
Warm-up turn: one 3171 ms frame at 147 s, all of it in `end/queue present` (vkQueuePresent blocked; nothing tracked changed): an
outlier of the driver/presentation, not reproduced yet.
- Per frame (hitch lines, 160-180 s): render thread replay 6.6 ms + present 2.0 (includes the limiter) + idle 0.2: the render
  thread is the frame. GPU 6.0 ms/frame (rstats).
- `nvn.rstats` (1800 draws/frame, 1170 pipeline binds, 2640 descriptor sets of which 43 % cached, 17 k binds of which 46 % same):
  replay 6.15 ms = draw setup 4.1 + vkCmdDraw 0.4 + outside draws 1.65. Draw setup per draw: sets 0.85 us (1.5 ms/frame, alloc+update
  0.28), pass 0.50 (0.9 ms), pipe 0.43 (0.8 ms: key 0.08, lookup 0.06, bind 0.26), dyn 0.23 (0.4 ms), vb 0.13, head 0.07, fb 0.06.
- Sampler, nvn-render busy, window t160: runtime code 57 %, NVIDIA driver (nvoglv64) 33 %, ntdll 8 %, DLSS/Streamline ~3 %.
  Inclusive: run_list 88 %, begin_draw 68 %, build_set 18 %, ensure_pass 14 % (half of it driver: render pass begin/end and
  their barriers), mirror_capture 5 %, tex_or_null 4.4 %, prepare_textures 3.7 %, FrameLimiter 5.4 % (3.4 % of it the final
  QPC spin), malloc/free ~3.3 %, `fs_list_matches` (a `std::string` find per draw under set_dynamic_state) 0.9 %.
  Driver time by caller: begin_draw 6.5 %, ensure_pass 6.4 %, Frame::alloc_set 3.5 %, build_set 2.8 %, set_dynamic_state 1.9 %,
  bind_sets 1.8 %, end_pass + barriers 3 %.
- Test artefact: `extras::decode_hdr_capture` (pq_eotf/srgb_oetf/lroundf per pixel of a 4K HDR capture) runs on the render thread
  for each `@shot` (5 % of the t170 window): a script `@shot` costs frames; keep shots out of measured windows.
- The frame trace (`prof.trace`) is not free: with it on, every HLE call takes `dispatch_call`'s slow path and two QPC reads
  (`RT/src/core/dispatch.cpp:386,450`): 25 % of guest-83's busy samples in R1 were `ft::now_ns`/QPC. Later runs leave it off.

**R2: baseline, unpinned, 120 fps, no trace** [measured] run `runs\20261214-123140` (PASS; -Set `xc1de.fps=120`,
`prof.sample_hz=500`, `prof.sample_window_s=10`, `prof.sample_out=r2.folded`, `nvn.replay_stats=600`; no other game ran during it).
Place: 2 `mpfmap/ma0101` loads, `loaded` shot as R1. Measured windows 150-160/160-170/170-178: **115.8 / 115.9 / 115.8 fps,
1% low 90.8 / 93.9 / 91.6, worst 12.4 / 11.5 / 13.8 ms** (the trace in R1 cost ~20 fps of 1% low). Render thread per frame:
replay 6.4-6.6 + present 2.1-2.2 (limiter included) + idle 0.0; GPU 6.1 ms; 1650-1730 draws. Busy: nvn-render 83 %, main 69 %,
guest-83 47 %, guest-86 25 %, workers 5-9 %: 2.8 cores registered (+ driver/DLSS threads the sampler does not see).
- guest-83 (`nvn.gprof`): submit 1.19 ms/frame, of it **write-watch poll 1.1 ms** (`mirror_capture time: at submit ... poll
  1.07-1.11 + copy 0.08 ms each`, 1.1 GB/10 s captured): the 0014 option 3, still open. guest-83's own profile is flat (top
  lifted function 3.4 %): no hot spot to port.
- Warm-up stall explained [measured]: the 3.2 s frame in R1 and R2 (3224 ms at 146.7 s) is the script's `@shot loaded`: the HDR
  screenshot ("gfx: HDR screenshot" at 146.89, png written 148.04) blocks present for 3.2 s. A tooling cost inside
  `perf_rotate.tt`'s warm-up window, not the game; the warm-up "stutter" number of every perf_rotate run so far includes it.

**Game threads (R1 sampler, window t160; guest-83's NVN-thunk share is inflated by the trace)** [measured]
- Busy share of wall time: nvn-render 82 %, guest-83 (frame builder) 69 %, main 69 %, guest-86 24 %, the job workers
  (guest-82/84/85, 115, 119-123) 3-8 % each; about 3.0 cores of registered threads, 2.17 cores of them guest code.
- Innermost lifted function, share of all guest busy time (ms of one core per frame at 115 fps):
  pose blend `f_7100019e20` 7.5 % (1.4 ms, spread over the workers, 0014 named it; already 7x faster since the SIMD headers);
  **main's job-wait loop** `f_71009b1ba0` + `f_71009b24e0` + `f_71009b20a0` + `f_71009b10e0` and the sdk
  `nn::os::detail::InternalCriticalSectionImplByHorizon::Enter/Leave`, `nn::os::LockMutex/UnlockMutex` it cycles: ~26 % (~0.55 of
  a core, all on `main`); guest-83's command building `f_7100772450`, `f_710076d640`, `f_7100773630`, `f_710076dba0` (callers of
  the NVN thunks through `dispatch_call`) 2.0/1.6/1.4/1.2 %; `f_71006d53a0` 1.7 %; the job runner `f_71009b4400` 1.6 %;
  `nn::os` condition variable 1.4 %; `sinf` 0.7 %. Everything else is under 1.3 % each: no single big game hot spot left.
- main: 38 % of its busy samples are `host_import` (main -> sdk calls of the loop above), 7 % `host_import` itself;
  `play::busy_pump` runs `keyboard_service()` + `SDL_GetTicks` before **every** SVC of main (`RT/src/gfx/play/play.cpp:82`):
  5.9 % + 1.4 % of main's busy time.

### Survey findings, leg 2 (xc1de-investigator on Fable, 2026-12-14)
All shares below are of wall time in R2's window t160 (`r2.folded`, 4970 samples per thread per 10 s; 1 % = 0.086 ms/frame at
115.8 fps), read with a scratch script that splits a folded profile by caller/callee. File:line is `RT/src/...` at dev@55194a0.

**Render thread, where the 6.4 ms go** [measured]
- The submit closure is 73.8 % (6.37 ms), `run_list` 71.3 %, `begin_draw` 56.8 % (4.9 ms); the limiter holds 21 % (17.5 % asleep,
  3.4 % QPC spin): **1.5 ms of slack per frame at the 120 cap**, so this PC would reach about 140 fps uncapped, and a CPU with
  0.6x its single-thread speed about 84 fps, 0.45x about 60 fps, with the render thread as the limit.
- `bind_sets` 17.6 % (1.52 ms), `gfx/nvn/nvn_replay.cpp:3971`: `build_set` (:3153) 15.4 % = resolving every binding and hashing
  it (self 4.9 %, `resolve_read` 1.2 %, views 1.4 %) + `Frame::alloc_set` 3.0 % (`nvn_gpu.cpp:659`, one `vkAllocateDescriptorSets`
  per miss) + `vkUpdateDescriptorSet(WithTemplate)` 2.4 % (:3716/:3759); `vkCmdBindDescriptorSets` 1.8 %. The cache
  (`g_set_cache`, per submission, looked up only *after* all bindings are resolved) hits 41 %: 2314 sets/frame, 1360 built, about
  one per descriptor-dirty draw (1277 of 1644 draws), which fits "set 0 = uniform buffers, new offsets every draw".
- `ensure_pass` (:1276) 11.6 % (1.0 ms): `vkCmdBeginRendering` 5.1 %, `vkCmdEndRendering` 1.1 %, barriers 0.6 %, and
  **2.4 % (0.21 ms) for the NVIDIA device-fault checkpoint of each pass**: `snprintf` of a tag (:1427-1432) then
  `Device::cmd_checkpoint` (`gfx/vk_device.cpp:1518`): a mutex, a `std::string` built from the tag and a `std::map` find. Passes
  per frame are not counted anywhere (see Diagnostics wanted).
- `set_dynamic_state` (:4331) 5.1 % (0.44 ms), of it **`fs_list_matches` 2.5 % (0.22 ms)** (:4191): its 8-slot memo is indexed
  by `(key pointer >> 4) & 7`, keys collide, and every miss builds a `std::string` from the key (`operator new` 0.8 %) for a
  `std::map<std::string,...>::find`. Called several times per draw (cull_off_fs, earlyz_fs, depth lists).
- Pipeline: `vkCmdBindPipeline` (driver) 3.8-4.8 % (0.33-0.41 ms, 1060 binds/frame), `graphics_pipeline` lookup 1.6 %, key 1 %.
- Textures: `prepare_textures` 3.0 %, `resolve_texture_ref` 2.1 %, `tex_or_null` 2.1 % under `begin_draw` (3700 resolves/frame).
- Outside draws 1.3 ms: `run_list` self 4.0 % (15.4 k bind commands/frame), `replay_begin_submit` 2.1 %, `dlss_replay` 1.7 %,
  `free`/`new` directly in `run_list` 1.5 %, `flush_pending_reports` 0.7 %, `Renderer::end_frame` 1.9 %.
- Driver total 33 % of busy time: it is entered once per Vulkan call; fewer calls is the only lever (no driver thread to add).

**guest-83's submit: the write-watch poll is one system call, not user code** [measured + read in code]
- `mirror_capture_take` (`gfx/nvn/nvn_gpu_pool.cpp:1610`) 12.9 % of guest-83's wall time, 11.8 % of it with the thread inside
  the kernel under `mem::ww::capture_poll` (`mem/write_watch.cpp:750`): `GetWriteWatch(WRITE_WATCH_FLAG_RESET)` over the armed
  span of each of the 12 mirrored pools (248 MiB), :792. The copy is 0.08 ms for 0.93 MB of written pages per frame. So the
  1.1 ms is the kernel walking and resetting the page table entries of the whole armed span (and its TLB shoot-down, which
  interrupts every core the process runs on), every frame, to find ~230 written pages.
- guest-83's own chain per frame (`nvn.gprof`): submit 1.19 + sync 0.21 + other 5.0 = 6.4 ms, then 2.24 ms waiting in present.
  So the frame builder has barely more slack (2.2 ms) than the render thread (1.5 ms): **two co-limiters**, and the poll is 17 %
  of the builder's chain.

**main: the job loop spins** [measured + read in lifted code]
- `f_71009b5ee0` (the job system's "help until done" loop, called from `f_71009c7b80`) is 22.5 % of main's wall time with 4 of
  1117 samples in a wait: it never blocks. 2.8 % of it runs jobs (`f_71009b4400`); the other **19.7 % (0.2 core, 1.7 ms/frame)
  polls**: `f_71009b20a0` walks the queues and for each calls `f_71009b24e0`, which locks and unlocks that queue's
  `nn::os::Mutex` through `host_import` (`f_71009d13c0/13d0` -> sdk `f_7500166d10` -> `f_7500171ea0`/`f_7500171de0`, the two
  hottest leaves on main at 11.3 % and 11.2 %). A second poller, `f_71009b4fc0` -> `f_71009b4950` -> `f_71009b1ba0`, is 16.4 %
  (6.2 % of it real waits).
- So of main's 69 % "busy", about 30 points are polling for jobs. It costs no frame time while a core is free; on a 4-core
  it competes with the workers it waits for, and every poll takes the queue mutexes the workers need.
- `play::busy_pump` (`gfx/play/play.cpp:82`) 4.2 % of main's wall time (0.36 ms/frame): `keyboard_service()` reads
  `SDL_GetTicks` (3.5 % inclusive) before every SVC, and a spinning main makes many SVCs.

**Leg 2 runs** [measured] All: DLL dev@55194a0 clean, reference ini, fixture film-0027, `tests/tt/perf_rotate.tt`, sandbox
`work\sandbox\perf-survey\runs\<stamp>`, PASS, place checked by the `mpfmap/ma0101` load and the script marks. Settings off default
besides the reference ini: `debug.enabled=1`, `prof.sample_hz=500`, `prof.sample_window_s=10`, `prof.sample_out=<tag>.folded`,
`nvn.replay_stats=600`, `xc1de.fps` as listed (all -Set). Pinned runs: `sched.host_cpus=<mask>` (-Set) and the process affinity
set to the same mask by a scratch watcher 0.06-0.2 s after the process started (read back; the runtime logged
`host_cpus ff: using processors ff of ff`). Masks on the 7900X3D: processors 0-11 are the six V-cache cores (one CCD, 96 MB L3),
12-23 the six frequency cores (32 MB L3). `ff` = 4 cores with SMT, `55` = 4 cores without, `fff` = 6 cores with SMT, `f` = 2 with.
Other agents' games ran between these runs, never during one (the machine-wide lock); their builds may have. Today's scene has
1800-1880 draws/frame in the measured turns; R2 had 1640-1730, so compare R2 per draw, not per frame.

| run (stamp) | variant | fps, measured windows | 1% low | replay ms (us/draw) | builder: other / rec / submit (poll) ms | present wait ms |
|---|---|---|---|---|---|---|
| R2 123140 | unpinned, 120 | 115.8 / 115.9 | 90.8 / 93.9 | 6.1-6.2 (3.7) | 5.0 / 7.3 / 1.19 (1.10) | 2.2 |
| o3 132316 | unpinned, 120, `-O3` exe | 115.7 / 114.5 | 90.1 / 80.6 | 6.2-6.8 (3.5) | 5.1-5.4 / 7.6-7.8 / 1.19 (1.09) | 1.9-2.1 |
| p6c12t 131631 | `fff`, 120 | 115.8 / 115.9 | 94.9 / 98.7 | 4.95-5.14 (2.75) | 3.1-3.3 / 4.5 / 0.78 (0.73) | 4.3-4.6 |
| p4c8t 130509 | `ff`, 120 | 116.0 / 115.9 | 97.1 / 94.7 | 5.8-6.2 (3.3) | 3.8-3.9 / 5.1 / 0.93 (0.88) | 3.2 |
| p4c4t 133042 | `55`, 120 | 116.0 / 116.0 | 93.5 / 95.6 | 4.94-5.04 (2.7) | 3.6 / 4.35 / 0.78 (0.73) | 4.1-4.2 |
| p4c8t60 132645 | `ff`, 60 | 60.0 x4 | 53.7-55.5 (worst 19-20 ms) | 6.2-6.8 | 5.4 rec / 0.81 (0.75) | idle 5-7 |
| exp1 133411 | unpinned, 120, `nvn.push_uniforms=1`, `nvn.ubo_only_rebind=1`, `nvn.mirror_valid_s=5` | 114.9 / 115.7 | 85.7 / 93.5 | 5.8-6.15 (3.25) | 4.9-5.0 / 7.4-7.5 / 0.90 (0.83) | 2.6-2.8 |
| u240 133744 | unpinned, `xc1de.fps=240` | 111.1 / 112.2 | 66.9 / 67.1 | 6.3-6.4 (3.4) | 4.9 / 7.7 / 1.24 (1.15) | 2.4-2.5 |

- **Core count is not the limit on this CPU class**: four V-cache cores, with or without SMT, hold 116 fps with the same lows as
  all 24 processors, and 60 fps on 4 cores has the same 1% low (54-55) as earlier unpinned 60 fps runs (53-56, sandboxes
  `measure`, `next`). The sampler sees 1.8-2.6 busy cores of registered threads. What a weaker CPU lacks is **single-thread
  speed** on two chains: the render thread's replay and the frame builder (guest-83). No pinned run made either the limit at
  120: both still wait in present. The stand-in cannot slow a core down: the estimates above (0.6x speed -> ~84 fps) are arithmetic.
- **Confining the game to the V-cache CCD is the largest gain measured in this survey** (this PC and other two-CCD X3D parts
  only): replay 6.2-6.8 -> 5.0 ms (-20 to -25 % per draw), the builder's own work 5.0 -> 3.1-3.6 ms and `rec` 7.3 -> 4.4 ms,
  the write-watch poll 1.10 -> 0.73 ms; present wait (slack) doubles from 2.2 to 4.1-4.6 ms. Unpinned the runtime puts the six
  console cores on processors 12,10,8,6,4,2 (`sched: console cores ... mask 1554`: one of them a frequency core) and leaves
  every other thread, the render thread included, to Windows on all 22. Not separated yet: how much comes from `sched.host_cpus`
  alone (guest threads) and how much from the process affinity (render thread, driver threads): run `hcfff` below.
- `ff` (4 cores, SMT) is slower on the render thread than `55` (5.8-6.2 vs 5.0 ms): with `ff` the console cores' ideal
  processors are 7,6,5,4,3,2, three SMT pairs, so the render thread shares physical cores with guest threads, main's job
  polling among them [guess for the cause; the 1 ms is measured].
- **`-O3`: no gain** (builder 5.1-5.4 vs 5.0 ms, guest busy cores 2.90 vs 2.82, fps and lows equal or worse). Dropped, like
  `-O2 -march=native` before it. The lifted code's profile is flat; the compiler level is exhausted.
- **Existing keys, exp1**: `push_uniforms` + `ubo_only_rebind` cut the descriptor zone from 0.89 to 0.70 us/draw (alloc+update
  0.30 -> 0.13; 153 draws/frame take the uniform-only path): **-0.35 ms/frame on the render thread** at no code cost; no
  pipeline compiles in the warm-up turn, 0 errors. Picture not compared. `mirror_valid_s=5` did nothing for the poll: the valid
  set stayed 46 MiB (it is the working set, all in use), poll 0.83 ms (inside the unpinned spread 0.83-1.15).
- `xc1de.fps=240` does not uncap: presents stay at 111-115/s with both threads waiting in present, and the 1% low drops to
  67. The ~116/s ceiling is presentation, so no run here can show a gain as fps; gains are stated as ms of the two chains.

**2 cores / 4 threads and a traced frame** run `134812`, `f`, 120, `nvn.trace_sec=128`: **FAIL (freeze)**, a test artefact: the
watchdog saw no frame tick after the traced frame 14449 (the frame trace on two cores outlasted it; freeze report in the
sandbox). Before the trace, standing in Colony 9 (t110-t130, not the turn): **104-112 fps, 1% low 69-72** against 116 / 96-100
standing in the 4-core runs; guest-83's own work 5.7-5.9 ms (3.8 on `ff`), `sync` 0.8-1.0 ms, present wait down to 1.5-1.9 ms.
On 2c/4t the **frame builder** becomes the limit (its jobs and main's polling share two cores); the cliff is between 2 and 4 cores.
- The traced frame (1735 draws) [measured, in trace mode]: **584 render passes with colour targets, 462 of them (79 %) begin on
  the same colour targets as the pass before**; the G-buffer set (t274-278, 1280x720) alone begins 275 times, in runs of one
  pass per draw between draws with identical shaders and depth state (EQUAL, no write). 558 of the 1735 draws start a pass.
  Not proven that an untraced frame does the same (the trace may end passes itself), but the profile fits ~500 passes a frame:
  0.21 ms of checkpoint tags and 0.44 ms of `vkCmdBeginRendering`. The reason for each restart is not logged anywhere.

**Multi-threaded recording, sized** [read in code]
- The replay is one state machine: `nvn_replay.cpp` keeps the NVN state (`S`), the open pass (`P`), the dirty bits, the bound
  sets and pipeline, the per-submission set cache, pending barriers and feedback state in file-scope globals, and records into
  one `VkCommandBuffer` (`F->cb`). Texture layouts (`tex_transition`), first-use uploads (`tex_ensure_current`), mirror-capture
  copies and query reports are side effects in command order.
- A parallel version would cut the frame's command lists at pass boundaries, give each chunk its own replay context and command
  buffer, and needs first a serial pre-pass that (a) replays only the binds to snapshot `S` at each cut and (b) performs every
  ordered side effect (layout changes, uploads, copies) so chunks only read. Then 4.5 of the 6.4 ms (draw setup + draw calls)
  could spread over 2-3 threads: roughly 6.4 -> 3.2-3.9 ms on the render thread, at 10-15 % more total CPU.
- Verdict: weeks of work on the file that carries most of this port's rendering fixes, and it buys nothing below 4 free cores
  (2c/4t is already short of cores). The single-thread items below remove 1.2-1.9 ms first, for days of work. Last in the order.

**0014's open items, answered**
- Item 2 (`-O3`): measured, no gain. LTO: possible as "compile `-flto=thin`, link plain", untested on the lift. PGO: not with
  zig alone. Neither is promising: the lifted code's profile is flat and the two limiting chains are runtime code and system calls.
- Item 3 (`host_import` fast path in game): it is in (`core/abi_glue.cpp:34`, `core/nxmodule.cpp:318`) and lean. What is left
  on main, `host_import` 5.0 % + `import_fast` 3.0 % of wall time, is call volume from the job polling, not per-call overhead.
- Item 4 (host replacements): the only self-contained hot lifted function is still the pose blend `f_7100019e20` (1.4 ms of
  core time per frame, on the workers). The frame builder's command building is flat (top function 3.4 %). The answer to "is
  there safe ground for reimplementing parts of the game's rendering natively": no single part of the *game's* renderer is worth
  replacing; the rendering cost that limits the frame is already native code (the runtime's replay), and that is where the
  ranked items are.

**More runs** [measured]
- `hcfff` 135107 (unpinned process, only `sched.host_cpus=fff`): the builder keeps most of its gain (own work 3.8-4.3 ms, `rec`
  5.2) but the frame is **worse**: 108.2 / 112.0 fps, 1% low 64.1 / 66.3, `sync` 1.0-1.5 ms, replay 5.9-6.6 ms. One run, cause
  not found (guest threads crowded onto one CCD while the render and driver threads stay outside it is the guess). So the gain
  needs the whole process on the CCD; the key alone is not a setting to recommend.
- `ufree` 135934 (unpinned, `xc1de.fps=240`, `gfx.present_mode=immediate`, swapchain logged `present mode immediate`): still
  116.0 / 115.5 / 116.0 fps (1% low 98.5 standing, 91.8 / 95.8 turning), present wait 2.6 ms. Something else holds 116/s (not
  the game's limiter, not FIFO); not found. It serves as a second unpinned baseline of today's scene: replay 6.2-6.4 ms
  (3.4 us/draw), builder 4.7 / 7.35 / 1.16 (1.07).
- Repeats, same settings as `ufree` (so capped at 116 as well): `ufreefff` 140505 (mask `fff`): 116.0 / 116.0 fps, 1% low
  98.4 / 99.1, replay 5.1-5.3 ms, builder 3.1-3.2 / 4.6 / 0.80 (0.76), present wait 4.3-4.4: **the CCD gain repeats** (-1.1 ms
  replay, -1.6 ms builder against `ufree`). `ufreeexp` 140833 (`push_uniforms` + `ubo_only_rebind`): replay 5.9-6.1 ms against
  6.2-6.4: **-0.25 ms**, a little under exp1's -0.35.

### Ranked list (2026-12-14)
Reference, unpinned at 120 in today's scene: **render thread 6.8 ms of work per 8.62 ms frame** (replay 6.3 + end of frame;
1.8-2.5 ms waiting), **frame builder (guest-83) 6.0 ms** (2.6 ms waiting in present), GPU 6.0 ms. "%" is of that thread's work.
No run can show fps above 116 here, so gains are ms on the two chains; a CPU with k times this one's single-thread speed
reaches about `min(1000 / (6.8 / k), 1000 / (6.0 / k))` fps before any of this. "4-core": what the `55` / `ff` / `f` runs say.

| # | Candidate | Where | Gain | 4-core stand-in | Risk | Effort | Guard test |
|---|---|---|---|---|---|---|---|
| 1 | Keep the whole process on the CCD with the large L3 on two-CCD X3D CPUs (auto-detected, `[sched]` key to turn off) | `kernel/sched.cpp:199` (process mask is only read today), start-up | render -1.2 ms (-19 %), builder -1.5 to -1.9 ms (-27 %), poll -0.35 ms [measured, 4 pinned runs] | it *is* the `55`/`fff` result; no effect on one-CCD CPUs (most weaker ones) | low: fewer processors for the driver's and loader's threads (loading time not measured) | small | `perf_rotate`: replay <= 2.9 us/draw, `guest_other` <= 3.7 ms on this PC; log line + no-op on a one-CCD CPU; load time of the fixture not longer |
| 2 | Small replay fixes: pass checkpoint tag without `snprintf`/string/map per pass; `fs_list_matches` memo per shader instead of 8 colliding slots; the `new`/`free` in `run_list` | `nvn_replay.cpp:1427`, `vk_device.cpp:1518`; `nvn_replay.cpp:4191`; `run_list` :7733 | render -0.5 ms (-8 %): 0.21 + 0.22 + 0.13 [measured shares] | same | low | 1 day | rstats `pass` 0.50 -> ~0.38 and `dyn` 0.24 -> ~0.12 us/draw; unit test: new `fs_list_matches` equals the old one over all list keys x shader hashes; a device-lost report still carries pass tags |
| 3 | `push_uniforms` + `ubo_only_rebind` on by default | keys exist (`nvn_pipeline.cpp:768-785`, `nvn_replay.cpp:5172`) | render -0.25 to -0.35 ms (-4 to -5 %) [measured, 2 runs] | same | medium-low: another binding path for every draw; picture not compared yet | flip + soak | rstats `sets` <= 0.72 us/draw; `@shot` pairs on/off at fixed frames equal; validation-layer run clean |
| 4 | Fewer render-pass restarts (79 % of the traced frame's passes restart on the same targets) | `ensure_pass` :1276, the 36 `end_pass()` call sites | render up to -0.5 ms (-7 %) + some GPU [guess until counted] | same | medium: pass parameters carry correctness fixes (read-only depth, feedback loops) | probe 0.5 day, fix days | new rstats passes/frame falls from ~500; `[nvn] rt_check` clean; shot pairs equal |
| 5 | Write-watch poll: watch only the pages written lately, protect the rest (first write faults once and moves the page to the watched set) | `mem/write_watch.cpp:750`, `nvn_gpu_pool.cpp:1610` | builder -0.8 to -1.0 ms (-15 %) [poll measured; the split is a design] | poll is 0.73-0.88 ms there: -0.6 ms | medium-high: read-only guest pages (kernel-mode writes such as file reads into them fail instead of faulting: every host write path must unprotect first); the flicker fixes rest on this code | 1-2 weeks | `mirror_capture time` poll <= 0.15 ms; write-fault counter; the mirror_capture flicker scenes; a long soak |
| 6 | main's job polling gives the processor away when it finds nothing (and `busy_pump` reads the clock every Nth call) | entry hooks on `f_71009b20a0` / `f_71009b4400` (as `kernel/busy_mutex.cpp` does for `LockBusyMutex`); `gfx/play/play.cpp:82` | no frame gain with free cores; frees 0.25-0.3 core; `busy_pump` -0.36 ms of main | `ff`: the render thread's +1 ms against `55` may be this [guess]; `f`: relief for the starved builder | low-medium: a yield in a spin loop; latency if it yields to the wrong thread | 1-2 days | sampler: main busy 69 % -> ~45 %; fps and 1% low not lower on masks `fff`, `ff`, `f`; `[kernel] wait_stats` wake latency unchanged |
| 7 | Skip rebuilding texture sets whose inputs did not change (today every draw resolves and hashes all bindings before the cache lookup) | `build_set` :3153, `bind_sets` :3971 | render -0.3 ms [guess: 950 hits/frame x ~0.35 us] | same | medium: a stale set shows the wrong texture | days, after 3 | new counter "hits with unchanged inputs"; debug key that builds anyway and compares |
| 8 | Multi-threaded recording | all of `nvn_replay.cpp` | render -2.5 to -3.2 ms (-40 to -50 %) with 2-3 recorders, +10-15 % total CPU | none below 4 free cores | high | weeks | every rendering regression check there is |
| 9 | Native pose blend `f_7100019e20` (0014) | lifted main+0x19e20 | 1.4 ms of worker time; no chain gain at 120 here | helps where workers are short (`f`) | medium | days + an A/B harness (run both, compare outputs) | bit or tolerance compare against the lifted version over a session |
| - | `-O3`, `-O2 -march=native` | setup compile | 0 [measured] | - | - | - | dropped |
| - | LTO / PGO of the lift | setup compile | unknown, expected small (flat profile) | - | toolchain | high | parked |

Order: 1 (this PC; days), 2, 3 (needs the picture soak), then one diagnostics change for 4, 5 and 7 (below), 4, 6, 5, 7, 8.
Items 2-4 together are about -1.2 ms of the render thread's 6.8 (-18 %); 5 is -15 % of the builder's chain. GPU: no stand-in
exists; at 4K DLSS native the 4090 needs 6.0 ms, so a weaker GPU is limited by GPU time first and the levers are the existing
settings (output resolution, DLSS mode, `shadow_scale`), not replay work.

### Diagnostics wanted (first step for `xc1de-feature`, all under the existing `[nvn] replay_stats`)
1. rstats: render passes per frame and why each began: which `ensure_pass` comparison failed (targets, depth read-only, depth
   general, colour general, feedback, extent, int outputs) or which caller ended the pass before (upload, copy, clear, barrier
   flush, capture copy, hudless, query, compute).
2. The `nvn.pool: mirror_capture time` line: `GetWriteWatch` calls per poll, MiB of span scanned, pages armed, pages returned,
   and the number of distinct pages written in the last 60 polls (the size a "hot" watched set would have).
3. rstats: descriptor-set cache hits whose bindings were unchanged since that program's set was last built.
4. Tooling: find what holds presents at 116/s with `xc1de.fps=240` + `gfx.present_mode=immediate`, so a perf run can show
   headroom as fps; and keep `[nvn] trace_sec` away from 2-core runs (freeze, run 134812).

## Root cause
Not a defect: a survey.

## Fix
Investigate (xc1de-investigator), no code changes on dev paths (scratch scripts and build variants in the sandbox are fine):
1. Render thread: break its 6.5-7.6 ms into replay stages with the sampler (`[prof] sample_hz/sample_window_s/sample_out`) and the
   NXFT frame trace: command decode, state translation, descriptor/pipeline lookups, barriers, submits, locks/waits. Name the top
   functions with file:line. Ideas to size: multi-threaded recording, caching of repeated draw state, fewer locks/allocations.
2. Game threads: top lifted functions by self time (name them via the exe map, 0014 item 4), with what each does where known
   (grass lists, culling, skinning, animation, memcpy/math leaf functions). For each candidate for a native (host) replacement:
   how self-contained it is, the gain, and how its output could be checked against the lifted original (A/B test).
3. Compile: measure `-O3` (`XC1DE_ZIG_OPT=O3`, 0014 item 2) and say whether PGO/LTO is feasible with the zig toolchain; 0014
   item 3 (host_import fast path) in game.
4. 4-core and 6-core pinned runs: which thread becomes the limit, fps / 1% low at 60 and 120.
5. Output: a ranked table in this issue (gain ms and %, risk, effort, guard test, depends on), then split the top items into
   their own issues only if the main session asks. Keep perf numbers honest: other agents build and run games in parallel and the
   user's OBS may attach (issue 0038); repeat a run when a number matters and state the conditions of each.
Out of bounds: the user's game and install (agent-run only), merging, pushing. Budget ~100 turns; write findings into this file as you go.

## Regression check
None for the survey itself (no code change). Each ranked item names its guard test in the table.
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
None: no code was changed. Scratch scripts only (a process-affinity watcher and a folded-profile splitter, in the session scratchpad).
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
None: a survey, nothing to install. The main session decides which ranked items become issues.

## History
- 2026-12-14 12:10: new
- 2026-12-14 (main session): filed at the user's request; next: investigate (xc1de-investigator), no code changes.
- 2026-12-14 12:10: status new -> triaged
- 2026-12-14 12:10: status triaged -> in-progress; branch  -> feature/perf-survey
- 2026-12-14 (xc1de-investigator, leg 2): pinned runs (4c/8t, 4c/4t, 6c/12t, 2c/4t; 60 and 120), -O3 A/B (no gain), existing-key
  experiment, traced frame, profile splits; ranked list and wanted diagnostics written. Next: the main session picks items to split.
- 2026-12-14 (main session): the 116 fps ceiling is the runtime's VRR-friendly cap below the refresh rate (`frame_limiter.cpp:316` suggest_vrr_cap; the user's launcher setting), not a defect; not pursued. Items 2+3 -> issue 0049, item 5 -> 0050, item 8 planned in 0051. Survey done.
- 2026-12-14 14:18: status in-progress -> resolved
