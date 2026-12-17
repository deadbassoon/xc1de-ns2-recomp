---
id: 0090
title: @shot capture never taken: every later shot waits 1 s and no PNG is written (sandbox run 20261216-212351)
type: bug
status: new
severity: S3
area: tooling
found_in: dev@16d31b8
branch:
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

## Fix

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-16 21:56: new
- 2026-12-17: Issue review: found during 0089; belongs with the agent-run / tt hardening bundle (0044, 0062, 0092, 0103).
