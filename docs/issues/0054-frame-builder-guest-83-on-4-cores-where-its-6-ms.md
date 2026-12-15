---
id: 0054
title: Frame builder (guest-83) on 4 cores: where its 6 ms go beyond the write-watch poll
type: chore
status: resolved
severity: S3
area: fps
found_in: dev@55194a0
branch: feature/frame-builder-survey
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
The frame builder guest-83 takes ~6.0 ms per frame (0047 leg 2) and is the co-limiter with the render thread; on 2c/4t it
becomes the limit. 0050 removes ~0.9 ms (write-watch poll). Where does the rest go, and what can shorten it safely?
Part of the 4-core track (user, 2026-12-14: focus on 4-core CPUs, which also helps 120 fps; Steam Deck later, the user has one). Measure on the 4-core stand-in (4 pinned cores, also the non-V-cache CCD) as well as unpinned; 0047 "Survey findings, leg 2" has the method and scratch scripts.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence

### Part 1: 0047's profiles read again for guest-83 (xc1de-investigator, 2026-12-14; no new game run)
Source: the folded sampler profiles of 0047 leg 2 in `F:\Games\XB\work\sandbox\perf-survey\*.folded` (DLL dev@55194a0 clean, reference
ini, fixture film-0027, `tests/tt/perf_rotate.tt`, 500 Hz, 10 s windows; run settings in 0047 "Leg 2 runs"). Window t160 (inside
PERF_MEASURE), thread guest-83, ms per frame = share of the thread's wall time x frame time. Read with scratch scripts (a tree /
caller-callee splitter of the folded file; session scratchpad, not committed). The sampler marks a sample `[wait]` when the thread
sits behind a `syscall` instruction: "wait" below is blocked *or* working inside the kernel; "busy" is user code (a thread that is
ready but not scheduled also counts as busy).

**What guest-83 is** [measured, read in the stacks]: a worker of the game's job system (`f_71009a5180` -> job loop `f_71009b5ee0`)
whose main job is the render job `f_71009c7e40`: build `f_71009ad980` -> `f_7100005700` -> `f_710099c2c0`, then end of frame
`f_71009729f0` -> `f_71007704d0` (submit, present). Between two render jobs it sleeps on the job system's condition variable
(`f_71007c0310` -> `nn::os` wait `f_7500163900` -> `svc_wait_pwk`) until main posts the next one.

**One frame of guest-83, unpinned at the 120 cap (R2 `123140`, 8.64 ms)** [measured]

