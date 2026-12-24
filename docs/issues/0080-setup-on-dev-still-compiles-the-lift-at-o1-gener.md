---
id: 0080
title: Setup on dev still compiles the lift at -O1 generic: the -O2 + build-CPU change (e2a10ba) never reached dev
type: bug
status: verifying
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
- 2026-12-24: today's Set up log has `zig ... (-mcpu=znver4 -O2)`, but that is **not** the check this issue waits for: the install still runs its own Set up script of
  2026-12-09 (`F:\Games\XB\app\engine\xc1de_setup.py`), 291 lines different from dev's. `install.ps1` copies the hook tables and sources (0072), not this script.

## Root cause
Dev's `tools/setup/xc1de_setup.py` had `-O1` hard-coded in `ZIG_FLAGS` and in the boot-exe link, and `cpu_variant()` only (portable `x86_64+cx16+fma`); e2a10ba's `zig_opt()` / `build_cpu()` never reached dev. Diff against the installed engine also showed dev is otherwise AHEAD (per-flags object cache key replaces the installed `flags.txt` stamp; lean flags; boot_link_current; programs.bin extract), so nothing else is missing from dev.

## Fix
Ported `zig_opt()` (default -O2, `XC1DE_ZIG_OPT`), `native_cpu_name()`, `build_cpu()` (znver4 etc., `XC1DE_ZIG_CPU`) into dev's setup; compile flags now `-mcpu=<build_cpu> -O2` (in dev's flag-hashed object cache key, so no flags.txt needed), the boot-exe link uses the same, the link hash payload carries `opt`, the log line prints cpu and opt. Comments record 0079: O3 is a no-op under zig; XC1DE_ZIG_LEAN stays OFF by default (user decision, open: turn on at next re-lift?).

## Regression check
No game run. Dry check (installed zig, nothing written to the install): `build_cpu()` -> `znver4`, `zig_opt()` -> `-O2` (`-O3` with XC1DE_ZIG_OPT=O3); `zig c++ <ZIG_FLAGS + -mcpu + opt> -### -c work/t0080.cpp` shows `-O2` and `-target-cpu`. Before: dev emitted `-mcpu=x86_64+cx16+fma -O1`. `tools\ci\check.ps1` ok. Not exercised: a real re-lift (forbidden here); the object cache key changes with the flags, so the next Set up recompiles all objects once.

## Diagnostics added
None.

## Verify steps
1. Nothing to verify in game until a package/engine refresh from dev; then the Set up log line should read `zig ... (-mcpu=znver4 -O2)`.

## History
- 2026-12-16 04:13: new
- 2026-12-16 04:13: status new -> triaged
- 2026-12-16 04:14: status triaged -> in-progress; branch  -> feature/setup-opt
- 2026-12-16: fix committed; open decision for user: XC1DE_ZIG_LEAN stays off by default.
- 2026-12-16 04:15: status in-progress -> fix-ready
- 2026-12-17 15:07: status fix-ready -> verifying
- 2026-12-17: Issue review: fix-ready -> verifying (merged, installed); dry-checked only, real check at the next Set up.
- 2026-12-24: stays verifying until the installed Set up script comes from dev; whether `install.ps1` should copy it too is open.
