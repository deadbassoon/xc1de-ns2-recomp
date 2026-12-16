---
id: 0081
title: MT replay A2: the Vulkan back-end thread (replay_backend = thread), syncs at unconverted sites
type: feature
status: in-progress
severity: S3
area: fps
found_in: dev@75edcb6
branch: feature/rec-thread
plan: docs/plans/mt-replay.md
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
Step A2 of `docs/plans/mt-replay.md` (read "Design: Stage A", "Steps" A2-A3, "Gate G0 result", the status lines of 2026-12-16;
issues 0076 = rec_hash, 0078 = A1, both in dev). A1 gave the replay a `Rec` recorder (`third_party/fefw-recomp/runtime/src/gfx/nvn/nvn_rec.{h,cpp}`)
with `inline` and `loopback` modes; `Frame::cmd()` syncs before every unconverted direct use of the command buffer.
A2 adds `[nvn] replay_backend = thread` (debug key until A5's policy; default stays `inline`):
- a back-end thread (`nvn-vk`) that plays loopback's records into the command buffer from a chunked single-producer /
  single-consumer queue; the front publishes at pass ends and every N records; `Rec::sync()` waits until the back end has played
  everything (the existing `cmd()` sync points make every unconverted site correct by construction);
- `sync()` at the end of each submission before `vkEndCommandBuffer` / submit (moving the submit to the back end is A3);
- the prologue command buffer gets its own pool if the back end can be recording `F->cb` while the front records the prologue;
- lifetime audit (plan "Lifetime"): `flush_deferred_destroys`, `replay_abort_submit` and the device-lost path must sync or drop
  the queue first; list every site checked in the issue.
Guards (plan A2): rec_hash in-run equality, back end vs front (extend loopback's compare to `thread`), 0 mismatches and 0 unsynced
direct calls over `perf_rotate.tt`, `tests/tt/cutscene_glitch_0073.tt`, `film_0027.tt`, `event_theater_0026.tt`, `save_pictures_0011.tt`
(+ its check script); validation layer run (`gfx.validation=1`) with no new VUID (the geometry-shader ClipDistance one is known);
the device-lost path once (checkpoint report still names a pass); new rstats: syncs/frame, back-end busy ms, front ms. Expected
(plan): front -1.0 ms or better at <= 20 syncs a frame; measure A B A B against dev (inline) on perf_rotate the way 0078 did
(replay ms/frame / draws over the PERF_MEASURE..PERF_END rstats windows) plus the front/back split. Also one `sched.host_cpus=ff000`
pair (4-core stand-in): the plan expects no gain or a loss there; record it for A5's policy.
Out of bounds: default flips, A3's submit move, A4's descriptor moves, Stage B. Mechanical commits; stop at a clean commit with
"Resume here" if the leg nears ~100 turns.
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
- 2026-12-16 04:57: new
- 2026-12-16 04:57: status new -> triaged
- 2026-12-16 04:57: status triaged -> in-progress; branch  -> feature/rec-thread
