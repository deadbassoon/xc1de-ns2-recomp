---
id: 0053
title: main's job polling spins without waiting: yield when it finds nothing (0047 item 6, 4-core)
type: feature
status: verifying
severity: S3
area: fps
found_in: dev@55194a0
branch: feature/main-spin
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
0047 item 6: main's job loop `f_71009b5ee0` polls with no wait for ~20 % of main's wall time (~0.25-0.3 core), and
`play::busy_pump` (`gfx/play/play.cpp:82`) runs keyboard_service + SDL_GetTicks before every SVC of main (0.36 ms/frame). With free
cores there is no frame gain; on 4 cores that core time competes with the render thread and the frame builder.
Part of the 4-core track (user, 2026-12-14: focus on 4-core CPUs, which also helps 120 fps; Steam Deck later, the user has one). Measure on the 4-core stand-in (4 pinned cores, also the non-V-cache CCD) as well as unpinned; 0047 "Survey findings, leg 2" has the method and scratch scripts.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence
All runs: `tools\dev\agent-run.ps1 -DebugMode -Save film-0027 -Script tests\tt\perf_rotate.tt`, reference ini, install exe, sandbox
`F:\Games\XB\work\sandbox\main-spin\runs\<stamp>`; place checked (`mpfmap/ma0101` load, PERF marks); `settings` off default besides
the reference ini: `debug.enabled=1`, `xc1de.fps`, `sched.render_place=3`, `xc1de.main_probe=600` and the keys named per run.

### What main does (read in the lifted code, then measured with the probe)
- The frame function `main+0x9c7ec0` runs the update walk, then `main+0x9b4d80` (waits for jobs), `main+0x9b4950` (posts up to three
  jobs and waits for each), then the limiter. Every wait is `main+0x9b1ba0`: lock, test the job (`0x9b10e0`), run jobs itself
  (`0x9b5ee0`), signal every worker that has a job queued or running (its event, vtable +72), `nn::os::YieldThread`, repeat.
  The yield is `SwitchToThread`, which returns at once with free processors: a poll loop.
- None of `0x9b20a0`, `0x9b4400`, `0x9b5ee0`, `0x9c7e40` can be hooked without a re-lift (direct calls, no site). What can be
  wrapped without one: sdk exports (`fn_register` over the sdk's definition catches main's imports) and functions reached through
  a table (the limiter `0x979680`).
- **Baseline, unpinned 120** (run `20261214-220953`, probe only; 116.0 fps, 1% low 99.7): main's frame of 8.62 ms = 1.99 ms of
  its own work + **6.54 ms polling** (6.14 in the first wait of `0x9b4d80`, return address `0x9b4ddc`; 0.36 in the third wait of
  `0x9b4950`, `0x9b4ad8`) + 0.10 limiter spin: 7070 passes a frame, main 100 % busy. At the end of every render job main is in the
  `0x9b4ddc` wait: **main waits for the render job, 6 ms a frame**; it is never what the frame waits for at 120.
- **Probe A (0054): the 0.8-1.1 ms before the next render job** is 0.90 ms here (600 gaps, max 2.3): 0.45 ms main's own work
  (end of its frame, start of the next), **0.36 ms main waiting for the job it posts at `0x9b4950` (third wait)**, 0.06 ms the
  game's limiter spinning, ~0.03 the other waits. No hand-over latency in it. What the `0x9b4ad8` job is and which thread runs it
  was not followed up: it is the one piece of the gap that is not main's own code.
- The limiter loop reads the timer and calls the period virtual with no wait: 1170-1540 rounds a frame at 120 (0.1 ms); at 60
  it is the 62 % of main that 0054 saw. `host_vsync_period_ns2` made a `VirtualQuery` (`mem::is_mapped`) on every round: 3 % of
  main in 0047's profile; cached now (unconditional).

