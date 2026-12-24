---
id: 0067
title: Pre-PR render check, tiered by what the change can affect
type: chore
status: new
severity: S3
area: tooling
found_in: pr/xc1de-remove-xc2-code-r2@b611898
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
A command (`pr-check`) run before opening an upstream PR: it builds the branch and upstream main, runs both on the
same stock settings, samples frames and fails on a rendering difference from main. How much it runs depends on what the
change can affect.

| Level | For | Runs (each on main and on the branch) |
|---|---|---|
| none | docs, launcher UI, tooling, tests | nothing |
| quick | game-side code with no expected path to the picture (input, saves, pure refactors) | DLSS, 4K fullscreen |
| upscaler | changes that can affect one upscaler (e.g. DLSS only) | that upscaler, 1080p and 4K fullscreen |
| full | shared renderer work: `gfx/`, shaders, HDR, resolution, pacing, or any `nvn`/`gfx`/`dlss`/`upscale` key or default, wherever it is set | TAAU, DLSS, FSR, each at 1080p and 4K fullscreen |

The level is suggested from the diff and printed with its reason; raising it is free, lowering it needs a stated reason.

**First task:** find out which changes actually interact with the upscalers (which files, keys, defaults and game-side
hooks reach each one, and which paths are shared), and derive the flagging rules from that instead of from path guesses.
Leads: render size and the dynamic-resolution lock (upstream PR #16), `auto_mip_bias`, jitter and motion vectors, the HDR
float16 promotion of the upscaler's output, `[nvn]` launch defaults (`mirror_capture`, `present_ahead`,
`early_fragment_tests`), frame pacing. Note that a path-only rule is not enough: the `[nvn]` defaults fix only touches
`xc1de_boot.cpp`.

## Repro
1.

## Expected / Actual
- Still to design: a loaded-save scene besides the title screen, sample counts per run, a contact sheet per config for a human look.
- Expected:
- Actual:

## Evidence
- 2026-12-15: flashing, evenly spaced horizontal black lines on the title screen (DLSS, 4K borderless, HDR on, stock
  settings otherwise) on `pr/xc1de-remove-xc2-code-r2` @ b611898. Build, 60 s smoke (0 errors, 60 fps) and log checks had
  all passed; the user found it by hand. Possibly upstream issue #1; cause not established when this was filed.
- The artifact is intermittent (first captures: 1 of 8 frames, then 2 of 27), so a single screenshot is not a check: compare rates.
- 2026-12-23: upstream measured our PR #18 costing 4 to 5 fps on an RTX 2000 Ada laptop, while this PC sat at the 60 fps cap and showed nothing. Frame rate here is not evidence of "no cost":
  report GPU time and CPU busy per frame, or lift the cap.
- Agreed (plan of 2026-12-23): upstream main and the branch on the same scenes; TAAU, DLSS and FSR at 1080p and 4K when shared rendering changes; the result goes into the pull request with a
  list of what was not tested.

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
- 2026-12-15 15:39: new
- 2026-12-17: Issue review: overlaps 0007 (golden images) and 0091 (frame strip); treat as a tier of 0007 rather than a separate tool.
- 2026-12-24: approved plan details added; comes after 0007.
