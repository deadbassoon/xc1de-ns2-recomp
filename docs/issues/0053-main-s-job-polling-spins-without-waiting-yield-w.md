---
id: 0053
title: main's job polling spins without waiting: yield when it finds nothing (0047 item 6, 4-core)
type: feature
status: in-progress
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

## Root cause
Not a defect: a busy-wait in the game's job system (lifted) plus a per-SVC pump.

## Fix
xc1de-feature: entry hooks on `f_71009b20a0` / `f_71009b4400` (as `kernel/busy_mutex.cpp` does for LockBusyMutex) that yield or wait
briefly when the poll finds no job; busy_pump reads the clock every Nth call. Behind a key. Guards (0047 table): main busy 69 % -> ~45 %;
fps and 1% low not lower on masks fff, ff, f and the 4-core stand-in; `[kernel] wait_stats` wake latency unchanged; a load-time check.

## Regression check
Before/after table on the masks above; the 0026/0027 checks still pass.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-14 14:38: new
- 2026-12-14 (main session): filed (4-core track).
- 2026-12-14 14:38: status new -> triaged
- 2026-12-14 21:54: status triaged -> in-progress; branch  -> feature/main-spin
