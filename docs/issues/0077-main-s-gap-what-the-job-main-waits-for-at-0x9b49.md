---
id: 0077
title: Main's gap: what the job main waits for at 0x9b4950 is (0.36 ms of the builder chain a frame), and whether it can start earlier
type: feature
status: in-progress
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
- 2026-12-16 01:03: new
- 2026-12-16 01:03: status new -> triaged
- 2026-12-16 01:04: status triaged -> in-progress; branch  -> feature/main-gap
