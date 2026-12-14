---
id: 0054
title: Frame builder (guest-83) on 4 cores: where its 6 ms go beyond the write-watch poll
type: chore
status: in-progress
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

## Root cause
Not a defect: a survey.

## Fix
xc1de-investigator, no code: profile guest-83 (sampler, no frame trace: it inflates dispatch_call, see 0047) unpinned and on the
4-core stand-in: lifted functions by self time, NVN thunk calls through `dispatch_call` / `host_import` (count and cost per frame),
runtime-side NVN API cost (command-list encode, pool flushes, submit), syscalls and waits. Rank candidates (gain ms, risk, effort,
guard test) as 0047 did, including a host_import fast path for the hottest thunks (0014 item 3) and native replacements where a
function is self-contained.

## Regression check
None: a survey.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-14 14:38: new
- 2026-12-14 (main session): filed (4-core track); best after 0050 lands so the poll is out of the profile.
- 2026-12-14 14:38: status new -> triaged
- 2026-12-14 15:04: status triaged -> in-progress; branch  -> feature/frame-builder-survey