| ms | what |
|---|---|
| 3.55 | build `f_710099c2c0`, user code: scene pass `f_710067a900` 1.83; `f_710067a040` (through the `fx_arena::wrap_draw` hook) 1.62, of it the map update (`gfx_ns2 map_update` hook -> the game's slot 2, a recursive walk `f_710073e6c0`) 0.83 and the model update (`ns2_model_update` hook -> `f_71006b0d60`) 0.52; rest 0.10 |
| 1.12 | submit: 1.02 inside the kernel in `mem::ww::capture_poll` (the write-watch poll, **0050's item**) + 0.10 user code |
| 0.19 | `nvnSyncWait` (wait for the GPU) |
| 0.23 | other jobs the thread picks up in its job loop (`f_71009b4400`) |
| 0.16 | job-loop overhead, of it ~0.05 `SetThreadCoreMask` (below) |
| 2.37 | waiting in `nvnQueuePresentTexture` (back pressure of `present_ahead`: the render thread has not finished the frame before) |
| 0.90 | **asleep, waiting for main to post the next render job** |

- So the "6.0-6.4 ms builder" of 0047 (`nvn.gprof`: frame - present = submit + sync + `guest_other`) is **5.1 ms of work and 0.9 ms
  of waiting for main**: `guest_other` 5.0 = 4.1 busy + 0.9 asleep. The builder is not one chain: the frame's serial chain is
  *main's hand-over (0.9 ms, on main)* + *builder (5.1 ms)*; anything that shortens the builder alone leaves the 0.9 ms standing.
- By kind of code (busy 4.04 ms): **lifted game code 3.12 ms (77 %)**, NVN thunks while recording 0.39 (18.2 k commands per frame:
  21 ns each, nothing to gain from a faster thunk path), `dispatch_call` self 0.08, `host_import` self 0.03, `memcpy`/`memset` 0.12,
  system DLLs 0.19, lifted SDK 0.09, SVCs 0.05. Hottest lifted function 1.6 % of wall time (`f_710073e7c0`, 0.14 ms), then
  `f_7100697cc0` 1.4 %, `f_710076dba0` 1.2 %: flat, as 0047 said. Hottest thunks: `BindTexture` 0.10 ms (half of it
  `textures_note_bound`), `BindProgram` 0.05, `SetRenderTargets` 0.04.
- `SetThreadCoreMask` from the job loop [measured + read in code]: the job workers (guest-82..86) call it between jobs
  (`f_71009b5ee0` -> `f_7500170900` -> `svc_set_thread_core_mask`); 80 samples per 10 s over the five threads (0.14 ms of core time
  per frame, 0.05 ms of it on guest-83), almost all inside the kernel. `kernel::sched_apply` (`RT/src/kernel/sched.cpp:363`) makes
  four system calls each time (`SetThreadAffinityMask`, `SetThreadIdealProcessorEx`, `SetThreadPriorityBoost`, `SetThreadPriority`),
  whether or not mask, ideal core and priority changed. Whether the ideal processor really moves between jobs is not known
  (`[kernel] thread_log` would say, but it logs a backtrace per call).

**The same split across 0047's runs** [measured] (ms per frame; `ff` = processors 0-7 = 4 V-cache cores with SMT, `55` = the same
without SMT, `f` = 2 cores with SMT; all with the whole process pinned)

| | R2 unpinned 120 | `ufree` unpinned 120 | `fff` 120 | `ff` 120 | `55` 120 | `ff` 60 | `f` 120 (standing, t110-120) | unpinned `fps=240` |
|---|---|---|---|---|---|---|---|---|
| frame | 8.64 | 8.64 | 8.63 | 8.63 | 8.62 | 16.67 | 9.26 | 8.96 |
| build, busy | 3.55 | 3.55 | 2.14 | 2.47 | 1.88 (?) | 2.76 | 2.75 | 3.65 |
| - scene pass | 1.83 | 1.84 | 1.05 | 1.32 | 1.69 | 1.43 | 1.54 | 1.90 |
| - `f_710067a040` (map + model update) | 1.62 | 1.60 | 1.03 | 1.08 | 0.14 (?) | 1.24 | 1.15 | 1.66 |
| submit: poll in kernel + user | 1.02 + 0.10 | 1.01 + 0.08 | 0.76 + 0.03 | 0.80 + 0.06 | 0.82 + 0.08 | 0.62 + 0.08 | 0.83 + 0.04 | 1.08 + 0.07 |
| sync wait | 0.19 | 0.18 | 0.24 | 0.78 | 0.16 | 0.00 | 1.10 | 0.25 |
| other jobs | 0.23 | 0.22 | 0.15 | 0.59 | 0.02 | 0.12 | 0.05 | 0.82 |
| wait in present | 2.37 | 2.65 | 4.45 | 3.25 | 4.53 | 0.00 | 1.82 | 2.67 |
| asleep until main posts the job | 0.90 | 0.73 | 0.69 | 0.56 | 0.97 | 12.97 | 2.55 | 0.17 |

- **Where the builder runs matters more than what it runs**: the same lifted code takes 3.55 ms unpinned and 2.1-2.5 ms with the
  process on the V-cache CCD (0047 item 1). Unpinned, console core 0's ideal processor is 12, a frequency core without V-cache
  (`sched: ... ideal processors (as masks) 1000 400 100 40 10 4 for cores 0..5`); which console core guest-83 has is not logged in
  those runs (`[sched] place_log` in the new runs below).
- At 60 fps the builder sleeps 13 of 16.7 ms waiting for main and never waits in present: the pacer is main's frame limiter, not
  the render thread. Its build costs 2.76 ms a frame against 2.47 at 120 on the same mask (colder caches at half the rate).
- `55` (?): the map/model update half is missing from guest-83 (0.14 ms) and from every other thread in that profile, while
  `nvn.gprof` still says `guest_other` 3.55 ms; the profile has 4603 of 5000 samples. Not explained; re-measured below.
- 2c/4t (`f`): sleeping for main rises to 2.55 ms and sync to 1.1 ms: on two cores the builder is held up by *main* and by the
  render thread, more than by its own work (2.75 ms build).

### Part 2: new runs (2026-12-14, 15:12-16:03)
All: DLL of this branch at 756343a, clean (= dev@490cdf0 code: grass ring in, 0049 and 0050 not), install exe, reference ini,
fixture film-0027, `tests/tt/perf_rotate.tt`, sandbox `work\sandbox\frame-builder-survey\runs\<stamp>`, all PASS, place checked
(`mpfmap/ma0101` load, PERF marks; 120 runs present 115-116/s, 60 runs 59.9/s). Settings off default besides the reference ini, all
from -Set / -DebugMode: `debug.enabled=1`, `prof.sample_hz=500`, `prof.sample_window_s=10`, `prof.sample_out=<tag>.folded`,
`nvn.replay_stats=600`, `sched.place_log=1`, `xc1de.fps` and the extra key as listed. Pinned runs: `sched.host_cpus=<mask>` plus
the process affinity set to the same mask by a scratch watcher 0.03-0.05 s after the process started (read back). Masks: `ff` =
processors 0-7 (4 V-cache cores, SMT), `55` = the same without SMT, `ff000` = processors 12-19 (**4 frequency cores, 32 MB L3,
SMT: the non-V-cache stand-in**). Overlaps: a scratch logger listed build tools and games every 15 s; nothing ran beside runs 1-6
and 8; during `strict120` another agent's build (ninja, clang-cl, lld-link, 37-49 % CPU) ran 16:00:14-16:01:51, in its load and
standing phase, ending before PERF_MEASURE. Other agents' games ran between my runs (the machine-wide lock), never during one.
Profiles: `work\sandbox\frame-builder-survey\<tag>.folded`; window t160 at 120, t170-t190 at 60.

| run (stamp) | variant | fps / 1% low, measured windows | replay ms | build, busy | submit (poll) | sync | wait in present | asleep for main | `guest_other` |
|---|---|---|---|---|---|---|---|---|---|
| `a120` 151201 | unpinned, 120 | 115.6 / 115.8; 83.4 / 87.4 | 6.5 | 3.59 | 1.22 (1.12) | 0.22 | 1.92 | 0.80 | 5.28 |
| `ws120` 155419 | unpinned, 120, `kernel.wait_stats=10` | 116.0 / 115.9; 92.9 / 92.7 | 6.6-6.7 | 3.66 | 1.20 (1.11) | 0.21 | 2.15 | 1.10 | 5.2 |
| `strict120` 155315 | unpinned, 120, `sched.affinity=strict` | 115.4 / 115.7; 82.7 / 90.3 | 6.9 | 2.33 (sampler lost 18 %) | 1.06 | 1.1-1.4 | 2.1 | 0.63 | 4.3-4.4 |
| `ff120` 152332 | `ff`, 120 | 115.9 / 116.0; 95.8 / 94.8 | 6.2-6.3 | 2.53 | 0.84 (0.78) | 0.17-0.23 | 3.97 | 0.82 | 3.73 |
| `n55` 154515 | `55`, 120 | 116.0 / 116.0; 96.2 / 96.9 | 5.2-5.3 | ~2.6 (from gprof) | 0.92 (0.87) | 0.04-0.08 | 4.2-4.4 | 0.94 | 3.5-3.7 |
| `fq120` 153044 | `ff000`, 120 | 115.0 / 114.8; 92.6 / 92.3 | **7.6-7.7** | 3.80 | 1.11 (1.02) | 0.25 | 2.25 | 0.96 | 5.2 |
| `a60` 151601 | unpinned, 60 | 59.9; 53.6 / 54.7 / 52.0 | 6.4-6.8 | 3.64 | 1.06-1.22 (0.97-1.11) | 0 | 0 | 11.15 | 15.5 |
| `fq60` 153745 | `ff000`, 60 | 59.9; 53.5 / 53.9 / 53.6 | 7.2-7.3 | 3.88 | 1.06 (0.97) | 0 | 0 | 11.38 | 15.6 |

**What the runs say** [measured unless marked]
- **The split of part 1 holds on today's dev** (`a120` against R2: build 3.59 / 3.55, scene pass 1.85 / 1.83, map + model update
  1.65 / 1.62, poll 1.08 / 1.02, lifted self time 3.5 / 3.1 ms, thunks 0.34 / 0.39). The grass ring changed nothing on guest-83.
