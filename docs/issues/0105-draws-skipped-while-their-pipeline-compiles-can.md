---
id: 0105
title: Draws skipped while their pipeline compiles can lose a one-shot bake (xc3 pipe_skip)
type: bug
status: resolved
severity: S3
area: gfx
found_in: dev@3fb1287
branch: feature/pipe-defer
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
With `[nvn] gpl_async` (default on), a draw whose pipeline is to be linked from shader parts still compiling on the background
threads is skipped and the next draw asks again (nvn_pipeline.cpp ~1418, `if (pending && !later) return VK_NULL_HANDLE`). For a
target drawn every frame that is one missing frame; for a one-shot bake (a render-to-texture drawn once: a portrait, a map tile, a
baked LUT) the result is lost until the game draws it again, which may be never. XC3 NS2 fixed this as `[nvn] pipe_skip`
(MorpheusCode117/xc3-ns2-recomp 3363b3e): a skip only when every target of the pass was drawn in the last 2 frames or is a main
target; anything else compiles at the draw. Found while evaluating 0099.

## Repro
1. Not seen as a picture yet. The counter: `nvn.gpl: libraries ahead: ... draws deferred N for M parts` in a play log.

## Expected / Actual
- Expected:
- Actual:

## Evidence
- [measured] the user's last 12 play logs (F:\Games\XB\work\logs): 0 deferred draws in 10, **24 for 22 parts** (play-1797578681)
  and **48 for 23** (play-1797573820), 1-2 draws at a time from 150 s to 66 min into the session. Warm-cache sandbox runs: 0.
- [unknown] which targets those draws had. Next: a debug probe (`[nvn] defer_log`) naming each deferred draw's targets and how many
  frames ago each was last drawn, then a cold-cache sandbox run (`nvn.pipeline_keys`/`pipeline_cache` pointed at new files) to see
  whether any deferred draw goes to a target that is not redrawn (a bake). Port pipe_skip only if one does.
- [measured] cold cache, Colony 9 route (`-DebugMode -Save film-0027 -Script perf_rotate.tt -Seconds 260 -Set
  nvn.pipeline_keys=cold_keys.bin,nvn.pipeline_cache=cold_cache.bin,nvn.defer_log=1000`), sandbox pipe-defer:
  - run 20261218-002205: 575 draws deferred for 494 parts; 454 had every target drawn <= 2 presents before, 121 did not
    (G-buffer and 640x360 masks on their first frame, the 4K output at present 4, **the 512x256 toon ramps t174-t177 at present 12**,
    a 320x180 RGBA8, a 128x128 R16F).
  - run 20261218-002608 (+ targets): all 86 never-drawn targets of skipped draws are drawn later (0-10 presents), by some draw.
  - run 20261218-002956 (+ the draw itself, "vs fs first-target"): 448 distinct skipped draws, 441 ran later, **7 never ran**:
    vs df27da1c fs c5f53ada into t174 RGBA8 512x256 (the toon ramp bake, present 12), vs df27da1c fs 3af7de64 into a 640x360
    R11G11B10F (present 13), the 4K output at present 4, two RGBA16F 640x360 at presents 817/818 and one at 9295, a 1280x720 depth
    at 11163. Six more ran only 2700-10000 presents later.

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->
nvn_pipeline.cpp `graphics_pipeline`: with gpl_async, a key whose parts are still compiling returns VK_NULL_HANDLE (`pending && !later`)
and the replay drops the draw (nvn_replay.cpp `if (!g_pipe) return false`), whatever the target. A draw the game issues once (a bake
into a texture it keeps) is lost: measured above for the toon ramp at boot on a cold cache; in play, new areas' pipelines (the
user's 24 / 48 deferred draws) can hit the same case.

## Fix
feature/pipe-defer (c3e2155, review fixes 00e2138): `[nvn] pipe_skip = recent` (default) | `all` (the old behaviour) | `never`, as xc3's. `Texture::drawn_present`
(nvn_core.h) holds 1 + the present a draw last wrote it; `pipe_may_defer()` (nvn_replay.cpp) allows the skip only when every colour
target and the depth target were drawn in the last 2 presents, else `graphics_pipeline(key, layout, false)` passes no `pending` to
`gpl_link`, which compiles the missing parts at the draw. Not ported from 3363b3e: building tessellation / no-fragment keys on the
background threads (ours build those whole at the draw already) and the "main target" exception (a main target is drawn every frame,
so it is recent anyway except on its first frame, where compiling at the draw costs a boot frame).

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->
The cold-cache run above with `nvn.defer_log=1000`, then the skipped draws without a later `ran` line counted from the log:
- before (`pipe_skip` absent = all), run 20261218-002956: **7 never ran**, 121 skipped draws with a target not drawn <= 2 presents before.
- after (c3e2155, default recent), run 20261218-003441: **0 never ran**, 0 never-drawn targets in skipped draws; 406 skipped draws
  (every target recent), all ran later (0-2 presents for 400; 6 occasional effects into every-frame targets later). Cost: parts
  compiled at the draw 176 (9.2 ms in all) against 161 (0.8 ms): 8.4 ms over a cold session. PASS, 0 errors.
- after the review fixes (00e2138: recency from earlier presents only; plain 2D one-layer level-0 targets only; only targets the draw
  writes; the pending bucket entry links when it may not defer), run 20261218-004351: 270 skipped draws, all into targets drawn the
  present before; 267 ran later (0-2 presents for 264); **3 never ran, all into the G-buffer / its depth (1280x720, rebuilt every
  frame)** at presents 11069-16276: occasional scene draws that did not come back before the run ended, one frame missing, nothing
  kept. Parts compiled at the draw 179 (10.2 ms). Warm cutscene smoke (`-UserIni -Save cutscene-glitch`, run 20261218-004651):
  PASS, 0 errors, 0 draws deferred, 0 parts at the draw. Unit tests 171/171 (c3e2155). Review (/code-review): 3 findings, all fixed in 00e2138.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->
- `[nvn] defer_log = N` (debug key, kDebugKeys, key-docs): promoted; it is the regression check's measurement. Lines
  `nvn.replay: defer_log: present P: draw skipped while its pipeline links: ...`, `... texture T drawn, N presents after ...`,
  `... draw VS FS tN ran, N presents after it was skipped`. Off: one static int compare per draw.

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1. Nothing to see on a warm cache: play as usual; the log's `draws deferred N` stays small and no new stutter appears when entering
   a new area (a bake now compiles at the draw: a few ms once).

## History
- 2026-12-18 00:18: new
- 2026-12-18 00:50 (main session): probe, cold-cache runs, fix (`[nvn] pipe_skip = recent`), review fixed, fix-ready.
- 2026-12-18 06:26: status fix-ready -> verifying
- 2026-12-18 15:00 (main session): user's play log play-1797632952 (dev @ eb9897d): `draws deferred` 0 in 57 of 80 lines, at most 8; no hitch over 50 ms after 14:40 (8 in the session, all at boot or the first loads). Log check passes; resolving is the user's.
- 2026-12-18 15:06: status verifying -> resolved
