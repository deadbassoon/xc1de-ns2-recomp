---
id: 0034
title: tt: a script that ends on @shot reports FREEZE and loses the shot
type: bug
status: resolved
severity: S3
area: tooling
found_in: next@bf09733
branch: feature/tt-shot-end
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
Found by the issue 0032 investigation (2026-12-13): a testtools script whose last step is `@shot` ends the run as FREEZE and the
last shot is never written.

## Repro
1. Any tt script ending `@shot x` then `@pass` (or end of file), run with agent-run.

## Expected / Actual
- Expected: the shot is written, the run ends PASS.
- Actual: FREEZE verdict, shot missing.

## Evidence
- tt::end_run waits on the render thread for screenshot writes (`wait_screenshot_writes`, RT/src/gfx/vk_renderer.cpp:99), but the
  shot is captured on the next frame, which that wait blocks. Workaround: `@sleep 2000` after the last `@shot` (used in
  tests/tt/perf_rotate.tt).

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->
The @pass step already waited 3 frames after a @shot (tt_runner.cpp), but the end-of-script path (`script finished`, tt_runner.cpp ~219) did not: end_run ran on the frame thread in the same frame as the shot request, and its wait_screenshot_writes (vk_renderer.cpp:100, up to 15 s) blocked the render path that would take the capture on the next frame: watchdog FREEZE, no PNG. (c) the late nxrt.log was the same wait: the log was flushed only in default_exit, after it.

## Fix
Fix: end-of-script waits 3 frames after the last @shot like @pass (tt_runner.cpp); end_run calls log_flush() before the shot wait (tt_core.cpp). (b) agent-run takes the topic from the calling worktree's branch, not the build-info of -Build. (d) `-Wait <s>` (default 0): waits for the lock and for a running sandbox game, says so once; a game outside work\sandbox is refused at once. (a)-(c) of the brief below as found:
Also in scope (issue 0037 Investigation finding 7, 2026-12-13): (a) run 20261213-215308 (sandbox\dev) took its @shot frames,
wrote none of them and froze in end_run: likely this issue; (b) agent-run with `-Build <repo>\build\rt` files the run under
sandbox\dev instead of the calling worktree's topic; (c) nxrt.log reached disk ~9 s late (check the log flush policy; a run
that ends by script must flush before the verdict reads it).
next: fix (small): end_run lets one more frame present before waiting, or drops the wait for shots not yet captured.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->
tests/tt/shot_end.tt (ends on @shot): `agent-run.ps1 -Script tests\tt\shot_end.tt -Seconds 90`. Before (runner fix removed): FAIL, xc1de_boot_freeze.txt, no shots: F:\Games\XB\work\sandbox\tt-shot-end\runs\20261214-004559\summary.json. After: PASS, shots\last.png written, "run ended: pass": ...\runs\20261214-004518\summary.json (settings: reference ini, no keys off default beyond agent-run's).

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->
None.

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
Dev tooling only: run `agent-run.ps1 -Script tests\tt\shot_end.tt -Seconds 90 -Wait 120` while another run is going; it prints one "waiting" line and then PASSes with shots\last.png.

## History
- 2026-12-13 10:36: new
- 2026-12-13 10:36: status new -> triaged
- 2026-12-14 00:42: status triaged -> in-progress; branch  -> feature/tt-shot-end
- 2026-12-14 00:47: status in-progress -> fix-ready
- 2026-12-14: review fixes: shot_frame_ stores frame+1 (a shot on frame 0 no longer skips the end guards; tests/tt/shot_end0.tt: shots\first.png written, result.json pass, run 20261214-005129; the runner has no unit test for it); agent-run topic falls back to 'detached' (git call guarded) and refuses an empty topic.
- 2026-12-14 00:52: status fix-ready -> resolved
