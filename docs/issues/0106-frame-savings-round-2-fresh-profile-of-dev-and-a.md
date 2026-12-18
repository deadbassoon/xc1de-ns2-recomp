---
id: 0106
title: Frame savings round 2: fresh profile of dev and a ranked list of hot game functions for host replacement
type: chore
status: in-progress
severity: S3
area: fps
found_in: dev@eb9897d
branch: feature/perf-round2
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
The user (2026-12-18): "continue looking for any frame savings anywhere in our code or the game's code left on the table". Their
standing direction (2026-12-16): more host reimplementations of hot game code, like 0060 (dense grass draw fn 0x6aa520) and 0075
(native pose blend main+0x19e20), to make 120 fps solid in the **1% lows**, rather than more replay plumbing. The 0047 survey's ranked
list (items 1-9) is done or in flight (0049, 0050, 0053, 0055, 0063, 0075, MT replay 0076-0086); the last full sample profile is
`F:\Games\XB\work\prof\samples-o2.folded` (2026-12-10), from before all of that, so it no longer says where the time goes.

This is an investigation: measure, rank, and write briefs. No code change on this issue beyond diagnostics.

## Repro
1. A fresh profile of dev (HEAD of dev; build with `build-dll.ps1`) with the user's perf settings on: copy them from
   `F:\Games\XB\nxrt.ini` (`[xc1de] native_blend = 1`, `[memory] ww_hot_cold = 1`, `vamm_run_reserve = 1`, 120 fps, 4K, DLSS) via
   `agent-run.ps1 -UserIni`, plus `[prof] sample_hz` (docs/DIAGNOSTICS.md, "Frame time / perf" row; profiles land in `work\prof\*.folded`).
2. Scenes, worst 1% lows first: Colony 9 town (fixture with NPCs), Gaur Plain open field (grass, draw distance), Tephra Cave (0038),
   a battle (0013's HUD), a cutscene. Fixtures: `F:\Games\XB\work\fixtures` (docs/TESTING.md). 60-120 s each.
3. Check `tasklist` for obs64 / GameSentenceMiner before each run (memory: OBS contaminates perf); the user's game must not be running.

## Expected / Actual
- Expected:
- Actual:

## Evidence

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
Deliverable, in this file (Evidence + this section), for the user to pick from:
1. **Per thread, per scene**: where the frame goes on the two chains (render thread replay, frame builder guest-83) and on main and the
   job workers: ms a frame, and what a 1% low frame spends that a median frame does not (the hitch summary's per-frame split, the
   sampler around the frames over 2x the median).
2. **Top guest functions** by self and inclusive time per thread (names from `xc1de/re/symbols.tsv` and docs/re; add what you identify).
   For each of the top ~10 not already replaced: what it does (read the lift), call count and ns per call, whether it is float-heavy
   straight-line code (the 0060 / 0075 shape: register-file traffic, NaN tests, lifted libm) or pointer chasing / memory bound, and a
   host-replacement estimate (gain on the chain, effort, how to A/B it bit-exact or within tolerance as 0075 does).
3. **Top runtime (host) functions** not covered by an open issue: nvn replay, svc, kernel waits, write watch, host_import.
4. **Ranked list** (as 0047's): item, pointer, gain [measured / guess], risk, effort. Cross-check against open fps issues (0013, 0014,
   0038, 0051, 0055, 0065, 0071) and do not re-propose what they cover; say which of them the new numbers change.
Then one brief per top item worth doing, as a new issue (`tools\dev\issue.ps1 new`, status triaged, Root cause with file:line where
known), for `xc1de-feature`.
Out of bounds: no default flips (the user batches them), no changes to the shader cache beyond what runs append, no install.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-18 15:43: new
- 2026-12-18 15:43: status new -> triaged
- 2026-12-18 15:43: status triaged -> in-progress; branch  -> feature/perf-round2
