---
id: 0045
title: DLSS dump PNG encode on the render thread trips the watchdog at 4K
type: bug
status: verifying
severity: S4
area: tooling
found_in: dev@ec43153
branch: feature/dump-encode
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
Found by issue 0024's investigation (run F:\Games\XB\work\sandbox\far-birds\runs\20261214-013134, FAIL): a 4K
DLSS dump pair (`[dlss] dump_max`, -DebugMode) encodes its PNGs on the render thread for more than 10 s, so the watchdog
reports a freeze and agent-run fails the run. Workaround today: `-Set diag.watchdog_seconds=60` on dumping runs.
Next: fix (small): hand the encode to a worker thread (as screenshots do; see issue 0034's wait_screenshot_writes), or
pause the watchdog while a dump encodes. Find the dump writer with `rg -n dump_max third_party/fefw-recomp/runtime/src`.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->
`maybe_dump` (api_dlss_replay.cpp) ran in `f.defer` on the render thread: a pass over 8M pixels per image plus three `save_png_rgba` encodes (4K) took ~7 s here and >10 s on the far-birds run, so the watchdog saw no frame tick.

## Fix
The deferred callback only copies the readbacks and frees the buffers; the .bin/.txt writes, luma mean and PNG encodes run on ONE long-lived worker (`dlss-dump` thread, api_dlss_replay.cpp `dump_worker`). File names and `dump_max` unchanged. MODIFICATIONS.md has the row. After the third review:
1. Slots count frames and a pair reserves both when its first frame is taken (`dump_reserve_pair`, 2 slots = one pair in flight), else the whole pair is dropped (logged once per busy spell, not counted toward dump_max). Every early return of a second frame gives its slot back; a network freed with a pending second frame gives it back in `~NetGpu`.
2. A job counts in `g_png_writes` (`png_job_begin`) only when the deferred callback queues it; a callback that never runs holds nothing.
3. The worker catches every exception around the pop and `write_dump`, logs NXLOG_E and still releases the slot and `png_job_end`; the callback catches a failed ~150 MB copy, drops the frame and releases its slot.
4. `nxrt::shutdown` stops samplers, hitch, watchdog and starvation guard under `g_lock`, then waits for the writers without `g_lock` (a `g_stopping` flag keeps a second call out), then memguard/log flush. tt `end_run` skips the wait on a freeze verdict and sets `diag_set_exiting` before waiting when writes are pending (a scripted pass on the render thread stops the frames). The wait bound is 60 s, not 15: a measured 4K pair takes 14 s on the title screen (run 20261214-022240: 80.3 s taken, 94.4 s written) and more than 20 s in a busy field (far-birds).
Also: the `_final` readback is invalidated before it is read, and a failed buffer allocation frees `bf` too.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->
`tests/tt/dump_encode_0045.tt` (`agent-run.ps1 -DebugMode -Script tests\tt\dump_encode_0045.tt -Seconds 200 -Wait 1800 -Set dlss.dump_max=4`). Check in nxrt.log: "dumped dlss_" lines on `dlss-dump`, not `nvn-render`; a "dump pair dropped" line while the first pair is written (dump_every 5); 4 dumps in two whole pairs; the second pair written after "run ended" with no freeze; verdict PASS.
- Before: far-birds run 20261214-013134 FAIL (freeze). Unfixed DLL on the title screen, F:\Games\XB\work\sandbox\dump-encode\runs\20261214-020202: PASS by verdict (encode ~7 s per frame, under the 10 s watchdog) but "dumped" lines on `nvn-render`.
- After (pair slots, this leg): F:\Games\XB\work\sandbox\dump-encode\runs\20261214-022240 PASS, errors 0. Pairs dlss_2_7975/7976 and dlss_2_9515/9516 on `dlss-dump`, one drop line (busy spell), the second pair written at 101.4 s and 108.3 s after "run ended" at 100.3 s, no freeze report. Settings off default: reference.ini, xc1de.fps=120, nvn.present_interval_hz=120, dlss.dump_max=4, debug.enabled=1, default watchdog.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->
None.

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1. Run a -DebugMode game at 4K with `[dlss] dump_every = 37`, `dump_max = 2`, default watchdog: no freeze report; dlss_*_in/out/final.png appear in the game folder a few seconds after each dump.

## History
- 2026-12-14 01:57: new
- 2026-12-14 01:59: status triaged -> in-progress; branch  -> feature/dump-encode
- 2026-12-14 02:12: fix-ready
- 2026-12-14 (main session): third review (dev...feature/dump-encode @ single worker), four findings; next leg on Opus (two review rounds of the Sonnet leg found real bugs). Decisions:
  1. Count a job in g_png_writes only when it is queued (in the deferred callback), never at dump_reserve; a freeze with an unrun callback must not hold the tt exit.
  2. The cap counts pairs: reserve both slots when the first frame of a pair is taken (or drop the whole pair); a pair's second frame never finds the queue full. A dropped pair does not count toward dump_max.
  3. Worker: try/catch around write_dump; on any exception NXLOG_E, then still release the slot and png_job_end. Never let an exception leave the thread.
  4. Shutdown: wait for the queue (bounded, 15 s is enough for one 4K pair here) before taking g_lock and after the watchdog / starvation guard / samplers are stopped, so a clean exit never reports a freeze; tt finish keeps its wait but skips it when the verdict is a freeze. Revert the tt wait to 15 s unless a measured 4K pair needs more.
  Unit-test what is pure (the reservation / pair accounting) if it can be split out; else a tt run with dump_every small and dump_max 4 that shows a full queue drops whole pairs (log).
- 2026-12-14 (Opus leg): the four review decisions done (commit on feature/dump-encode); tt run 20261214-022240 PASS shows whole pairs, one drop line, the end waiting for the second pair without a freeze. Wait bound 30 s (measured pair 14 s here, >20 s far-birds). Runtime unit tests not rebuilt (no build dir in the worktree); tt_core end_run only changes when PNG writes are pending.
- 2026-12-14 02:25: status fix-ready -> fix-ready
- 2026-12-14 (main session): fourth review (e8b5f62..f616dc7), three findings; decided, not another leg (debug-only dump path, and two of them reverse the previous round):
  1. Wait cap back to 60 s (main session commit): safe now that the shutdown wait runs after the watchdog stops and tt skips it on a freeze.
  2. No wait after a freeze: kept. A freeze exit must be prompt; a half-written dump on a freeze is accepted (the freeze report and log are the evidence).
  3. Count at queue time, not at reservation: kept (round 3 decision 1, so an unrun callback on a freeze cannot hold the exit). A run that ends within a frame or two of recording a pair loses that pair: accepted for a debug dump.
- 2026-12-14 (main session): unit tests on this branch: 151/160, the 8 known (0041) plus watchdog.fires_once_on_freeze, a collision on its fixed %TEMP% report name with a concurrent unit-test run in another worktree (passes 3/3 alone; fix handed to 0041). Merged into dev; verifying.
- 2026-12-14 02:31: status fix-ready -> verifying
