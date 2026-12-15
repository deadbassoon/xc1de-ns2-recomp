---
id: 0059
title: Skip rebuilding descriptor sets whose inputs did not change (0047 item 7)
type: feature
status: triaged
severity: S3
area: fps
found_in: dev@477f590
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
4-core track (user, 2026-12-14). Counts from issue 0052 (merged; read its findings: `[nvn] replay_stats=600` + `debug.enabled=1`
prints them): per frame 530 passes, 376 with one draw; replay 4.8 ms unpinned, 7.8 ms on the 4-core stand-in (process pinned to
0xFF000), draw setup 5.3 ms of it.
Set builds: 2690 per frame; 877 (33 %) are cache hits whose inputs equal the layout's last build, 3-4 % more miss with the same
inputs. Every draw resolves and hashes all bindings before the cache lookup (`build_set`, `bind_sets` in `nvn_replay.cpp`).

## Repro
1.

## Expected / Actual
- Expected: the repeats skip resolve + hash + lookup: ~-0.3 ms unpinned, more on 4 cores.
- Actual: rebuilt every draw.

## Evidence

## Root cause
Not a defect: overhead (0047 item 7, counted by 0052).

## Fix
xc1de-feature: dirty tracking on the binding state per layout (not another hash): a set is rebuilt only when a binding it reads
changed since its last build (texture/sampler handle, buffer address/range, image view state that feeds the descriptor, layout).
A debug key that builds anyway and compares (`[nvn] set_skip_check`), and the skip behind a key until the guards pass, then default
on. Guards: 0052's set-builds line (hits with unchanged inputs -> ~0 rebuilt); the debug compare finds 0 differences over a session
with fights, films, menus; shot pairs equal; save_pictures_0011, film_0027, event_theater_0026; perf unpinned and the 4-core
stand-in (process pinned).

## Regression check
Unit test of the dirty rules; the debug compare; numbers before/after.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-14 22:03: new
- 2026-12-14 (main session): filed from 0052; next: fix (xc1de-feature).
- 2026-12-14 22:03: status new -> triaged
