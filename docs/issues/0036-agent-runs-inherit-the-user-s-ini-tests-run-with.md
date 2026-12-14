---
id: 0036
title: Agent runs inherit the user's ini: tests run with unintended settings
type: chore
status: resolved
severity: S3
area: tooling
found_in: next@70be97c
branch: feature/sandbox-ini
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
agent-run.ps1 copied the install nxrt.ini (DLSS, 4K, fps=120, Japanese, user tuning) into every sandbox, so smoke and perf runs measured the user's settings.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence

## Root cause
agent-run.ps1 (Copy-Item of the install nxrt.ini into the sandbox) inherited all user keys.
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
Decided fix (main session), implemented: the sandbox ini is `tests/ini/reference.ini` (the test machine's setup: 4K, DLSS K, upscale block, nvn block, Japanese, directinput=false, fps=120; no feature options, no paths), `-UserIni` keeps the install's. Keys of the ini, -Set and -Unset are checked against config/keys.tsv (`Get-KnownKeys` in common.ps1): unknown refuses the run (-UserIni: warning listing them). summary.json: `ini` (reference/user), `ini_keys`, `settings` (key -> "value (source: ini / -Set / launch.env / agent-run)"): the runtime's config dump (written once at startup, so it lacks keys read later by xc1de features) plus the ini's keys it did not list. install.ps1 warns (never edits) about nxrt.ini keys the runtime no longer knows. Docs: TESTING.md, INVARIANTS.md, xc1de-feature / investigator agent files. Not done: a second runtime dump after startup (would make `settings` exact; needs a DLL change).

## Regression check
- Before (old script, user ini copied in): `F:\Games\XB\work\sandbox\sandbox-ini\runs\20261213-202514`: sandbox ini = the user's 39 keys; no key check, no `settings`.
- After: `-Set xc1de.no_such_key=1` refuses ("unknown keys (not in config/keys.tsv): -Set xc1de.no_such_key"), no game started.
- After, default run `...\runs\20261213-203710\summary.json`: PASS, ini=reference, settings has dlss.upscaler=dlss, xc1de.fps=120 and no xc1de.grass_distance.
- After, `-UserIni` `...\runs\20261213-203800\summary.json`: PASS, ini=user, settings has xc1de.grass_distance = 4 (ini); warning: unknown xc1de.draw_distance.

## Diagnostics added
none (summary.json fields ini, ini_keys are permanent).
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1. Nothing in game; run `tools\dev\agent-run.ps1 -Seconds 45` and see ini = reference and a `settings` list in summary.json.

## History
- 2026-12-13 20:23: new
- 2026-12-13 20:23: status new -> in-progress; branch  -> feature/sandbox-ini
- 2026-12-13 20:32: implemented on feature/sandbox-ini (runs used main build\rt DLL: script-only change)
- 2026-12-13 20:32: status in-progress -> fix-ready
- 2026-12-13 20:39: reworked to the decided fix (reference.ini, key checks, settings, install warning, docs); dev merged
- review fixes: `settings` now built by the runtime's precedence (ini < launch.env < agent-run env < -Set; env over ini confirmed at RT config.cpp lookup_raw), env names mapped back through keys.tsv (Get-KeyEnvMap), sectionless keys use the bare key (Join-KeyId). Proof: `-Set dlss.preset=J,xc1de.grass_distance=2` run F:\Games\XB\work\sandbox\sandbox-ini\runs\20261213-204236: settings dlss.preset = J (-Set), xc1de.grass_distance = 2 (-Set); Join-KeyId '' LOG -> "log"; check.ps1 ok.
- 2026-12-13 20:44: status fix-ready -> resolved
