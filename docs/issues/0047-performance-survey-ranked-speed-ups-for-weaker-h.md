---
id: 0047
title: Performance survey: ranked speed-ups for weaker hardware (render thread, game threads, compile)
type: chore
status: in-progress
severity: S3
area: fps
found_in: dev@55194a0
branch: feature/perf-survey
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
The user, 2026-12-14: have we exhausted the performance we can get, and is there safe ground for reimplementing parts of
the game's rendering natively, for players on weaker hardware? A **no-code survey**: profile where the time goes and return a
ranked list of speed-ups (expected gain, risk, effort, the test that would guard each). Follows issue 0014's open list (items
2 -O3, 3 host_import fast path in game, 4 name lifted functions / host-replacement candidates); fold its answers in.

## Repro
1. Colony 9 town and field (fixture film-0027 or the 0037/0046 fixtures), `xc1de.fps=120` and 60, reference ini; turn and walk
   scripts (`tests/tt/perf_rotate.tt`, the walking script in `docs/plans/grass-ring-2.md`).
2. Weaker-CPU stand-in: the sandbox game pinned to 4 cores (set the process affinity of the sandbox xc1de_boot.exe after start,
   or `start /affinity`), also 6; note SMT. No GPU stand-in exists: say so, and size GPU work from the GPU timestamps instead.

## Expected / Actual
- Expected: a ranked list with numbers.
- Actual: only scattered numbers (below).

## Evidence
Known 2026-12-14 (this PC: Ryzen 9 7900X3D, RTX 4090, driver 610.88; 4K DLSS at native, 120 fps):
- GPU ~5.5 ms/frame (DLSS 1.57, shadows at shadow_scale 4 0.63): the GPU is not the limit here (0046 run 113512).
- Render thread 6.5-7.6 ms/frame (NVN command replay into Vulkan) holds the frame (0046).
- Game threads: grass instance lists fn 0x6a00c0 -> 0x6a87e0 and fn 0x742de0 -> 0x6a6ec0 ~0.4 ms (x1) to ~1.25 ms (x8)/frame;
  at x8 the render thread starts waiting on the game thread (0037 plan, walking runs).
- 0014 plan: import dispatch overhead, wake latency; B1 (-O2 native) measured equal to -O1 and dropped (0028 plan).

## Root cause
Not a defect: a survey.

## Fix
Investigate (xc1de-investigator), no code changes on dev paths (scratch scripts and build variants in the sandbox are fine):
1. Render thread: break its 6.5-7.6 ms into replay stages with the sampler (`[prof] sample_hz/sample_window_s/sample_out`) and the
   NXFT frame trace: command decode, state translation, descriptor/pipeline lookups, barriers, submits, locks/waits. Name the top
   functions with file:line. Ideas to size: multi-threaded recording, caching of repeated draw state, fewer locks/allocations.
2. Game threads: top lifted functions by self time (name them via the exe map, 0014 item 4), with what each does where known
   (grass lists, culling, skinning, animation, memcpy/math leaf functions). For each candidate for a native (host) replacement:
   how self-contained it is, the gain, and how its output could be checked against the lifted original (A/B test).
3. Compile: measure `-O3` (`XC1DE_ZIG_OPT=O3`, 0014 item 2) and say whether PGO/LTO is feasible with the zig toolchain; 0014
   item 3 (host_import fast path) in game.
4. 4-core and 6-core pinned runs: which thread becomes the limit, fps / 1% low at 60 and 120.
5. Output: a ranked table in this issue (gain ms and %, risk, effort, guard test, depends on), then split the top items into
   their own issues only if the main session asks. Keep perf numbers honest: other agents build and run games in parallel and the
   user's OBS may attach (issue 0038); repeat a run when a number matters and state the conditions of each.
Out of bounds: the user's game and install (agent-run only), merging, pushing. Budget ~100 turns; write findings into this file as you go.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-14 12:10: new
- 2026-12-14 (main session): filed at the user's request; next: investigate (xc1de-investigator), no code changes.
- 2026-12-14 12:10: status new -> triaged
- 2026-12-14 12:10: status triaged -> in-progress; branch  -> feature/perf-survey
