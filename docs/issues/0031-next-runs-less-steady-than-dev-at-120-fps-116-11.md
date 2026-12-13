---
id: 0031
title: next runs less steady than dev at 120 fps (116 -> 110)
type: bug
status: in-progress
severity: S2
area: fps
found_in: next@bf09733
branch: feature/next-perf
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
The user (2026-12-13) on next @ bf09733 (issue 0028's integration build): at 120 fps the game is less frame-stable than on dev builds, about 116 -> 110 fps.

## Repro
1. Install next, [xc1de] fps = 120, display at 120 Hz, play in Colony 9.
2. Compare with a dev build (dev @ ad36ba5) in the same place.

## Expected / Actual
- Expected: next holds ~116 like dev (leg M measured dev at 114-116 at the 120 cap).
- Actual: ~110, less steady.

## Evidence
- User session log: F:\Games\XB\work\logs\play-1797180597.log.
- Not B1: the install's exe is unchanged (manifest ok after the install: still dev's -O2 native link). The change is in the DLL.
- Candidates [guess, unverified]: E5 rule 4 (render_scale() stays 1.0001 once a shadow factor > 1 was seen: the support-buffer scale path stays on); the fx_arena fixed pool; D2/D3 config reads on hot paths (config_get_* with a lock where dev read a cached getenv); upstream 0.0.3's own runtime changes (ladder lock etc.); carried probes; E1 bind remap.
- Note: overnight agent-runs presented only 60/s (display), so no agent-run of next measured presented fps; check the display is at 120 Hz first.

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
next: investigate. Method: agent-run A/B at 120 fps (film-0027 slot 3 fixture, stand + walk script as leg M in docs/plans/upstream-realign.md), dev DLL vs next DLL, 3 runs each; if next is slower, bisect next's first-parent merges (705875b..1d26897, then the carry 8981421) with DLLs built at each, then within the culprit. Report the cause with file:line and a proposed fix.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-13 09:05: new
- 2026-12-13 09:06: status new -> triaged
- 2026-12-13 09:07: status triaged -> in-progress; branch  -> feature/next-perf
