---
id: 0077
title: Main's gap: what the job main waits for at 0x9b4950 is (0.36 ms of the builder chain a frame), and whether it can start earlier
type: feature
status: resolved
severity: S3
area: fps
found_in: dev@75edcb6
branch: feature/main-gap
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
Gate G0 of the MT replay plan (0051, `docs/plans/mt-replay.md` "Gate G0 result") shows that in normal unpinned play the frame
builder (guest-83) leads the render thread by +1.6 to +2.8 ms a frame: the builder chain bounds the frame. 0054 found no cheap
millisecond inside guest-83's own work (flat lifted code) but 0.8-1.1 ms of it asleep waiting for main to post the next render job.
0053's probe A (`[xc1de] main_probe`, `xc1de/src/features/main_spin.cpp`) split that gap (0053 Evidence, "Probe A"): 0.45 ms main's
own work, **0.36 ms main waiting for the job it posts at `0x9b4950` (third wait; the job at `0x9b4ad8`)**, 0.06 ms limiter, 0.03 other.
"What the `0x9b4ad8` job is and which thread runs it was not followed up".
Investigate (RE, xc1de-investigator): what that job does (read the lift / ARM code; docs/re first: `docs/re/` frame/jobs pages,
`xc1de/re/symbols.tsv`), which thread runs it and how long, what main does before/after it, and whether its result is needed before
the render job is posted (data dependency) or only ordered by the game's frame structure. Also map main's 0.45 ms own work in the
gap to functions (sampler `prof.sample_hz=500`, named frames). Propose a concrete change only if one is safe: post the job earlier,
let the render job start before it ends, or a host fast path; with expected chain gain and the guard. Record what is learned in a
`docs/re/` page (frame builder / job waits, the 0069 leg 2 page) and symbols.tsv.
Measure with `tests/tt/perf_rotate.tt` (`-Save film-0027`), `xc1de.fps=120`, `debug.enabled=1`, `xc1de.main_probe=600`, unpinned.
## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence
What was looked at: the lift of `0x9c7ec0`, `0x9b4950`, `0x9b4fc0`, `0x9b3be0..0x9b4860`, `0x9b1340`, `0x9b31a0`, `0x979680`
(`F:\Games\XB\build\lift\main\c_0025/26/27.cpp`); job function pointers and vtables read from the relocated image (`exefs\main`,
scratch reader, nothing committed); the sampler of run `pose-blend\runs\20261216-001146` (DLL 75edcb6 = found_in, unpinned,
`perf_rotate.tt`, windows t150+t160 = the measured turns, 2237 frames; settings off default: `xc1de.fps=120 (-Set)`,
`prof.sample_hz=500 (-Set)`, `prof.sample_window_s=10 (-Set)`, `debug.enabled=1 (agent-run)`; reused, not rerun) and its `ff000`
twin `20261216-002812`; 0053's probe runs (`main-spin\runs\20261214-220953`, DLL 5f4b19a); one probe run of 75edcb6 (below).
**Probe run of 75edcb6** (`F:\Games\XB\work\sandbox\main-gap\runs\20261216-013006`, PASS; `-Build` = the main checkout's
`build\rt` = dev 75edcb6 clean, the installed DLL; `perf_rotate.tt`, `-Save film-0027`, reference ini; settings off default:
`xc1de.fps=120 (-Set)`, `xc1de.main_probe=600 (-Set)`, `debug.enabled=1 (agent-run)`; place checked: `mpfmap/ma0101` loaded at
t=101 s, PERF_MEASURE 153.7 - PERF_END 174.8 s; measured turns 113.1-113.6 fps, 1% low 61-67) [measured]:
| | 0053 baseline (5f4b19a) | now (75edcb6) |
|---|---|---|
| main's frame | 8.62 ms | 8.75-8.86 |
| render-job wait `0x9b4ddc` | 6.23 | 5.48-5.69 |
| **pass C wait `0x9b4ad8`** | 0.36 | **0.76-0.78** (840-860 polls) |
| limiter spin / limiter sync job `0x9b33d4` | 0.06 / 0.00 | 0.16-0.34 / 0.15-0.31 |
| **render gap** (end of one render job to the next) | 0.90 | **1.40-1.56** (max 3.6) |
| in the gap: main other / pass C / limiter spin | 0.45 / 0.36 / 0.06 | 0.44-0.45 / 0.75-0.77 / 0.16-0.34 |
- The pass-C wait doubled between the two DLLs and is now half the gap; main's own work in the gap is unchanged (0.45). The render
  job got shorter (6.2 -> 5.5 ms of main's wait), so the gap is a larger share of the builder chain: ~1.5 of ~8.8 ms.
  Why pass C got slower between 5f4b19a and 75edcb6 was not followed up (same scene; the workers' placement / sched changes of
  0074 and the write-watch work are the candidates) [guess].
- The limiter's sync-job wait (`0x9b33d4`, 0.15-0.31 ms) counts as **outside** the gap: guest-83 wakes for the limiter's job and goes
  on into the next render job without sleeping, so the probe's gap starts later than the real hand-over [guess, from the probe's
  rule "a stretch of > 2.5 ms between two sleeps"]. The real chain gap is then ~1.7-1.8 ms.
