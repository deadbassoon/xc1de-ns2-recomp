---
id: 0080
title: Setup on dev still compiles the lift at -O1 generic: the -O2 + build-CPU change (e2a10ba) never reached dev
type: bug
status: in-progress
severity: S3
area: setup
found_in: dev@75edcb6
branch: feature/setup-opt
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
Found by 0079 (2026-12-16). `tools/setup/xc1de_setup.py:555` on dev has `ZIG_FLAGS = [..., "-O1", ...]` and no `zig_opt()` /
`build_cpu()`. Commit e2a10ba ("Set up: compile the lifted game code at -O2 for the build machine's CPU", `docs/plans/xc1de-perf.md`
"Resume here") is on feature/dev-foundation and other old branches but **not in dev's history**; the user's installed engine
(`F:\Games\XB\app\engine\xc1de_setup.py`) has it. Today nothing is wrong in play (the installed engine lifts with `-O2
-mcpu=znver4`; zig maps `-O1` to clang `-O2` anyway), but any refresh of the install's engine from dev (a package rebuild, a
future install.ps1 sync, 0072's direction) would drop `-mcpu=<build cpu>`: -O2 znver4 vs O1 fma was 1% low 71 -> 78 in 2026-12-09
measurements. Fix: bring e2a10ba's `zig_opt()` / `build_cpu()` (and the flags stamp) into dev, checked against the installed
engine (`git diff` of the function against `F:\Games\XB\app\engine\xc1de_setup.py`); note 0079's findings in comments:
`XC1DE_ZIG_OPT=O3` is a no-op under zig (real -O3 needs `-Xclang -O3`, measured no faster); `XC1DE_ZIG_LEAN`
(`-fomit-frame-pointer`) is -2..3 % lifted CPU at the noise floor and costs sampler names (0079). Whether to turn LEAN on at the
next re-lift is the user's call. Also check what else the installed engine has that dev lacks (diff the whole file).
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
- 2026-12-16 04:13: new
- 2026-12-16 04:13: status new -> triaged
- 2026-12-16 04:14: status triaged -> in-progress; branch  -> feature/setup-opt