- **The builder's own work is the same per frame at 60 and at 120** (3.64 against 3.59 ms unpinned; 3.88 against 3.80 on `ff000`):
  no part of it is caused by the cap or by pacing. At 60 it then sleeps 11 ms waiting for main: on no 4-core mask is it a limit at 60.
- **It is memory-bound code** [measured as an effect, the mechanism is a guess]: the same build takes 2.5 ms on V-cache cores (`ff`),
  3.8 ms on the frequency cores (`ff000`) and 3.6 ms unpinned, although unpinned guest-83's ideal processor is a V-cache one
  (`sched: host threads ... main=12 guest-83=8 nvn-render=3`): main sits on processor 12, the other CCD, and under `affinity = soft`
  Windows may run guest-83 anywhere on 22 processors. With `sched.affinity=strict` (every guest thread pinned to its console
  core's processor, and the pick changes to processors 10,8,6,4,2,0: all V-cache, main on 10) recording drops from 7.4-7.6 to
  5.2-5.4 ms (`rec`) and `guest_other` from 5.2 to 4.3, but `sync` rises to 1.1-1.4 ms and the frame is no better. Not separated:
  whether unpinned loses to guest-83 running on frequency cores or to main's data sitting on the other CCD (a per-thread
  processor histogram would say; see Fix, probe B). For a real 4-core CPU this means the builder scales with cache, not only
  with clock: a 32 MB-L3 core already costs +50 % against the V-cache core at about the same frequency.