Full RE write-up: `docs/re/frame-jobs.md`; names in `xc1de/re/symbols.tsv`.

**What the job is** [read]
- `0x9b4ad8` is the return address of the third `job::WaitJobDone` in `frame::RunWorkerPasses` `0x9b4950`: the wait for job
  `[G+0x2484]` (G = `[main+0xbfb4a8]`), whose entries run `0x9b4400` = **worker update pass C**. `0x9b4950` posts and waits for three
  passes in turn: A `0x9b42a0` (wait `0x9b4a38`), B `0x9b4320` (`0x9b4abc`), C `0x9b4400` (`0x9b4ad8`).
- Each pass has **one entry per worker, pinned** (`job::AddEntry` x5 = worker i+1, x3 = i): entry i walks worker i's own update list
  (`G+456 + i*64`). Pass A calls vtable +16 of each object; B calls vtable +24 while vtable +48 returns 0 and remembers where it
  stopped; C resumes there and calls vtable +24 while vtable +48 returns 1. Main waits until the **slowest worker's list** is done.
- The objects in pass C (vtables read from the image, share of pass-C CPU from the sampler) [measured]: animation `0xb82628`
  (vt+24 = `0x19b80` -> the pose blend `0x19e20`, **63 %**), a renderer-side model class `0xbba278` (`0x67ea20` -> `0x6d53a0`, 13 %),
  an fx class `0xbb96c8` (`0x654a80`, 5 %), `0xbbce08` (`0x7b4490`, 4 %), `0xbbb4d0` (`0x711b10`, 1 %), others <1 %.

**Which thread, how long** [measured, sampler busy time per frame, 75edcb6 unpinned 120]
- Pass C on every worker: guest-84 0.67 ms, guest-86 0.60, guest-82 0.36, guest-85 0.27, main 0.24, guest-83 (the builder) 0.19;
  total 2.33 ms a frame (pass A 0.15, B 0.03). The pose blend inside it: guest-84 0.51, guest-86 0.43, guest-82 0.19, guest-85 0.16,
  main 0.12, guest-83 0.06. The lists are unbalanced: slowest 0.67 vs mean 0.39. Same shape on `ff000` (guest-84 / 86 / 82 carry it).
