---
id: 0130
title: Check three stutter fixes from Longshot: image frees, a memory floor, controller polling
type: chore
status: triaged
severity: S3
area: fps
found_in: dev@7dcdf92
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
Three fixes in Longshot (the Ocarina of Time remake port) removed stutter there. Check whether each cause exists here before writing anything. All numbers are theirs, from their
pull requests, as collected in HeyListen's triage; none was measured in this game.

| Theirs | What it does | Their result |
|---|---|---|
| #792 `afc4d1ad` | images the renderer is done with are destroyed on a thread of their own | slowest 1 % of frames 7.0 -> 1.7 ms while turning, 10.9 -> 3.4 ms on arriving in a field (RTX 3080) |
| #2007 `1618c190` | a soft minimum for the game's memory in RAM (a quarter of the RAM, at most 4 GB), so that Windows does not page it out under pressure | 24 -> 3.5 slow frames per thousand under pressure |
| #2124 `c5e1421d` | controllers are read on a thread of their own: asking for an empty slot takes 1 ms or more | not measured |

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence
What our code does today (read, not measured):
- Images: `Device::destroy_image` (`runtime/src/gfx/vk_device.cpp:1306`) frees on the thread that calls it; the callers are in `runtime/src/gfx/nvn/nvn_gpu_texture.cpp`
  (1382, 1392, 1802, 2613, 2623, 2713, 2753, 2758).
- Memory: nothing in the runtime sets a minimum (no `SetProcessWorkingSetSize`).
- Controllers: read through SDL (`runtime/src/gfx/platform.cpp`). A hitch of the same kind, SDL's DirectInput rescans, is already avoided with `[input] directinput = false` (user's ini).

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
1. Time the destroys in one `perf_rotate` run and one area change; count hitches (over twice the median) that contain one. Below 1 ms per frame: drop the first item.
2. Working set and hard page faults during a session with OBS and a browser open; only if the game is really trimmed, add the minimum.
3. A profile of the thread that pumps SDL events, with no controller connected.
Both projects are GPL-3.0 like ours: ported code is credited in the commit and in `MODIFICATIONS.md`.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-24 10:18: new
- 2026-12-24 10:23: status new -> triaged
