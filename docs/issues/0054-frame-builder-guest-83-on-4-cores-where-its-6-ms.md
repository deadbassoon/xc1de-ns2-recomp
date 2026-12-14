---
id: 0054
title: Frame builder (guest-83) on 4 cores: where its 6 ms go beyond the write-watch poll
type: chore
status: in-progress
severity: S3
area: fps
found_in: dev@55194a0
branch: feature/frame-builder-survey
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
The frame builder guest-83 takes ~6.0 ms per frame (0047 leg 2) and is the co-limiter with the render thread; on 2c/4t it
becomes the limit. 0050 removes ~0.9 ms (write-watch poll). Where does the rest go, and what can shorten it safely?
Part of the 4-core track (user, 2026-12-14: focus on 4-core CPUs, which also helps 120 fps; Steam Deck later, the user has one). Measure on the 4-core stand-in (4 pinned cores, also the non-V-cache CCD) as well as unpinned; 0047 "Survey findings, leg 2" has the method and scratch scripts.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence

## Root cause
Not a defect: a survey.

## Fix
xc1de-investigator, no code: profile guest-83 (sampler, no frame trace: it inflates dispatch_call, see 0047) unpinned and on the
4-core stand-in: lifted functions by self time, NVN thunk calls through `dispatch_call` / `host_import` (count and cost per frame),
runtime-side NVN API cost (command-list encode, pool flushes, submit), syscalls and waits. Rank candidates (gain ms, risk, effort,
guard test) as 0047 did, including a host_import fast path for the hottest thunks (0014 item 3) and native replacements where a
function is self-contained.

## Regression check
None: a survey.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-14 14:38: new
- 2026-12-14 (main session): filed (4-core track); best after 0050 lands so the poll is out of the profile.
- 2026-12-14 14:38: status new -> triaged
- 2026-12-14 15:04: status triaged -> in-progress; branch  -> feature/frame-builder-survey