- Main's wait (0.36 ms in 0053, 0.76 now) is the slowest list (~0.6-0.7 ms in the sampler run, which perturbs) minus main's own list, which main walks first (0.24, counted as
  "other" by the probe because it precedes the first yield) [measured + read in main_spin.cpp's phase attribution].

**What main does before and after it** [read]
- The game runs with `frame::ParallelRender` on (`0x9c77b0(1)` at boot from `0x5a00`). Main's frame: app walks -> post render job
  (`0x9c7f44`) -> frame jobs, app walk `0x9c7b80` (0.85 ms, overlaps the render job) -> wait for the render job (`0x9b4ddc`) ->
  `0x9c7c40` -> `timing::FrameTick` `0x9b4fc0` = **passes A/B/C (at `0x9b50c4`)** -> limiter (`0x972b50` -> `0x979680`) -> dt
  -> next frame's app walks -> post the next render job. So passes A/B/C and the limiter sit between the end of one render job and
  the start of the next: the gap, as probe A measured.
- Without ParallelRender (not used) the game runs `0x9b4950` from `0x9b4cd0` and posts the render job after it (`0x9c7f60`): in both
  modes the passes never overlap a render job. The designers moved them, not overlapped them, when they added the parallel mode.

**Main's own work in the gap, by function** [measured, sampler, main busy samples per frame]
- `FrameTick` 1.23 ms = passes 0.70 (main's own pass-C list 0.24, pass A 0.03, polling the rest 0.44) + limiter call 0.52 (the
  limiter's sync job wait 0.31, see below; the timer reads of its spin `0x978cd0` 0.15; rest 0.06); `0x9c7c40` 0.02; the next
  frame's app walks `0x9c7ce0` / `0x9c7a80` and frame begin together ~0.01. Not in the gap: `0x9c7b80` 0.85, the render-job wait.
- Found on the way: the limiter `0x979680` first runs `0x9797c0` **on the render worker** (guest-83) through
  `job::RunOnWorkerAndWait` and waits for it (return address `0x9b33d4`); `0x9797c0` ends in `nvnSyncWait` (a GPU fence wait).
  It is on the chain too; in 0053's probe runs it was 0.00-0.01 ms, in the sampler run above main polled 0.31 ms in it.

## Root cause
Not a bug: the 0.36 ms (0053; **0.76 ms on 75edcb6**, half of today's 1.5 ms gap) is main waiting for **worker update pass C** (`0x9b4400`, job `[G+0x2484]`): every worker walks its own list
of animation / renderer / fx objects, and the pass ends when the slowest list ends (guest-84, ~0.6-0.7 ms, of which 0.5 ms is the
pose blend `0x19e20`). It runs after the render job of frame N and before the render job of frame N+1 is posted (`0x9b4fc0` ->
`0x9b4950`), so it is on the builder chain.

Can it start earlier? **No, not safely** [read + guess, with reasons]:
- Overlapping it with the render job (post it while guest-83 renders): pass C updates the objects the render job reads (pose
  evaluation of the skeletons the frame draws, a renderer-side model class `0xbba278` and fx objects), with no second buffer in
  sight; the game itself keeps the passes out of the render job's window in both of its modes. A data race on bone matrices would
  show as torn or jittering skinned models. [guess, strong]
- Letting the next render job start before pass C ends: same hazard, from the other side.
- Deferring the wait to just before the next post (letting main run the next frame's app walks meanwhile): those walks are ~0.01 ms,
  so there is nothing to overlap; no gain.

What can shorten it is making the slowest list shorter:
1. **Native pose blend (issue 0075)**: the blend is 63 % of pass C and 0.51 of guest-84's 0.67 ms. At the 5-7x of a SIMD version
   the slowest list drops to ~0.25-0.3 ms: **~0.3-0.4 ms off the builder chain a frame** (more if the 0.76 ms wait scales with the blend) (where the builder bounds the frame: 0051 G0),
   plus the same on the other workers' CPU. This is the concrete lever; it makes 0075 a chain item, not only a 4-core item.
2. Balancing the lists (2.33 ms over 6 threads = 0.39 ideal vs 0.67): up to ~0.25 ms more, but how an object lands on a worker's list
   was not found (no writer of `G+456 + i*64` lists by grep; registration goes through a helper). Moving objects between lists from the
   host is unsafe until it is known why they are where they are (worker-local state, order by pass number).

## Fix
None in this issue (investigation). Proposals, in order:
1. Raise 0075 (native pose blend) as the fix for this gap: expected chain gain ~0.3-0.4 ms a frame at 120 fps unpinned. Regression/benefit check: the
   run above repeated with the native blend on: `wait@9b4ad8` (0.76 ms now) and the render gap (1.40-1.56 ms now) must drop.
2. Probe B, first step for `xc1de-feature` if the balance question is pursued: debug key `[xc1de] pass_probe = <frames>` in
   `xc1de/src/features/main_spin.cpp`: wrap the three pass functions `0x9b42a0` / `0x9b4320` / `0x9b4400` with `fn_register` (they
   are reached only through the job entry's function pointer, called indirectly by `0x9b5ee0`, so no re-lift). Per call: worker
   index (x0), thread, start relative to the first entry of the same pass to start (the post itself is a direct call and has no
   hook), duration, and the count of objects per vtable in that worker's list
   (walk `[G+456 + i*64]`, node `+0` next, `+16` object, vtable `[obj]`). One `xc1de.spin` line every N frames: per worker mean / max
   duration, start latency, objects per vtable. Answers: how unbalanced the lists are, which classes make guest-84's list heavy,
   and how much of the wait is wake latency.

## Leg 2 result: probe B (a9c8178; `[xc1de] pass_probe`, `main_spin.cpp`)
Runs (PASS, `perf_rotate.tt`, `-Save film-0027`, reference ini, `ma0101` loaded, PERF_MEASURE 153.4-174.8 s; settings off default:
`xc1de.fps=120`, `xc1de.pass_probe=600`, `xc1de.main_probe=600`, `debug.enabled=1`; native_blend as named):
`F:\Games\XB\work\sandbox\main-gap\runs\20261216-042335` (native_blend=0, 111 fps, 1% low 59.7) and `...\20261216-041718` (native_blend=1, 113 fps, 1% low 48.4 with one 37 ms worst frame).
Full table and the registration rule: `docs/re/frame-jobs.md` "How objects get onto a worker's list".
| pass C, ms per frame | w0 (main) | w1 | w2 | w3 | w4 | w5 | slowest/mean |
|---|---|---|---|---|---|---|---|
| native_blend=0 | 0.255 | 0.439 | 0.216 | 0.854 | 0.597 | 0.266 | 1.95 |
| native_blend=1 | 0.245 | 0.254 | 0.177 | 0.314 | 0.235 | 0.252 | 1.27 |
- Start latency after the first entry of a pass: 0.00-0.01 ms mean (max 0.03-0.08): wake latency is not part of the wait.
- Objects per list: ~300 `0xbbce08`, ~90 `0xbaf010` and 20-40 of several others on every list (equal counts); the cost spread follows the
  `0xb82628` (pose blend) objects: 37 on w3 (0.854 ms), 0 on w0. w3's list also lasts the longest with the native blend (0.314) but only 1.27x.
- Registration (`0x9b3820`, read): an object goes to the worker with the fewest objects by count, sorted by pass number; never rebalanced.
- Main's `wait@9b4ad8`: **0.61 ms (native_blend=0) -> 0.08 ms (native_blend=1)**; render gap mean 1.43 -> 0.94-1.08 ms. Remaining gap with
  the native blend: limiter spin 0.44-0.60, main's own work 0.38, limiter job wait `0x9b33d4` 0.2-0.28.
- **Balancing proposal** (not implemented): wrap `0x9b3820` and, during the call, add a cost bias to each slot's count `[G+448+i*64+52]`
  (e.g. +8 per `0xb82628`/`0xb82698` object already on the list), restore after, so the scan picks by cost; the guard is that the
  count is only read by this function and the free-pool scan (`[slot+48]` is the pool size, not this count; check `0x9b3a80` first).
  Expected chain gain: native_blend=0: slowest 0.85 -> ~0.45 ms, ~0.3-0.4 ms off the wait; **native_blend=1: at most ~0.07 ms (slowest 0.314
  vs mean 0.247), the wait is already 0.08 ms. Not worth doing once the native blend is on.** Recommendation: do not balance; the remaining
  gap is the limiter (spin + job wait ~0.7 ms), which is a different question.
- Open decision for the user: none needed; whether to default `xc1de.native_blend` on is 0075's.

## Regression check
None (investigation; probe B is a diagnostic). For the fix that follows (0075): the `xc1de.main_probe=600` run above against the same run with the
native blend: `wait@9b4ad8` and the render gap.

## Diagnostics added
`[xc1de] pass_probe = <frames>` (debug key, `main_spin.cpp`, registered in keys.tsv / key-docs.tsv / kDebugKeys): kept as a promoted diagnostic (like `main_probe`); hooks the three pass functions with `fn_register`, logs one `xc1de.spin: pass A/B/C` line per N frames.

## Verify steps
1. Nothing to verify in game (investigation + debug key).

## History
- 2026-12-16 01:03: new
- 2026-12-16 01:03: status new -> triaged
- 2026-12-16 01:04: status triaged -> in-progress; branch  -> feature/main-gap
- 2026-12-16 01:55: investigated (xc1de-investigator): the 0x9b4ad8 wait is worker update pass C (0x9b4400: animation, renderer, fx objects on pinned per-worker lists), 0.76 ms on 75edcb6; no safe reorder; lever = 0075 native pose blend (63 % of pass C); RE in docs/re/frame-jobs.md + symbols.tsv
- 2026-12-16 01:55: status in-progress -> triaged
- 2026-12-16 04:14: status triaged -> in-progress
- 2026-12-16 04:40: leg 2 done: probe B written (a9c8178), two runs (blend 0/1), registration rule read (0x9b3820), balancing not worth it with the native blend
- 2026-12-16 04:30: status in-progress -> fix-ready
- 2026-12-17 15:07: status fix-ready -> verifying
- 2026-12-23: resolved by the main session (rule 7): the question is answered (docs/re/frame-jobs.md); balancing is not worth it with the native blend.
- 2026-12-23 12:31: status verifying -> resolved
