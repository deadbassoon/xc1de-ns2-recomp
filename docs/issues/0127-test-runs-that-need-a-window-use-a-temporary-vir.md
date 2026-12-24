---
id: 0127
title: Test runs that need a window use a temporary virtual display
type: feature
status: resolved
severity: S3
area: tooling
found_in: dev@3a56b98
branch: feature/virtual-display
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
Runs without a window (0116) do not cover the swapchain, HDR, frame generation or frame rates. Those runs opened a window on the user's screen and took the focus. Put it on a virtual
display that exists only for the tests. The user (2026-12-24): HDR has to work on it, and runs that need it are batched instead of making and removing it each time.

## Repro
1. Before: `agent-run.ps1 -Window` covers the primary screen for the whole run.

## Expected / Actual
- Expected: nothing on the real screens, no change of the keyboard focus, the display layout as before afterwards.
- Actual (before): a borderless window over the primary screen.

## Evidence
- The SudoVDA driver that Apollo installs has a public interface (add, remove, ping; protocol 0.2.1 here); no administrator rights are needed.
- The window appeared on the primary screen for 4 s before `[display] monitor` moved it (run 20261224-085052).
- **Adding the display switched on a real one:** Windows brought back a layout with the user's TV (connected, normally not in use; 3840x2160, 60 Hz) on. While it was on, vsync runs
  were capped at 60 fps on both the installed build and dev although the virtual display measured 120 Hz (runs 20261224-090205, -090625, -091014, -091056), and both builds had
  50-150 ms stalls about every 5 s with nothing tracked (-091630, -091941). With the TV kept off neither came back (-092732, -093036).
- HDR: with Windows HDR on for the virtual display, the NVIDIA driver lists no HDR format for a window there, so the game stayed SDR (run 20261224-094440). The first HDR run
  (20261224-091534) proved nothing about it: its window opened on the user's HDR screen, which is where the game asked. Asked for HDR10 anyway, the driver makes the swapchain.
- The virtual display reports a peak of 3806 nits (the user's screen 1015): give `[hdr] peak_nits` in a run that compares HDR pictures.
- Not covered: a real screen's vsync, G-Sync, the HDR picture itself; capture by OBS was not tried.

## Root cause
n/a (feature)

## Fix
- `tools/test/virtual_display.py`: one background process owns the display for a batch of runs (`hold` reuses it, `stop` or 5 idle minutes end it). It keeps the real monitors as they were
  when adding and when removing, switches HDR for its own display only, measures the refresh rate, and refuses while a stream has a virtual display.
- `agent-run.ps1`: a run with a window goes there, without the keyboard focus and without vsync; `-Desktop` for a real screen; `-Hdr` also works there.
- `[gfx] window_display`: the window opens on that display at once (`runtime/src/gfx/platform.cpp`).
- `[hdr] assume_offered` (off by default): asks for HDR10 when Windows has HDR on and the driver lists none, back to SDR when refused (`runtime/src/gfx/vk_renderer.cpp`).

## Regression check
- Window: before, 4 s on the primary screen (20261224-085052); after, only ever on the virtual one and never the foreground window (20261224-092632, sampled every 100 ms).
- Monitors: before, the TV was listed as active while the display was up; after, only the user's two and the virtual one, and the same two after `stop`.
- HDR: before, SDR (20261224-094440); after, run 20261224-094907 PASS on `\\.\DISPLAY5` (the virtual one): `wanted output hdr10`, swapchain hdr10. The refusal by a driver is not tested.
- `tools/tests/test_virtual_display.py` (fake driver): 5 tests; the two on a failed Windows query fail on the first version, which could have switched the real monitors off.
- Speed (Gaur Plain cutscene, user's settings, grass x4): installed 3a56b98 115.5-116.0 fps, cut frame 33.8 ms (20261224-092732); dev plus this branch 115.5-116.0 fps, 35.3 ms (-093036).

## Diagnostics added
`[gfx] window_display` and `[hdr] assume_offered` (kept: test runs need them).

## Verify steps
n/a (tooling)

## History
- 2026-12-24 09:03: new
- 2026-12-24 09:34: status new -> in-progress
- 2026-12-24 09:58: status in-progress -> resolved
