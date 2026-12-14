---
id: 0018
title: Mouse camera is not normalised to the frame rate: the play frame clock never ticks
type: bug
status: triaged
severity: S3
area: input
found_in: dev@8f64d6b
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
Found while removing the XC2 leftovers (issue 0001), from the code, not yet felt in game. `LiveInput::live` scales the
mouse camera's stick by the measured frame period (issue #69: "above 30 fps the view turns faster"), taken from
`nxrt::play::frame_clock()`. That clock only moves on `frame_boundary_tick()`, which the XC2 port's `arm_frame_boundary`
(a hook on XC2's main, `StartOptions::external_frame_boundary`) called. It never ran on XC1 DE NS2, so the clock stays 0
and the scale falls back to 1.0 at every frame rate.

## Repro
1. (done, from existing logs, no new run) The clock never ticks: `sandbox/f4-picker/runs/20261214-020035/nxrt.log` and
   `sandbox/far-birds/runs/20261214-014911/nxrt.log` (dev-based, reference ini) have 0 `input: frame clock:` lines and
   `play: the game (xc1dens2) names no frame update: play mode is not pumped`.
2. (automatable, not run tonight: game slot held) Does it matter? The mouse camera needs the window focus and does not run
   in a sandbox, but it only feeds the right stick, so the stick answers the question. A tt script from a fixture with
   the camera free (e.g. `perf_rotate.tt`'s load steps, fixture film-0027), then `@shot` before, a stick hold of the same
   *time*, `@shot` after. `for N` counts frames, so: run A `-Set xc1de.fps=60` with `stick right 1 0 for 120`, run B
   `-Set xc1de.fps=120` with `stick right 1 0 for 240` (both 2 s). Same turn in both = the game's camera is time-based and
   the normalisation must stay at 1.0 (the code is an XC2 leftover to delete). B turns twice as far = per-frame camera, the
   normalisation is needed and its clock must be fed.
3. (user, confirms 2) In game, the same mouse swipe at `[xc1de] fps` 60 and 120: compare the turn.

## Expected / Actual
- Expected: the mouse turns the view by the same amount at any frame rate.
- Actual (by the code): the normalisation is inactive (scale 1.0 at every rate); whether the game's own camera already
  compensates is not checked. The user plays at 120 fps (`[xc1de] fps = 120` in the installed nxrt.ini), so if the camera
  is per-frame the mouse turns about twice as fast as the 60 Hz tuning there.

## Evidence
Positions on dev@7d583f1 (`LiveInput` moved to `xc1de/src/features/input.cpp`):
- `xc1de/src/features/input.cpp:241-262`: the 2 s / 10 s `frame clock` log lines (need `frame_clock().ns != 0`).
- `input.cpp:318-370`: the normalisation. `clock.frames` stays 0, so `frame != last_frame` is true once, `frame_s` stays
  1/60 and `frame_scale = clamp(frame_s * 60, 0.25, 3.0) = 1.0`.
- `RT/src/gfx/play/play.cpp:1924-1942` `frame_boundary_tick()`, `:1944` `frame_clock()`; `RT/include/nxrt/play.h:53`
  `StartOptions::external_frame_boundary`, `:154-161`; `xc1de/src/boot.cpp:430-435` starts play without it.
- Caution for the fix: `frame_boundary_tick()` is not only a clock. With `extras::pace_in_main()` it runs the limiter
  (`begin_frame_nohook`) and the low-latency `sim_begin` / `input_sample` markers, so calling it from the present path
  changes pacing (0031 / 0038 territory). If the clock is needed, take the period from the shared limiter every present
  already goes through (`nxrt::play::limiter()`, boot.cpp:398, `recent_mean_ms`) or add a clock-only tick.
- Doubt about the premise: the XC2 rationale (issue #69, "the game adds stick * speed every frame without a dt") is
  unverified on XC1 DE. `xc1de/src/features/framerate.cpp:28-41`: XC1 DE's step is measured wall time, dt clamped to 1/30,
  driving a fixed 30 Hz tick (main+0x9735e0); a camera in that tick or scaled by dt needs no normalisation, and wiring
  the clock would then halve the mouse speed at 120 fps. Hence Repro step 2 first.
- `input.cpp:363` `XC1DE_MOUSE_DEBUG` is a raw `getenv` (the instrument for the 30/60/120 A/B); DIAGNOSTICS.md maps it to
  `[input] debug` (issue 0004's scope).
- Plan: `docs/plans/xc1de-120fps.md:116, :123` (row A, frame boundary / mouse frame clock: "find"). Found by issue 0001.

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
- 2026-12-11 11:19: new
- 2026-12-14 02:07: status new -> triaged; severity S3 -> S3; area input -> input
- 2026-12-14 02:10: triaged (xc1de-triage): no duplicate (0001 found it; the 120 fps plan's row A is the same open question). S3 input until measured; raise to S2 if Repro step 2 shows a per-frame camera (the user plays at 120 fps). Repro step 1 confirmed from two existing dev-based run logs (0 frame clock lines, play not pumped); step 2 is an automatable stick A/B at fps 60 vs 120, not run tonight (game slot held). Entry points updated to input.cpp / play.cpp / framerate.cpp. Noted: frame_boundary_tick also drives the limiter and low-latency markers, so it is not the clock to wire.
- next: investigate (xc1de-investigator: run Repro step 2 and read the camera's stick use around the 30 Hz tick; outcome is either delete the normalisation as an XC2 leftover, or feed it a clock-only period from the shared limiter).
