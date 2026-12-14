---
id: 0047
title: Performance survey: ranked speed-ups for weaker hardware (render thread, game threads, compile)
type: chore
status: in-progress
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
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-14 12:10: new
- 2026-12-14 (main session): filed at the user's request; next: investigate (xc1de-investigator), no code changes.
- 2026-12-14 12:10: status new -> triaged
- 2026-12-14 12:10: status triaged -> in-progress; branch  -> feature/perf-survey
