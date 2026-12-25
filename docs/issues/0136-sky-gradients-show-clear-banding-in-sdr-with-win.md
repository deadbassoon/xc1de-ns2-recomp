---
id: 0136
title: Sky gradients show clear banding in SDR with Windows Auto HDR, and probably with the game's HDR on
type: bug
status: in-progress
severity: S3
area: gfx
found_in: dev@7dcdf92
branch: feature/hdr-banding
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
Smooth gradients, the sky most of all, show clear steps (bands). The user sees it with the game in SDR and Windows Auto HDR on, and believes it also happens with the game's own HDR on
(user report 2026-12-24). The two cases take different paths through the runtime, so they may need different fixes.

## Repro
1. Load the fixture `satorl-sky-banding` (Satorl Marsh; the user's save slot 3 of 2026-12-24 15:16). Half the picture is smooth sky; do not move.
2. SDR case: `[hdr] mode = off`, Windows Auto HDR on for the game. Look at the sky.
3. HDR case: Windows HDR on, `[hdr] mode = on`. Look at the same sky.

## Expected / Actual
- Expected: the sky is a smooth gradient.
- Actual: SDR with Auto HDR: clear bands (seen by the user). Game HDR: bands too, as far as the user remembers; not checked on this save.

## Evidence
From the code and old logs only: the user was playing, so nothing was run and no picture was measured.

- SDR: the window texture's 8-bit bytes are copied to the 8-bit swapchain unchanged (`runtime/src/gfx/nvn/nvn_present.cpp`, "The SDR path copies the bytes unchanged"; the user's log
  play-1798135677: `format 44 ... (sdr8)`). There is no dithering on this path: `[hdr] deband` acts in the HDR modes only (`mode >= 2`, `runtime/scripts/gen_extras_shaders.py:154`).
  Auto HDR then stretches that 8-bit picture outside the game.
- Game HDR: it is no longer only the SDR picture stretched. With `[hdr] keep_highlights` (default on) the tone map gets an HDR variant (`extras/hdr_nvn.cpp:43`), and the upscaler's output
  and the window become float16 (`api_dlss_replay.cpp:839`, `nvn_replay.cpp:1225`). The user's last sessions with HDR on (2026-12-16, e.g. play-1797484167) and run
  virtual-display 20261224-091534 log `window texture RGBA8 is display-referred float16 with the game's highlights`; the first frames still take the old, stretched path.
- So if this save still bands with the game's HDR on, the steps come from before the window, or the noise of `[hdr] deband` (on in the user's settings) does not hide them. Open.

- The user, 2026-12-24 evening: "banding is slightly better maybe with hdr on, but still present"; wants the present HDR implementation investigated for improvements. Which HDR that was is not known:
  neither of the day's sessions (play-1798135677, play-1798166221) had the game's own HDR on (`HDR: mode 0`, every swapchain sdr8, `controls.ini` `[hdr] mode = off`, and turning it on needs a restart,
  `play_ui.cpp:1318`). It may have been Windows HDR with Auto HDR (`AutoHDREnable=1`) or an older session.

Scope (the user, 2026-12-24): the banding in SDR and in the game's HDR, and what would make the HDR implementation better. Questions beyond the three below:
- Does the game have an HDR output of its own on the Switch 2, and does it reach us? `[hdr] mode = native` (`extras_state.cpp:218`, `vk_renderer.cpp:339,374,416`; F1 offers it only when the game declares
  its levels, `play_ui.cpp:1317`) uses what the game declares. Does XC1 DE NS2 declare anything, or can it be made to? The user suspects we put HDR on the SDR output instead of getting it from the game.
- What does the patched tone map (`hdr_tonemap_patch`, `spirv_hdr_tonemap_scene`) keep and lose against the scene buffer it reads: buffer format, the grading volume's size and format, where it goes back to the game's curve?
- Which targets between the scene and the window are still 8-bit (or 10/11-bit) with HDR on?
- Result wanted: a ranked list of improvements (what, gain, cost, risk), SDR and HDR apart, each with its evidence.

Runs: the DLL in the main checkout's `build\rt` is dev's code (same bytes as the install), so `agent-run.ps1 -Build C:\Users\user\source\xc1de-ns2-recomp\build\rt` needs no build. `-Hdr` for HDR runs, with
`[hdr] peak_nits=1015` and `paper_white_nits=240` (the user's screen). Runs with a window go together (one virtual display). Another investigation (0137) shares the game lock: use `-Wait`.

To find out, with the fixture:
1. HDR run: is the sky stepped in the float window itself (count the distinct values along a column of sky), and in which pass do the steps first appear?
2. SDR run: are the bands exactly one 8-bit code apart (the limit of 8 bits), or wider (steps made earlier)?
3. If they are one code apart: try the HDR path's float16 targets in SDR as well, with dithering at the last write to 8 bits. Noise added to a picture that is already 8-bit only masks the steps.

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
- 2026-12-24 15:19: new
- 2026-12-24 18:48: status new -> in-progress; branch  -> feature/hdr-banding