### Job wait + limiter wait (`xc1de.job_wait=1`, `xc1de.limiter_wait=1000`), DLL 5f4b19a
| run | variant | fps / 1% low (measured turns) | main busy | passes / frame | render gap | missed events / frame |
|---|---|---|---|---|---|---|
| `20261214-220953` | unpinned 120, off | 116.0 / 99.7 | 8.62 ms (100 %) | 7072 | 0.90 ms | - |
| `20261215-025409` | unpinned 120, on | 116.0 / 99.1 | 2.11 ms (24 %) | 34 | 1.02 ms | 0.002 |
| (60 fps, `ff`, `ff000`, `fff`: not measured, see History) | | | | | | |
- Unpinned 120: same fps and 1% low, main gives back 0.75 of a core. **The gap grows by 0.12 ms** (the third wait of `0x9b4950`
  0.36 -> 0.57 ms: main sleeps where it polled, and wakes later than a poll would see the job end). At the 116 cap it is hidden by
  the wait in present; where the builder chain is the limit it is +0.12 ms a frame. Not done: waiting only in the long wait
  (`0x9b4ddc`) and polling the short ones as before, which should keep the gap at 0.90 for 0.4 ms of polling a frame.
- Load time: `mpfmap/ma0101` loads at t=101.6 s (on) against 100.9 s (off) in a script of fixed sleeps: no difference seen.
- First try froze at frame 5 (runs `20261214-224535`, `20261214-225458`): with no SVC left in the loop the runtime's keep-alive
  pump (`play::busy_pump`, run before every SVC of main) never ran and the render thread's `SetWindowTitle` blocked for good.
  The wait is now followed by the game's own yield call.

