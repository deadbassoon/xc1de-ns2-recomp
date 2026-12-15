---
id: 0058
title: Fewer render-pass restarts: barrier_keeps_pass and the one-draw occlusion/feedback enders (0047 item 4)
type: feature
status: in-progress
severity: S3
area: fps
found_in: dev@477f590
branch: feature/pass-restarts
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
Pass enders per frame: `run_list` Op::Barrier 192 (~5 draws each; `[nvn] barrier_keeps_pass` exists, default off "until safe"),
`ensure_pass` target change 152 (real boundaries), occlusion-counter report 88 and feedback copy 62 (one draw each),
`earlyz_mask_rebuild` 14, `prepare_textures` 10.

## Repro
1.

## Expected / Actual
- Expected: passes/frame well under 530 (barrier ~-190, occlusion/feedback up to -150), render thread -0.3 to -0.5 ms, more on 4 cores.
- Actual: 530.

## Evidence

## Root cause
Not a defect: overhead (0047 item 4, counted by 0052).

## Fix
xc1de-feature: (1) find why barrier_keeps_pass is off (git log / MODIFICATIONS / its key doc) and what it must handle to be safe
(barriers that need to be outside a dynamic-rendering instance: layout transitions of the pass's own attachments, image barriers on
attachments vs. pipeline barriers allowed inside with VK_DEPENDENCY_BY_REGION / self-dependency rules); make it safe and default on.
(2) occlusion reports and feedback copies: can the query result write / copy be deferred to the next natural pass end, or the copy
hoisted, without changing what the game reads? (3) Guards: pass counts from the rstats lines before/after; shot pairs at fixed frames
in a still scene (title / a fixture outside a fight) equal; `[nvn] rt_check` clean; save_pictures_0011, film_0027, event_theater_0026;
a Vulkan validation run if the SDK layer is available (`VK_LAYER_KHRONOS_validation`), else say so; perf on unpinned and the 4-core
stand-in (process pinned, not sched.host_cpus).

## Regression check
Pass counts before/after in one table; the rendering checks above.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-14 22:03: new
- 2026-12-14 (main session): filed from 0052; next: fix (xc1de-feature).
- 2026-12-14 22:03: status new -> triaged
- 2026-12-14 22:03: status triaged -> in-progress; branch  -> feature/pass-restarts
