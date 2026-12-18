---
id: 0043
title: agent-run -Capture: a WGC window-capture helper to reproduce capture-induced present stalls
type: chore
status: triaged
severity: S3
area: tooling
found_in: dev@ec43153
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
Issue 0038 showed that a Windows.Graphics.Capture (WGC) window capture of the game window (GSM's OBS, 3840x2160 at 30 fps,
replay buffer) makes the compositor hold our swapchain images for 50-75 ms at a time (200-300 frames over 2x the median
per 90 s on the title screen, 1% low ~25-37). Today that only reproduces when the user's GSM/OBS happens to be running, so
the 0038 regression check (`[gfx] present_decouple` off vs on) is manual and nothing gives a clean, repeatable condition.
Wanted: a tiny helper in tools/dev (WGC on the game window by its HWND / title, 30 fps frame pool with a copy per frame like
OBS, no encode or an optional cheap one), started and stopped by `agent-run.ps1 -Capture` around the run, and recorded in
`summary.json` (`capture: wgc`). Also an agent-run guard that notes in `summary.json` when an external OBS/GSM capture is
attached (obs64 running), so perf numbers taken under a capture are labelled as such.

## Repro
1. Today (manual): start GSM (its OBS has a WGC Window Capture of the XC1 DE window), then `agent-run.ps1 -Seconds 110`:
   the `hitch:` windows of 15-105 s show 200+ frames over 2x the median (0038: 212-308 per ~90 s, 1% low 26-37, at
   ec43153). Without any capture: 3, 1% low 107.
2. Done when: with GSM/OBS closed, `agent-run.ps1 -Seconds 110 -Capture` gives the stall numbers of step 1 (pass
   threshold from 0038: over 2x median >= 200 per ~90 s; a run without `-Capture` stays clean), `summary.json` carries
   `capture: wgc`; and a run with obs64 running (no `-Capture`) carries `external_capture: ["obs64"]` and a warning line.

## Expected / Actual
- Expected: `agent-run.ps1 -Seconds 110 -Capture` reproduces the 0038 stall pattern without any user software, and
  every summary says whether an outside capture was attached.
- Actual: no such switch; the reproduction depends on the user's OBS, and runs taken while it captures are not labelled.

## Evidence
- agent-run entry points (`tools/dev/agent-run.ps1`): params :30-46 (add `[switch]$Capture`, maybe `-CaptureEncode`);
  game start :271 (`[Diagnostics.Process]::Start`), wait / kill :274-276 (start the helper once the window exists: HWND
  from `$p.Id`, class `SDL_app`; stop it after the wait, before the log is read); summary :347-352 (add `capture` and
  `external_capture` from `Get-Process obs64, obs32, GameSentenceMiner`).
- Helper: C++/WinRT console exe (the Windows SDK 10.0.22000 here ships the cppwinrt headers; MSVC env from
  `third_party/fefw-recomp/runtime/scripts/env.cmd`) or C#. `IGraphicsCaptureItemInterop::CreateForWindow(hwnd)`,
  `Direct3D11CaptureFramePool::CreateFreeThreaded` (B8G8R8A8, 2 buffers), `IsCursorCaptureEnabled=false`,
  `IsBorderRequired=false`, a CopyResource of each frame into a staging texture like OBS, frames taken at 30 fps;
  exits when stdin closes or the game's pid is gone (never outlives the run). Built by a tools/dev script into `work\`
  (binary not committed); `tools/ci/check.ps1` before review.
- If the helper without encode does not reproduce the stall, the OBS replay-buffer encode is part of the mechanism: say
  so in 0038 and add the optional cheap encode.
- The obs64 guard is independent and useful at once (OBS also contaminates sandbox perf runs): it can land first.
- Related: 0038 (its regression check waits for this; branch feature/tephra-stalls; its text calls this helper "issue
  0040" at the Regression check and in History, renumbered there), 0010 (perf outputs), 0014 (perf next steps), 0031.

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
- 2026-12-14 00:27: new
- 2026-12-14 02:07: status new -> triaged; severity S3 -> S3; area tooling -> tooling
- 2026-12-14 02:10: triaged (xc1de-triage): no duplicate (0038 proposed it; nothing in tools/ does WGC yet). S3 tooling: it gates 0038's (S2) regression check and labels perf runs taken under the user's OBS. Done-when written in Repro; entry points in agent-run.ps1 named. No run needed for triage.
- next: fix (xc1de-feature: the obs64 guard in summary.json first, then the WGC helper + `-Capture`; prove it with one `-Seconds 110 -Capture` run vs one without, numbers into 0038's Regression check).
- 2026-12-17: the obs64 guard (`external_capture` in summary.json, a warning line) landed on feature/agent-run-hardening with 0062/0092; the WGC helper (`-Capture`) is still open here.
