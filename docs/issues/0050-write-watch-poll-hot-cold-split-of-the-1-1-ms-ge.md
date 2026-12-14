---
id: 0050
title: Write-watch poll: hot/cold split of the 1.1 ms GetWriteWatch on the frame builder (0047 item 5)
type: feature
status: in-progress
severity: S3
area: fps
found_in: dev@55194a0
branch: feature/write-watch-split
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
From the 0047 survey (ranked item 5; read `docs/issues/0047-performance-survey-ranked-speed-ups-for-weaker-h.md` "Survey findings, leg 2" and "Ranked list"): the write-watch poll at
each submit of the frame builder (guest-83) is one `GetWriteWatch` over the ~46 MiB working set, 1.07-1.11 ms per frame
(0.73-0.88 on the V-cache CCD). Watch only pages written lately; protect the rest so the first write faults once and moves
the page into the watched set.

## Repro
1. `perf_rotate.tt` (film-0027, reference ini, fps 120): `mirror_capture time: at submit ... poll 1.07-1.11 ms` lines.

## Expected / Actual
- Expected: poll <= 0.15 ms; builder -0.8 to -1.0 ms.
- Actual: 1.1 ms.

## Evidence
`mem/write_watch.cpp:750`, `nvn_gpu_pool.cpp:1610` (0047 table). `[nvn] mirror_valid_s=5` did not help (0047).

## Root cause
Not a defect: a cost of the full-range write-watch design.

## Fix
xc1de-feature (Opus; design first, written into the issue before code). Risks named by 0047: pages made read-only must never
break host-side writes into guest memory (file reads, kernel/HLE copies, DMA-like paths: every host write path must unprotect
first or go through a helper); the mirror_capture flicker fixes (0011's gate, the waterfall mist, 0027's film slots) rest on this
code. Behind a config key, default off until the soak passes; diagnostics first (0047 "Diagnostics wanted": GetWriteWatch
calls / span / hot-page count on the `mirror_capture time` line, a write-fault counter).
Guards: poll <= 0.15 ms; save_pictures_0011 check; film_0027 + film_slots.py at present_ahead=1 render_scale=3; event_theater_0026
at max multipliers; a 20-minute soak with 0 errors; unit tests for the hot/cold page set (fault moves a page, decay moves it back).

## Regression check
Unit tests for the page-set rules plus the poll time before/after and the rendering checks above, all with the key on.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-14 14:18: new
- 2026-12-14 (main session): filed from 0047 at the user's request (item 5); next: fix (xc1de-feature, Opus), design first.
- 2026-12-14 14:18: status new -> triaged
- 2026-12-14 14:19: status triaged -> in-progress; branch  -> feature/write-watch-split
