---
id: 0068
title: DLSS mode follows the input size, not the render quality: stuck in Performance after Load Game
type: bug
status: new
severity: S3
area: gfx
found_in: HEAD@62b3b51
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
- 2026-12-15, scripted (title 25 frames, Load Game, B, 50 frames), DLSS 4K HDR, frames with lines after backing out:
  main 5b7e938 13/50, dev 19a74e9 14/50, both on preset `default`; 6d1ba21 10/50 on `default`, 0/50 on `K`, 0/50 on
  `default` with a throwaway patch that re-picks DLAA; main d566fdf + #19 (87e1ab6) 0/50 on `default`.
- dev had the top-rung hold (0035) active and still switched, so the hold does not cover this.
- The user had not seen it before because their settings have `preset = K`.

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
- 2026-12-15 18:13: new
