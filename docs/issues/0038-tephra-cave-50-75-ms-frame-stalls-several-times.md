---
id: 0038
title: Tephra Cave: 50-75 ms frame stalls several times per 10 s (1% low 24-35 fps)
type: bug
status: in-progress
severity: S2
area: fps
found_in: dev@ec43153
branch: feature/tephra-stalls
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
User, 2026-12-13, dev @ ec43153, grass_distance 4: Tephra Cave (ma0201) felt like dips to ~100 fps. The session log shows
more: from ~280 s after entering the cave, almost every 10 s hitch window has 1% low 24-35 fps and a worst frame of 42-76 ms
(mean 107-112 fps), i.e. a few long frames every window, not a lower steady rate. Colony 9 in the same session: 1% low 91-111.

## Repro
1. Load into Tephra Cave (warp), grass x4 (the user's ini), stand / walk for a few minutes; watch the hitch lines.
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence
- Log: F:\Games\XB\work\logs\play-1797231683.log. Area loads: ma0000 12 s, ma0101 33 s, ma0201 265 s.
- Per-frame breakdown in slow windows (451, 471, 582, 823 s): replay 0.6-1.3, present 7.8-8.6, gpuWait 0, upload 0, pipe 0,
  guestSvc 1.5-1.8, guestWait 1.4-1.7 ms. In Colony 9 guestSvc is ~0.3-0.5. No shader/pipe activity in the stalls.
- nvn.pool "pool sweep" lines do not line up with the slow windows (windows at 500, 560, 620 s had 0 sweeps).
- grass x4 raises 5 grid radii, 12 fade distances and the material fade ends in ma0201: whether grass is involved is unknown.

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
Next: investigate (xc1de-investigator). First: is it grass (A/B grass_distance 1 vs 4 in the cave, same spot, same length) or
something else (guest services: which svc calls take the time in the long frames; game threads; audio; streaming). Fixture:
copy the user's save folder (F:\Games\XB\save, read only; never save_backups) to F:\Games\XB\work\fixtures\tephra-0038\save
and find the slot in Tephra Cave (or reach it from an existing fixture). Measure with a perf_rotate-style script in the cave,
long enough to see several stalls (at least 3 minutes measured). Tools: hitch lines, [kernel] wait_stats, the sampling profiler
([prof] sample_hz/sample_window_s/sample_out), frame trace. Propose a fix with file:line.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-13 23:48: new
- 2026-12-13 23:48: status triaged -> in-progress; branch  -> feature/tephra-stalls
