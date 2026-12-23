---
id: 0107
title: hitch summary: the 1% low is stamped before the frame limiter; add the presented cadence and the chains' headroom
type: bug
status: resolved
severity: S3
area: tooling
found_in: dev@eb9897d
branch: feature/hitch-cadence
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
Found by issue 0106 (Evidence 4). The `hitch:` summary line (`RT/src/diag/gauge.cpp:259`), and with it agent-run's `last_hitch` /
PASS line and every "1% low" quoted in the perf issues since 0028, measures the interval between the render thread's **arrivals
at present** (`diag_frame_tick()` at the entry of `present_on_render_thread`, `RT/src/gfx/nvn/nvn_present.cpp:137` ->
`diag/watchdog.cpp:469` -> `soak_note_frame`, `diag/gauge.cpp:395`), which is **before the frame limiter** (`nvn_present.cpp:152`).
The limiter then absorbs that jitter. In 0106's R3 (town, 120 fps, perf_rotate turns) the line said 1% low 100.2-100.5 fps while
the presented cadence (frame csv, limiter exit to limiter exit) had p99 8.64 ms, max 8.90 ms: 1% low **114.9 fps**; the frame
trace's after-limiter `frame` marks agree. Perf decisions at 120 fps are being made on render-thread replay jitter, not on what
the player gets. 0055's Fix already lists "stamping the hitch ring after the limiter" as not done; 0010 (consolidate perf outputs)
is related but broader.

## Repro
1. `agent-run.ps1 -Save film-0027 -Script tests\tt\perf_rotate.tt -Seconds 200 -UserIni -DebugMode -Set nvn.frame_csv=<path>`
   (DLL dev c2a45aa or later).
2. Compare the `hitch:` lines inside PERF_MEASURE..PERF_END with the 1% low of the csv's `start_ms` intervals over the same span
   (csv time 0 = the log line `frame csv ...: its time 0`).

## Expected / Actual
- Expected: the summary's 1% low describes presented frames (the cadence after the limiter), and says how much headroom the
  chains had.
- Actual: it describes the replay's finishing time; at a 116 cap with 2-5 ms of limiter wait it reads ~100 while presentation
  is ~115 (0106 R3).

## Evidence
0106 R3: `F:\Games\XB\work\sandbox\perf-round2\runs\20261218-155613` (`nxrt.log` hitch lines 160.8 / 170.8 s: 1% low 100.5 /
100.2), `F:\Games\XB\work\prof\r2-town-frames.csv` (2400 frames 148.7-169.4 s csv time: start intervals median 8.62, p99 8.64,
p99.9 8.83, max 8.90; present-call return intervals p99 8.72, max 9.72; limiter wait median 4.02, p1 2.47, min 1.50 ms),
`r2-town.trace` (after-limiter frame marks p99 8.64, max 8.91). [measured]

## Root cause
The ring stamp sits at the entry of the present path (`nvn_present.cpp:137`), before `lim->begin_frame_nohook()` (`:152`). [read in code]

## Fix
Done (proposal kept below). Second ring `g_pring` + limiter wait ring in `gauge.cpp`, stamped by `soak_note_presented(frame_wait)` right after `frame_start` in `nvn_present.cpp`. The 10 s summary now prints `arrival 1% low` (old figure, renamed) and a second line `presented: 1% low X fps, worst Y ms; headroom: limiter wait p1 A ms, min B`. agent-run prints it and writes `last_presented` to summary.json; TESTING.md says to quote the presented number. The present-wait p1 of nvn.gprof was not added. F10 counter (`overlay.cpp:2240`): its clock is `steady_clock` at overlay record time, which runs after the limiter and frame acquire, so it is not biased the way the arrival ring is (small jitter from acquire/transition only).
Proposed (for `xc1de-feature`; small, runtime only, MODIFICATIONS.md entry):
1. Keep the arrival ring (the freeze watchdog and the slow-frame lines use it), add a second ring stamped right after the
   limiter (where `frame_start` is taken, `nvn_present.cpp:158`; the frame trace's `frame` mark is the same moment).
2. The 10 s summary line gets `presented: 1% low X fps, worst Y ms` from that ring and `headroom: limiter wait p1 A ms, min B`
   (the limiter wait is already measured: `lim->last_wait_ns()`, `kHpRenderLimiter`), and, if cheap, the frame builder's present
   wait p1 (`nvn.gprof`'s `present`). Keep the old fields under their name (`arrival 1% low`) so old logs stay comparable.
3. `agent-run.ps1`'s summary (`last_hitch`) and `docs/TESTING.md` "Game-run budget and performance runs": say which number to
   quote (presented), and that the arrival number is the replay's jitter.
4. Check the F10 counter's clock (`gfx/overlay.cpp:2240`, `fps_stats`): if it is drawn before the limiter's effect it has the same
   bias; say in the issue which it is.
Out of bounds: no change to the limiter or pacing.

## Regression check
Unit test `soak.presented_cadence_ignores_arrival_jitter` (`RT/tests/test_soak.cpp`): before the fix it does not exist/compile (no presented ring); after: `nxrt_tests soak` 10 passed. Game: `F:\Games\XB\work\sandbox\hitch-cadence\runs\20261218-180808` (60 s, reference ini): arrival 1% low 107.9, presented 1% low 115.3, wait p1 6.56 ms. The csv comparison within 0.5 fps (0106 R3 command) was not rerun; verify it when the next perf_rotate film is taken.
Original plan:
A unit test over the gauge (`RT/tests`) feeding both rings (arrival times with jitter, limiter-regular presents) checks that the
presented 1% low follows the second ring. In game: rerun 0106's R3 command; the `presented` 1% low matches the frame csv's within
0.5 fps.

## Diagnostics added
None left: the `presented:` hitch line is a promoted always-on log line (documented in `gauge.h`, TESTING.md).
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1. Play 30 s at 120 fps, open `nxrt.log` in the work folder: each 10 s `hitch:` block has a `presented: 1% low` line that is higher than the `arrival 1% low` and near the cap.

## History
- 2026-12-18 16:02: new
- 2026-12-18 16:14: status new -> triaged
- 2026-12-18 17:48: status triaged -> in-progress; branch  -> feature/hitch-cadence
- 2026-12-18 18:09: status in-progress -> fix-ready
- 2026-12-23 10:43: status fix-ready -> verifying
- 2026-12-23: resolved by the main session (rule 7): a log line. The user's play log play-1797976225.log has it 3246 times; unit test `soak.presented_cadence_ignores_arrival_jitter` passes.
- 2026-12-23 12:25: status verifying -> resolved