### Guards (leg 3), DLL 29fe4bc (cd51b90 `job_wait = 2` + dev), `xc1de.job_wait=2 xc1de.limiter_wait=1000` = "on"
Same method (`perf_rotate.tt`, `-Save film-0027`, reference ini, `debug.enabled=1`, `xc1de.main_probe=600`, `sched.render_place=3`, `3000` on `ff000`;
process affinity set by a watcher right after start; hitch median 8.6 ms = not display capped). Measured turns only; busy = frame - asleep.
| mask / fps | run (off, on) | fps | 1% low | main busy | verdict |
|---|---|---|---|---|---|
| `ff` 120 | `20261215-074950`, `-075320` | 115.9 / 115.9 | 95.8 / 96.3 | 100 % / 32 % | same |
| `fff` 120 | `-082002`, `-083125` | 116.0 / 116.0 | 95.5 / 99.0 | 100 % / 25 % | same |
| unpinned 120, `render_place=3` | (on only) `-084207` | 116.0 | 99.5 | 31 % | same as the 0215-025409 off/on |
| unpinned 120, **`render_place=auto`** | (on only) `-084836` | 116.0 | 100.1 | 30 % | holds 116 |
| 60 fps unpinned | `-091034`, `-092434` | 55.8 / 55.8 | 55.0 / 53.3 | 100 % / 80 % | same (noise); the game's limiter does not spin at 60 here (0 rounds), main's 13.8 ms "other" is not it |
| **`ff000` (4 cores)** | `-080544`, `-095217` / `-094222`, `-095539` | 115.8, 115.2 / 114.0, 113.2 | 93.8, 88.0 / 81.4, 77.2 | 100 % / 40-43 % | **on is worse: -1.5 fps, -10 to -14 on the 1% low, in both pairs** |
(The first `ff000` on run `-081230` was display-capped at 60 Hz (main session's note) and is not used. `ff000` with `limiter_wait` alone `-100139`
ran while another agent-run started: not used.) missed events 0.0001 a frame in every on run; errors 0 everywhere.
- 0026 script (`event_theater_0026.tt`, on, 420 s): PASS, errors 0 (`-100130`). 0027 (`film_0027.tt`, on, 440 s): PASS, errors 0 (`-094540`).
- Load time: `ma0101` first appears at t=101.5 (on, 4 runs) against 104.6 / 100.9 (off): no difference.
- **Result: the job wait frees 0.7 of a core but on the 4-core stand-in it costs frame time (the render job's hand-over after a sleep is later than a poll
  sees it). So it cannot be default-on for the 4-core track; it stays opt-in. No gain for fps anywhere, a CPU-time gain on 6+ cores only.**

### After unlock fix (review leg 2), DLL = branch at 51eadf8 on dev incl. 0058, "on" = `job_wait=2 limiter_wait=1000`
Same method as Guards (`perf_rotate.tt`, `-Save film-0027`, `-DebugMode`, reference ini, `xc1de.fps=120 debug.enabled=1 xc1de.main_probe=600`, `sched.host_cpus=<mask>`,
`sched.render_place=3` / `3000` on `ff000`, affinity set by a watcher right after start). Two measured turns (the two 10 s windows between PERF_MEASURE and PERF_END), hitch median 8.6-8.7 ms in all (not display capped); errors 0. The offs are redone (0058 changed the baseline).
| mask | variant | run | fps (2 windows) | 1% low (2 windows) | main busy | missed events / frame |
|---|---|---|---|---|---|---|
| `ff` | off | `20261215-111622` | 116.0, 116.0 | 94.6, 94.0 | 8.62 ms (100 %) | - |
| `ff` | on | `20261215-112215` | 115.9, 116.0 | 84.8, 97.0 | 2.45-2.68 ms (28-31 %) | 0.000-0.005 |
| `ff000` pair A | off | `20261215-112521` | 114.8, 115.7 | 84.7, 88.5 | 8.65 ms (100 %) | - |
| `ff000` pair A | on | `20261215-112849` | 115.7, 115.9 | 92.4, 91.5 | 3.05-3.07 ms (35-36 %) | 0.003-0.012 |
| `ff000` pair B | off | `20261215-113218` | 114.1, 114.4 | 84.0, 84.9 | 8.66-8.79 ms (100 %) | - |
| `ff000` pair B | on | `20261215-113546` | 115.6, 115.6 | 89.3, 89.7 | 3.24-3.31 ms (38 %) | 0.002-0.012 |
- The busy saving holds (about 62-70 % of main's frame is asleep) and `ff000` is no longer worse: on is +0.8 to +1.5 fps and +3 to +7 on the 1% low against off in both pairs (the reverse of Guards, where it was -1.5 / -10 to -14). The offs on `ff000` are lower than in Guards (114.1-115.7 against 115.2-115.8, 1% low 84-88.5 against 88-94), which is the 0058/dev baseline; `ff` on has one 84.8 window (other window 97.0), within the off's spread. Missed events are 0.002-0.012 a frame (Guards: 0.0001). Not yet a decision to make the keys default-on: two pairs on one stand-in.
## Root cause
Not a defect: the game's job waits poll (`main+0x9b1ba0`, a yield per pass that does not block on PC) and its limiter spins
(`main+0x979680`). At 120 fps main polls 6.5 of 8.6 ms, 6.1 of them waiting for the render job.

## Fix
`xc1de/src/features/main_spin.cpp` (new), called from `boot.cpp`; `framerate.cpp` calls `limiter_poll` from the period hook. All off by default.
- `[xc1de] job_wait = 1`: wrappers on the sdk's `nn::os::YieldThread` and `nn::os::UnlockMutex`. An unlock whose return address
  is in the job system (`main+0x9b1000..0x9b6200`) is an event. A yield from one of the three sites of `0x9b1ba0` waits
  (`WaitOnAddress` on the event counter, 1 ms at most) after two passes without an event of another thread and without a job run
  by the thread itself (the worker's end-of-job stamp at +464), then makes the game's yield call. A timeout followed by work or by
  the end of the wait counts as a missed event: the thread polls for 256 passes, doubling while it repeats.
- `[xc1de] limiter_wait = <us>`: inside the limiter loop the thread sleeps until `<us>` before the deadline (elapsed time from the
  loop's v8); the game's compare still ends the loop.
- `host_vsync_period_ns2`: the `is_mapped` query once instead of per call.
- `busy_pump` (0.36 ms a frame in 0047) was left alone: it runs per SVC of main, and with the job wait main makes ~35 yields a
  frame instead of ~7000.
- Not default-on: measured, it costs frame time on the 4-core stand-in (Evidence, leg 3).

## Regression check
`[xc1de] main_probe = 600` (debug) on `tests/tt/perf_rotate.tt`: the `xc1de.spin` line's passes per frame and "asleep".
Off (run `20261214-220953`): 7072 passes, asleep 0.00 ms. On (run `20261215-025409`): 34 passes, asleep 6.51 ms, fps 116.0 / 99.1
against 116.0 / 99.7, 0.002 missed events a frame. Leg 3 (job_wait=2): off 100 % busy, on 25-32 % (`ff`, `fff`), same fps; guards in Evidence.

## Diagnostics added
- `[xc1de] main_probe = <frames>` (debug key, in `kDebugKeys`, documented in `config/key-docs.tsv`): `xc1de.spin` lines with main's
  frame split (job waits per caller, limiter, rest), sleeps, missed events, and the render gap with what main did in it.
  Proposed to stay (promoted): it is the guard for these keys and 0054's probe A.
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1. Nothing changes by default. To try: `nxrt.ini` `[xc1de] job_wait = 2` and `limiter_wait = 1000`, load a save, play a few minutes
   at 120 fps (`limiter_wait` needs `fps` above 60; it does nothing and logs that at 60): frame rate as before, no freeze on boot or loading, and Task Manager shows the game using about one
   core less.

## History
- 2026-12-14 14:38: new
- 2026-12-14 (main session): filed (4-core track).
- 2026-12-14 14:38: status new -> triaged
- 2026-12-14 21:54: status triaged -> in-progress; branch  -> feature/main-spin
- 2026-12-15 (xc1de-feature): probe + job wait + limiter wait implemented behind keys, all default off (commits ae1e441..HEAD on
  feature/main-spin; DLL 5f4b19a). Measured: unpinned 120 only (Evidence). **Not fix-ready**: the game slot was held by other runs
  (one sandbox game ran 20+ min), so these are still open, one run each with `sched.render_place=3` (`3000` on `ff000`, where
  processors 0-1 are outside the process mask) and `xc1de.main_probe=600`:
  1. unpinned 60 fps, on and off (`-Seconds 260`): the limiter wait has **never been measured** (only smoke-run at 120, where the
     limiter hardly spins); check "limiter spin" / "asleep: limiter" and that 60 fps holds 59.9 with the same 1% low.
  2. process pinned to `ff`, `ff000`, `fff` (`sched.host_cpus=<mask>` + process affinity set after start), on and off: fps and
     1% low not lower, `missed` near 0.
  3. Decide the gap cost (+0.12 ms): try waiting only when the caller of `0x9b1ba0` is `0x9b4ddc` (`[x29+8]` at the yield, as
     the probe's `caller_slot` reads it) and compare the "render gap" line with 0.90 ms.
  4. `tests/tt/event_theater_0026.tt` and `film_0027.tt` with the keys on; a load-time check on a real load.
  A run of item 1 "on" (`w60`) was queued when this agent stopped and may have landed in the sandbox's `runs\` after
  `20261215-030202`; check its `summary.json` settings before using it. Scratch helpers (not committed, may be gone):
  `...\scratchpad\run.ps1` (agent-run + affinity watcher) and `...\scratchpad\ms\ana.py` (reads marks, hitch windows and
  `xc1de.spin` lines of a run folder).
  Also seen, not fixed here: the render thread's `SetWindowTitle` (overlay title note) blocks until main pumps window messages,
  which only happens on main's SVCs and at the frame boundary.
- 2026-12-15 (xc1de-feature, leg 3): guards run (Evidence "Guards (leg 3)"). Fine at `ff`, `fff`, unpinned 120 (also `render_place=auto`), 60 fps, 0026/0027, load time.
  **On `ff000` (4 cores) the job wait lowers fps 1.5 and the 1% low 10-14 in two pairs of runs**: the keys stay off by default and the issue ends as an
  opt-in CPU-time saver; a 4-core fps gain is not there. Not tried: keeping the polling for the first ~100 us before sleeping (a spin-then-sleep),
  which might remove the hand-over latency; a new issue if wanted.
- 2026-12-15 10:17: status in-progress -> fix-ready
- 2026-12-15 (main session): review round 1 (medium), four important findings; not merged. Next leg fixes them (Sonnet; the findings
  are the brief), then review round 2:
  1. main_spin.cpp:263 wrap_unlock counts every UnlockMutex returning into main+0x9b1000..0x9b6200 as an event, including the job
     mutex each polling pass of main+0x9b1ba0 takes to test its job: a second polling thread wakes main after every pass (quiet reset,
     saving lost). Count only unlocks after a post / take / job end (their lr), not the wait loop's own test.
  2. framerate.cpp:89 limiter_poll reads elapsed time from v8 at both limiter call sites; v8 is documented only before the call at
     main+0x97972c. Verify v8 at the 0x9797b0 site in the lifted code, or poll only for lr 0x97972c (else up to ~33 ms oversleep).
  3. main_spin.cpp:294 mode 2 / caller_slot read [x29+8] as the return into 0x9b1ba0's caller for all three yield sites (0x9b1cd4,
     0x9b1d48, 0x9b1fac) on every thread: check all three lie in 0x9b1ba0 with x29 as its frame record, or decide by lr alone.
  4. main_spin.cpp:370 at fps <= 60 limiter_wait does nothing: limiter_poll is reached only via host_vsync_period_ns2, which
     arm_frame_rate_ns2 registers only for fps > 60. Register the period hook from main_spin when limiter_wait/main_probe is on and the
     frame-rate feature is not armed, or log + document that it needs fps > 60 (key docs and Verify steps say 60 today).
  Also file as NEW: spin-then-sleep (poll ~100 us before sleeping) for the ff000 / 4-core hand-over loss (Guards leg 3).
- 2026-12-15 10:21: status fix-ready -> in-progress
- 2026-12-15 (xc1de-feature, review-fix leg), per finding:
  1. wrap_unlock: unlocks whose return address is in the wait's own test (main+0x9b10e0..0x9b1340) or loop body (main+0x9b1ba0..0x9b2090;
     the lift shows b1ba0 calls only b10e0, b5ee0 and mutex lock/unlock) no longer count as events (`own_test_unlock`). The posting, taking
     and job-end unlocks (b5ee0's queue walk and the rest of main+0x9b1000..0x9b6200) still do.
  2. v8 checked in the lift of main+0x979680: both period call sites (0x97972c, 0x9797b0) are reached only after the timer call at 0x979774 sets
     v8 (the loop's first entry goes through the same timer call), so v8 is the elapsed time at both; if the timer is absent v8 is never
     updated and the existing 0..0.25 s guard plus the game's own loop apply. Comment in main_spin.cpp; no code change.
  3. All three yield sites (0x9b1cd4, 0x9b1d48, 0x9b1fac) lie in main+0x9b1ba0, whose prologue sets x29 = sp + 16 (saved x29/x30 there) and does
     not touch it until the epilogue; the yield is a host import thunk (f_71009d1850), so [x29 + 8] is the caller's return address for all three.
     Documented in the code; no change.
  4. Chose the document-the-limit option: the period hook is registered only for fps > 60 (`arm_frame_rate_ns2`), so `limiter_wait` logs a
     warning at `[xc1de] fps` <= 60; key docs (`config/key-docs.tsv`, regenerated `keys.tsv`) and Verify steps say it needs fps above 60.
  Tier 0-2: build ok, `check.ps1` ok, agent-run PASS x3 (`xc1de.fps=120` default keys: `20261215-105057`; `job_wait=2 limiter_wait=1000`:
  `20261215-105204`; `job_wait=1 limiter_wait=1000`: `20261215-105325`; errors 0, 116.0 fps, 1% low 110.0-110.5 in all). Unit tests: the
  three ctest targets (xc1de_fx_arena_rules, grass_draw_rules, pad_select) are not built by the default target, not touched by this branch. Spin-then-sleep filed as 0065.
- 2026-12-15: status in-progress -> fix-ready
- 2026-12-15 10:55: status in-progress -> fix-ready
- 2026-12-15 (xc1de-feature, re-measure after the unlock fix): six runs (Evidence "After unlock fix"). Verdict: the busy saving holds (main busy 100 % -> 28-38 %), and `ff000` is no longer worse, it is better with the keys on (+0.8..1.5 fps, +3..7 on the 1% low, two pairs); `ff` unchanged within noise. Status stays fix-ready; default-on is the main session's call (0065 may still help the hand-over).
- 2026-12-15 11:47: status fix-ready -> verifying
- 2026-12-17: Issue review: one user trial of [xc1de] job_wait / limiter_wait (OBS closed) decides this and 0065 (spin-then-sleep, likely wontfix if it holds). Part of the default-flip set (also 0050, 0075, 0079 ZIG_LEAN, 0081/0083 replay_backend, rec_async_end).
