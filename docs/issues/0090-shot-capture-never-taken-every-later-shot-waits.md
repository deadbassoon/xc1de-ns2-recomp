---
id: 0090
title: @shot capture never taken: every later shot waits 1 s and no PNG is written (sandbox run 20261216-212351)
type: bug
status: verifying
severity: S3
area: tooling
found_in: dev@16d31b8
branch: feature/shot-capture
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
Found while working on 0089. Sandbox run `F:\Games\XB\work\sandbox\regress-0089\runs\20261216-212351` (16d31b8, film-0027,
`-DebugMode -UserIni -Set hdr.mode=off,nvn.mirror_capture=0,nvn.present_ahead=0,nvn.mirror_gfx_storage_writeback=1`, a copy of
event_theater_0073_closeup.tt with 6 title shots 700 ms apart from t=75 s): not one PNG was written, the log has no `screenshot ... written`
line, and from the second shot on every `@shot` held the game thread ~1.07 s (hitch lines `frame took 1085 ms`, 46 of them): the
`screenshot_provider` loop (play.cpp:597, 200 x 5 ms while `capture_pending()`) timed out each time, so the first request's
`cap_pending` was never consumed by `Renderer::end_frame` (vk_renderer.cpp:826). The run hit its 300 s limit (no result.json, FAIL).
The same settings with 12 title shots from t=70 s (run 20261216-213042) and the same script with one title shot (20261216-214210) worked.
Cause unknown: an end_frame path that skips the capture without clearing the flag, or a request between frames that is lost.
Expected: a capture that cannot be taken is logged and dropped (the flag cleared), so later shots still work.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->
Not found for run 20261216-212351 itself (one run in three with the same settings; not reproduced since). Its log: the first `@shot`
at ~81 s; presents went on at 80-100 fps (nvn.gprof), the swapchain was made once with readback support, no allocation error. So
`end_frame` did not take a request it should have seen, or no frame reached it while presents were counted (nvn_present.cpp: a
present is counted before `tex_gpu` / `begin_frame` can return early). Unknown which.
Found on the way, each able to lose or strand a capture (runtime/src/gfx/vk_renderer.cpp, dev@91bdbd1):
- :896/:900 a request on a swapchain without TRANSFER_SRC was never taken nor cleared: pending forever (every later @shot 1 s).
- :901-903 a failed readback-buffer allocation logged an error and left the request pending forever.
- :1218-1219 end_frame cleared `cap_pending` and only then `cap_path`: a request made in between (play.cpp:605 waits for exactly
  that flag) lost its path, and both threads wrote the std::string at once (data race).
- :1277 a new request over a pending one left the first one counted in `g_png_writes`: the exit waited its full 60 s.

## Fix
feature/shot-capture (a workaround for the unknown cause, plus the four bugs above):
- end_frame takes a request under a new `cap_mu` (moves path / out pointers into locals, clears the flag); a request it cannot take
  (no TRANSFER_SRC, allocation failure) is logged and dropped. request_screenshot / capture_next_frame set the fields under the lock
  and uncount a replaced request. New `Renderer::cancel_capture()`.
- `@shot` (play.cpp screenshot_provider): a request still pending after the 1 s wait is cancelled with a warning that gives the
  renderer's frames / presents since the wait began and its screenshot count, so the next time it happens the log says which of the
  two explanations it was, and it costs one shot instead of all later ones.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->
Not reproducible on demand (the original settings gave it once in three). Run with them and a denser script (6 shots 700 ms apart,
12 shots 100 ms apart, one more): `agent-run.ps1 -DebugMode -UserIni -Seconds 110 -Script shots_0090.tt -Set hdr.mode=off,
nvn.mirror_capture=0,nvn.present_ahead=0,nvn.mirror_gfx_storage_writeback=1` (script in the History), run 20261217-212026: PASS,
19 PNGs of 19, no `screenshot dropped` / `@shot: the previous` line, no 1 s hitch. Unit tests 171/171 after a rerun (the first run's
gfx_present and tt_live failures were load flakes: 3/3 pass on both this build and dev's).

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->
- `[play]` warning `@shot: the previous screenshot was not taken within 1 s and is dropped (renderer frames +N, presents +N, screenshots N)`: kept (an always-on warning, not a probe).

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
None in game (tooling). If a run logs the `@shot: the previous screenshot ...` warning, add its numbers here.

## History
- 2026-12-16 21:56: new
- 2026-12-17: Issue review: found during 0089; belongs with the agent-run / tt hardening bundle (0044, 0062, 0092, 0103).
- 2026-12-17 21:25: fix on feature/shot-capture (main session). Script: @sleep 75000, 6x (@shot titleN, @sleep 700), 12x (@shot burstN, @sleep 100), @sleep 3000, @shot last.
- 2026-12-17 21:22: status new -> fix-ready; branch  -> feature/shot-capture
- 2026-12-17 21:51: status fix-ready -> verifying