- **On the non-V-cache 4-core stand-in the render thread is the limit, not the builder**: `fq120` replay 7.6-7.7 ms, render thread
  93 % busy (83 % unpinned), 115.0 / 114.8 fps, while guest-83 still waits 2.25 ms in present and 0.96 ms for main. At 60 the
  same mask holds 59.9 with the 1% low of every other 60 fps run (53-54).
- **The 0.8-1.1 ms between two render jobs is main's time, not wake-up latency** (`ws120`, `kernel: waits in 10s`, window ending
  174.8 s): guest-83 blocks 7631 times per 10 s, 4404 of them on a condition variable for 1175 ms (**3.8 sleeps and 1.01 ms per
  frame**; mutex blocks 2.8 per frame, 0.04 ms), wake latency mean 7.1 us, max 87 us. It wakes several times per frame for small
  jobs main posts (pose blends `f_7100019e20`, 0.2-0.65 ms a frame on guest-83) before the render job arrives. So when guest-83
  comes back from present, main has not finished what precedes the next render job; main is the third party in the chain
  (render thread -> present back pressure -> builder -> main's post). On 2c/4t this wait was 2.55 ms (part 1).
- `n55` repeats 0047's `55` oddity: the sampler has 4581 of 5000 samples for guest-83 and almost none inside `f_710067a040`, while
  `nvn.gprof` (`guest_other` 3.5-3.7 - 0.94 asleep) says the work is there. The sampler loses samples on 4 processors without SMT,
  and not evenly; on that mask take `nvn.gprof`, not the profile. (`strict120` lost 18 % as well.)
- 1% low of two identical unpinned runs: 83.4 / 87.4 (`a120`) and 92.9 / 92.7 (`ws120`): differences under ~10 fps of 1% low
  between single unpinned runs are noise.

**Pacing notes for issue 0055** [measured unless marked]
- An uncapped run is not possible through `agent-run.ps1`: the 116/s ceiling is `[display] fps_limit = 116` in the install's
  `controls.ini`, which agent-run copies into the sandbox on every run, and `-Set` only reaches `nxrt.ini` keys. The cap-free
  measurement here is 60 fps (the render limiter and present back pressure never engage). A `-Controls display.fps_limit=0`
  switch for agent-run would give the uncapped one.
- The hitch line's `guestWait` is exactly guest-83's sleep for the next render job: 0.8 against 0.80 ms (`a120`), 1.0 against
  1.01-1.10 (`ws120`), 0.9 against 0.82 (`ff120`), 0.9 against 0.96 (`fq120`), 11.2 against 11.15 (`a60`). So 0055's signature
  "guestWait 0.3 -> 1.2-1.6 ms" reads as: **with the faster builder, guest-83 waits about 1 ms longer for main to post the render
  job**, i.e. the frame is then paced from main's side (its simulation, its job polling, its own limiter) and less by present
  back pressure. The time a faster builder frees does not show up as present wait.
- Three pacers act on one frame at 120: the game's limiter on main (`f_7100979680`, period 1/120 x 0.997 = 8.31 ms), present
  back pressure on guest-83 (`present_ahead` 1, `nvn_gpu.cpp:1378`), and the render thread's limiter at 116/s (8.62 ms). The first
  and the last have different periods and no common clock [read in code; that their beat causes the lows is a guess].
- The game's limiter spins: at 60 fps main is 87 % busy and **62 % of main's wall time is `f_7100979680` reading the system tick**
  (`f_7100978cd0` -> `nn::os::GetSystemTick` -> `kernel::system_tick`, QPC), never blocking. At 120 it is 3 % busy + 8 % in a
  wait. On a 4-core CPU at 60 fps that is 0.6 of a core burnt between frames (belongs with issue 0053).
- `strict120`: with guest threads pinned, `nvnSyncWait` goes from 0.2 to 1.1-1.4 ms per frame (0.3 -> 0.8 waits per frame) at
  the same fps: the builder reaches its sync point before the GPU is done more often when it is faster, the same direction as
  0047's `hcfff` (sync 1.0-1.5 ms).

### Ranked list for the builder's chain (2026-12-14)
Reference, unpinned at 120: guest-83 works 5.1-5.3 ms a frame (build 3.6, submit 1.2, sync 0.2, small jobs 0.2-0.6), waits 1.9-2.4
ms in present and 0.8-1.1 ms for main. "4-core": `ff` / `55` / `ff000` above, `f` from 0047.

| # | Candidate | Gain on guest-83 | 4-core | Risk | Effort | Guard test |
|---|---|---|---|---|---|---|
| 0 | Write-watch poll (0050, known, on its own branch) | 1.0-1.1 ms (0.75-1.0 pinned) | same on every mask | see 0050 | see 0050 | see 0050 |
| 1 | Main's part before the render job is posted (the 0.8-1.1 ms sleep): 0053's job-polling and the limiter spin are the known waste on main; what main does in exactly this gap is not known | up to 0.8-1.1 ms of the chain, 2.5 ms on 2c/4t | the only item that grows as cores shrink | unknown until probed | probe A first (0.5 day), then with 0053 | `guestWait` of the hitch line at 120 not above 0.3 ms with fps and 1% low not lower |
| 2 | Keep the builder (and main) on one cache domain: on two-CCD X3D CPUs only (0047 item 1); `sched.affinity=strict` and `host_cpus` alone both make the builder faster and the frame no better | build 3.6 -> 2.3-2.5 ms, `rec` 7.5 -> 5.2 | none on a single-CCD 4-core | blocked by 0055 (a faster builder lowers the 1% low) | after 0055; probe B (0.5 day) | `rec` in `nvn.gprof` under 5.5 ms unpinned, fps and 1% low not lower than `ff120` |
| 3 | `sched_apply` skips its four system calls when mask, ideal core and priority are unchanged (`RT/src/kernel/sched.cpp:363`, called from `thread_set_core_mask`, `kernel/thread.cpp:258`) | 0.05 ms (0.14 ms of core time over the five job threads) | same | low: a cached triple per thread, invalidated when `sched_info` changes | 1-2 hours | runtime unit test: a second identical call makes no host call; `sched.place_log` line unchanged |
| 4 | NVN thunk fast path (0014 item 3) | at most 0.1-0.2 of the 0.34-0.41 ms (19.5 k commands at ~20 ns; `dispatch_call` self 0.08) | same | medium (every NVN call) | days | not worth doing for the builder |
| 5 | Native replacement of lifted functions | none found: hottest function 1.6 % (0.14 ms); the map update (0.85 ms) is a recursive walk over 20+ functions with 0.14 ms in its hottest leaf | - | high | - | - |
| 6 | Splitting the build (scene pass 1.85 ms / map + model update 1.65 ms) over two threads | ~1.6 ms | needs a free core: none on 2c/4t | high: the game's own frame order | weeks | not proposed |

Verdict: beyond the poll there is no cheap millisecond inside guest-83. 77-80 % of its busy time is flat, memory-bound lifted game
code, the same per frame at 60 and 120, and the runtime's share of it (thunks, glue, memcpy, SVCs) is about 0.7 ms in total. The
builder is not the limit on any 4-core stand-in (the render thread is, on the frequency cores); where it looked like the limit
(2c/4t) it was waiting 2.5 ms for main. So the 4-core track's next gains are 0050 (the poll), 0053 (main) with probe A, and the
render thread (0049 / 0052); item 2 waits for 0055.

## Root cause
Not a defect: a survey. Result: the "6 ms builder" is 5.1-5.3 ms of work (build 3.6, write-watch poll 1.1, sync 0.2, small jobs)
plus 0.8-1.1 ms asleep waiting for main; the work beyond the poll is flat, memory-bound lifted code (Evidence, ranked list).

## Fix
Survey done (Evidence). Proposed follow-ups, none started; no code was changed here:
- Item 3 (small, safe): `sched_apply` without system calls when nothing changed. Could ride with 0053.
- **Probe A** (first step for `xc1de-feature`, with 0053 or 0055): debug key `[xc1de] builder_gap = <frames>` in
  `xc1de/src/features/framerate.cpp` (or a new `features/builder_probe.cpp`): entry/exit hooks on the render job `main+0x9c7e40`
  (guest-83) and on main's limiter `main+0x979680`, QPC stamps; every N frames one `NXLOG_I("xc1de.fps", ...)` line with mean and
  p99 of (a) render job end -> next render job start, (b) how much of (a) main spent inside the limiter, (c) render job start
  relative to the limiter's exit. It answers whether the 0.8-1.1 ms (and 0055's +1 ms) is the game's limiter, main's simulation or
  the job hand-over.
