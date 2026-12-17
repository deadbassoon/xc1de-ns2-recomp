---
id: 0013
title: UI still stepped above 60 fps in the battle HUD
type: bug
status: triaged
severity: S3
area: ui
found_in: dev@8a37830
branch: feature/xc1de-ui-fps
plan: docs/plans/xc1de-ui-fps.md
reports: []
soak:
---

## Summary
`[xc1de] ui_lerp` (on by default since ui-lerp-default) smooths most menu fades and slides at 90/120 fps, but parts of
the battle HUD still step at 30 Hz (or 15 Hz): the left end of the party gauge, the battle palette's selected art
(yellow ring). About 21 node draws a frame (up to ~53 in battle) reach none of the eight interpolated `+0x50` paths.
Parked 2026-12-10: reopen when stepped UI bothers in play.

## Repro
1. 120 fps, enter a battle, watch the art palette's selection ring and the party gauge.

## Expected / Actual
- Expected: smooth at the rendered frame rate, like the menus.
- Actual: visible 30 Hz steps.

## Evidence
Plan "Next" item 1: A/B footage `caps\uiab.mkv`, `play-1796931539.log`; `uicap.py cadence` share of 30 Hz steps ON 5.6%
vs OFF 14.5%; still-stepped cells top-left (party gauge; the FPS overlay is host UI) and bottom centre (palette).

## Root cause
Partly known: those nodes are drawn through paths outside the eight `+0x50` sites the lerp wraps.

## Fix
Plan's next step: log screen position (matrix tx/ty) of stepped nodes and the vtables of the node draws that bypass
the `+0x50`s, in battle with the palette up and a timed-B party gauge prompt.

## Regression check
`uicap.py cadence` on a battle clip: share of 3-5 frame gaps in the palette/gauge cells with the lerp on, before vs
after (manual-checklist ui row until tier 3 can drive a battle).

## Diagnostics added
- `[xc1de] ui_probe` (debug key): per-second counts and node traces (plan "Next" item 2).

## Verify steps
1. In battle at 120 fps, flip `ui_lerp` with the dev panel's A/B pin (0005) or F10 in debug mode: the palette ring and
   the gauge move smoothly with it on.

## History
- 2026-12-10: ui_lerp merged into dev and parked; battle HUD listed as to-do
- 2026-12-11 10:50: converted to an issue (triaged)
- 2026-12-17: Issue review: branch feature/xc1de-ui-fps predates the 0028 realign, merge state not comparable; parked in effect (plan: ui_lerp on, battle HUD still stepped).
