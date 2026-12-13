---
id: 0021
title: Remove the F2 graphics blink test
type: chore
status: resolved
severity: S4
area: xc1de
found_in: dev@75e561f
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
The debug-mode graphics blink ([xc1de] gfx_blink, F2, on-screen label) toggled one live effect every 2 s for in-place comparison. The dev panel (0005) and F1 cover that now; the user asked for it to be removed (2026-12-11). It was running in every debug session because the install's nxrt.ini still sets gfx_blink = ambient_occlusion.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence

## Root cause
Leftover investigation aid; superseded by the dev panel.

## Fix
Removed the blink thread, F2 hotkey, HUD label callback, the key from kDebugKeys and key-docs (keys.tsv regenerated), and doc mentions. The live-switch code used by F1 stays.

## Regression check
agent-run -DebugMode -Set xc1de.gfx_blink=ambient_occlusion: before (split-boot runs\20261211-143410) 5 "graphics: blink" lines; after (remove-gfx-blink runs\20261211-144012) 0, PASS, 0 errors.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
1. Debug mode on: no "Blinking:" label top left; ambient occlusion steady; F2 does nothing.
2. Optional: delete the `gfx_blink` line and the "[blink session]" note in F:\Games\XB\nxrt.ini (now ignored).

## History
- 2026-12-11 14:41: new
- 2026-12-11 14:42: status fix-ready -> verifying
- 2026-12-11 15:41: status verifying -> resolved