- **Probe B** (only if item 2 is taken up): debug key `[sched] place_hist = <seconds>` in `RT/src/kernel/host_place.cpp`: one
  `GetCurrentProcessorNumberEx` on the calling thread in the HLE path of `nvnCommandBufferBeginRecording` and
  `nvnQueuePresentTexture`, counted per processor and logged every N seconds: where guest-83 really runs under `affinity = soft`.
- Tooling: `agent-run.ps1 -Controls sec.key=value` (edits the sandbox `controls.ini` after the copy), so a run can lift
  `[display] fps_limit` for an uncapped measurement.

## Regression check
None: a survey.

## Diagnostics added
None: no code was changed. Scratch scripts only (folded-profile tree/splitter, a run wrapper with an overlap logger, the process-affinity
watcher of 0047), in the session scratchpad.
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-14 14:38: new
- 2026-12-14 (main session): filed (4-core track); best after 0050 lands so the poll is out of the profile.
- 2026-12-14 14:38: status new -> triaged
- 2026-12-14 15:04: status triaged -> in-progress; branch  -> feature/frame-builder-survey
- 2026-12-14 (xc1de-investigator): survey done from 0047's profiles and 8 new runs (unpinned 120 / 60, `ff`, `55`, `ff000` at 120 and 60,
  strict affinity, wait statistics). The builder is 5.1-5.3 ms of work + 0.8-1.1 ms asleep for main; no cheap item inside it beyond
  the poll (0050); ranked list and two probes proposed. No code changed.
- 2026-12-14 16:04: status in-progress -> resolved
- 2026-12-14 (main session): survey merged; resolved. Follow-ups: item 1 (main's gap) goes with 0053; item 2 after 0055; item 3 (sched_apply no-op calls) small; agent-run -Controls switch proposed.
