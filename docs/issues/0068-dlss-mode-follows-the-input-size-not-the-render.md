---
id: 0068
title: DLSS mode follows the input size, not the render quality: stuck in Performance after Load Game
type: bug
status: resolved
severity: S3
area: gfx
found_in: HEAD@62b3b51
branch: feature/dlss-dlaa-vp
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
The DLSS mode is inferred from the input size, when it should follow the render quality the player chose. At native
quality one trip into Load Game leaves DLSS in Performance mode, on a 4K input, for the rest of the session.

Two parts, in this order:

1. **Tell why the input size changed.** A menu that renders at 1920x1080 and the game's dynamic resolution dropping to
   the 960x540 rung (which reaches DLSS as 1920x1080) look the same today. That rung cannot be locked because it has the
   size and format of the game's half-size effect targets (upstream #15, cause 1). Identify the actual scene render size
   and lock it.
2. **Choose the mode from the render quality setting.** Native means DLAA, including after a menu.

Alternative that skips part 1: keep a DLAA and a Performance instance alive so changing between them costs nothing
(more VRAM).

Not a fix on its own: "re-pick DLAA whenever the input is back at output size". It clears the state, but re-creates DLSS
twice per resolution dip (~30 ms each, upstream #15 / #16).

The visible symptom (black lines from model M on a native input) is worked around separately by upstream PR #19, which
uses model K in Performance mode once the output has seen a native input.

**Open question, may be unrelated:** `present_ahead = 1` produced the same-looking lines on the title screen straight
after boot, before any mode switch, with the preset on `default` (why upstream PR #18 sets it to 0). Run it once with
`[dlss] preset = K` and once on top of #19. If the lines are gone, `present_ahead` can come back on (a performance
feature); if not, it needs its own issue.

## Repro
1. DLSS, 3840x2160, render quality native, `[dlss] preset = default`, without PR #19.
2. Title screen, open Load Game, back out.
3. Log: `DLSS: mode Performance, 1920x1080 -> 3840x2160` on opening, and no `mode DLAA` line after backing out.

## Expected / Actual
- Expected: DLAA again once the menu is closed.
- Actual: Performance mode with a 3840x2160 input until restart (and, on model M, flashing black lines).

## Evidence
- [measured] the user's last 6 play logs (F:\Games\XB\work\logs, render quality native, preset K): every one starts `mode DLAA,
  3840x2160 -> 3840x2160` and switches to `mode Performance, 1920x1080 -> 3840x2160 (input range 1920x1080 .. 3840x2160)` 30-374 s
  in (the Load Game list), with no DLAA line after: the sessions are played in Performance on a native input.
- [measured] dev (sandbox pipe-defer run 20261218-004351, perf_rotate on film-0027): DLAA at 6 s, Performance at 87 s (the load
  list), no return.
- 2026-12-15, scripted (title 25 frames, Load Game, B, 50 frames), DLSS 4K HDR, frames with lines after backing out:
  main 5b7e938 13/50, dev 19a74e9 14/50, both on preset `default`; 6d1ba21 10/50 on `default`, 0/50 on `K`, 0/50 on
  `default` with a throwaway patch that re-picks DLAA; main d566fdf + #19 (87e1ab6) 0/50 on `default`.
- dev had the top-rung hold (0035) active and still switched, so the hold does not cover this.
- The user had not seen it before because their settings have `preset = K`.

## Root cause
The DLSS mode was inferred from the input size alone: a menu rendered at 1920x1080 (Load Game) picked Performance, whose range reaches 1:1, and the native input stayed in it for the session (model M then drew black lines). See Fix for the viewport split (`temporal_dlss.cpp`, `evaluate`).

## Fix
feature/dlss-dlaa-vp (57f1ce7, review fix 5d25618), temporal_dlss.cpp `Dlss::evaluate`: the alternative of the Summary, without part 1.
An input at the output size goes to a DLAA instance on a viewport of its own (base + 2; base is 0, or 1 with DLSS-G); a smaller input to
the searched upscale mode on the base viewport, as before. Both instances stay, so moving between them never re-creates one (~30 ms);
the second one's memory is taken only once an upscale happens. A viewport a frame moves to gets `reset` (its history is stale).
Review finding (a dip around native would reset on every crossing): hysteresis, a native input stays on the upscale viewport while that
mode's range holds it and moves to DLAA after 120 native frames in a row. Log: `DLSS: viewport N (native input, DLAA | upscale), ...`
(first 40 switches). Part 1 (telling a menu from a dynamic-resolution dip) is not needed for this; the `present_ahead` question stays.

## Regression check
perf_rotate on film-0027 (`-DebugMode -UserIni -Save film-0027 -Script tests\tt\perf_rotate.tt -Seconds 260`), the log's DLSS lines:
- before (dev, run pipe-defer 20261218-004351): DLAA 6 s, Performance 87 s, nothing after: **fails**.
- after (5d25618, run dlss-dlaa-vp 20261218-011353): `mode DLAA ... (native input, viewport 2)` 5.7 s; `viewport 0 (upscale), input
  1920x1080` + `mode Performance` 86.1 s (the load list); **`viewport 2 (native input, DLAA)` 100.6 s** (the field, after 120 native
  frames); no other switch through the camera turns. PASS, 0 errors; shots clean.
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
1. Play with DLSS at native quality, go through Load Game (or any menu drawn at 1920x1080) and back into the field.
2. The log has `DLSS: viewport 2 (native input, DLAA)` a second or two after the field is back, and the image is as sharp as at boot.
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-15 18:13: new
- 2026-12-18 01:20 (main session): fix on feature/dlss-dlaa-vp, review finding fixed (hysteresis), regression run passes; fix-ready.
- 2026-12-18 06:26: status fix-ready -> verifying
- 2026-12-18 15:00 (main session): verify step checked in the user's play log play-1797632952 (dev @ eb9897d, 14:29 on): every one of the 9 switches to `viewport 0 (upscale)` at a 1080p loading screen goes back to `viewport 2 (native input, DLAA)` 1.5-13 s later; no session-long Performance. Log check passes; resolving is the user's.
- 2026-12-18 15:06: status verifying -> resolved
- 2026-12-18 (issue 0099 round 2): upstream merged #19 (4b9eea8, K in Performance with native-size input). Not taken on dev: this fix draws a native input with DLAA on its own viewport and `dlss_mode::lm_allowed` keeps L/M off ~1:1 ranges, so #19 has nothing to do. Upstream 4f8ab45 (built-in upscaler when no mode takes the size) is ported onto this logic.
