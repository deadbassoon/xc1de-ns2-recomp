---
id: 0069
title: RE knowledge base: one record of what we reverse engineered (docs/re pages + a symbols table that names lifted functions in logs and dumps)
type: chore
status: in-progress
severity: S3
area: tooling
found_in: dev@19a74e9
branch: feature/re-knowledge-base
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
User, 2026-12-15: keep a record of what we reverse engineer, to aid later work and avoid repeat research. Today the knowledge is
scattered: issue Evidence sections (0026, 0027, 0032, 0035, 0037, 0057, 0060, 0064 and 0066 each hold 13-51 addresses), feature-file
header comments (fx_arena.cpp, gfx_ns2.cpp, framerate.cpp, grass_draw.cpp, ...) and `xc1de/sites/*.txt`. The names sidecar
(`tools/build/guest-symbols.ps1` -> `xc1de_boot.names`) carries only the dynsym names, so most of main shows as `f_71006aa520` in
thread dumps, profiles and logs. Finding a known function means grepping closed issues, and agents re-derive facts (0064's leg 1
re-read X's layout that 0057 had already recorded).

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
Proposed (main session; addresses, names and descriptions only, no game bytes: INVARIANTS.md allows them, as for the sites files):
1. `docs/re/`: one page per subsystem (app/component model and job queue, memory/heaps (0066), renderer/fx arena/instance stream
   (0037, 0064), grass and foliage (0032, 0037, 0057, 0060, 0064), framerate/limiter (0053 and earlier), film/media (0027), shaders
   and NVN state, input, saves, ...). Each fact has an address, a name, what it does, struct offsets, a confidence (read in code /
   measured / guess) and the issue that established it. Layout and conventions in `docs/re/README.md`.
2. `xc1de/re/symbols.tsv` (address, name, kind fn/global/vtable, one-line note, issue): merged into the names sidecar by
   `guest-symbols.ps1` (ours beside dynsym, ours win when both exist), so thread dumps, the profiler and crash reports name our
   functions. A check in `tools/ci/check.ps1`: sorted, unique, well-formed, each address inside main's range.
3. Backfill: harvest the existing issue Evidence sections and feature comments into (1) and (2) (mechanical; an agent per
   subsystem or one agent with a list), deduplicating and marking conflicts.
4. Keep it current: docs/ISSUES.md's definition of done and the investigator/feature agent instructions gain "a confirmed
   address or layout goes into docs/re + symbols.tsv in the same branch". Briefs point at docs/re pages before the lift.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-15 20:00: new
- 2026-12-15 20:01: status new -> triaged
- 2026-12-15 20:37: status triaged -> in-progress; branch  -> feature/re-knowledge-base
