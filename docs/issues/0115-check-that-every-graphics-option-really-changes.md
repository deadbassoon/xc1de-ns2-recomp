---
id: 0115
title: Check that every graphics option really changes the picture
type: bug
status: verifying
severity: S2
area: gfx
found_in: dev@3a56b98
branch: feature/gfx-options-check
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
The user reports (2026-12-23) that some graphics options in the debug menu do not work, reflections for example. Check every option (F1 and dev panel) for a real change in the picture, at boot and live, and fix or drop the ones without one.

## Repro
1. Set any of ambient occlusion, reflections, bloom, light shafts, cloud shadows to off, restart: the picture is as before.
2. F1 / dev panel, reflections off during play: the picture is as before.

## Expected / Actual
- Expected: each listed option changes the picture as its text says, live or after a restart, and a saved one is still in force after a restart.
- Actual: no saved one survived a restart, and reflections, the game's anti-aliasing and full-resolution effects did nothing at all.

## Evidence
All in headless runs at a standstill; pictures compared with `tools/test/compare.py` (changed blocks), GPU passes with `tools/test/trace_diff.py`.
"Control" is the same state twice in one run.

| option | live | after a restart | result |
|---|---|---|---|
| shadow resolution | 4x: 4.78 % | own runtime setting | works |
| ambient occlusion | 5 passes go, 14.19 % | was ignored, now arrives | works |
| bloom | about 10 passes go, 6.73 % | was ignored, now arrives | works |
| reflections | was dead; now 3 passes go and come back, 3.18 % and 3.93 % (control 1.06 %), on the lake only | was ignored, now off from the start | fixed |
| grass distance | log: x1 -> x4 -> x1 applied; picture test inconclusive (camera moved, control 18.86 %) | not touched | as the user verified on 2026-12-13 |
| light shafts | not confirmed | setting now arrives | stays hidden: no scene with shafts found |
| cloud shadows | restart only | setting now arrives | stays hidden: no area with a cloud texture found |
| game's anti-aliasing | no pass and no picture change, with any upscaler | same | removed |
| full-resolution effects | 0.10 % (control 0.14 %) | setting arrives, targets stay 640x360 | removed; issue 0118 |

- Saved, then changed in play (run 20261223-120041, the three saved as off in nxrt.ini): 268 passes from the start; switched on: 286, the new ones are
  exactly those of reflections (3), ambient occlusion (5) and bloom (10); switched off again: 268. Picture 18.86 %, control 2.77 %.
- Places tried for light shafts and cloud textures: Gaur Plain (night, 10:08), the Colony 9 lakeside (night; 17:10 to 17:51 in two directions). Any save in
  a place where they are known to show on the console settles both.
- Files, offsets and the functions that read each switch: [docs/re/render-settings.md](../re/render-settings.md).
- Runs (`F:\Games\XB\work\sandbox\gfx-options-check\runs`): 20261223-110519 (reflections), -113626 (settings after a restart), -113717 and -114246
  (effects resolution), -114655 (evening in Colony 9).

## Root cause
1. Saved settings: the game reads `lib_nx.ini` from the Switch 2 add-on's RomFS; our rewritten copy was laid over the base game's only (`gfx_ns2.cpp`
   section 1, `fs_romfs.cpp` `apply_mods`). Live changes of ambient occlusion and bloom worked, so it looked as if only some options failed.
2. Reflections: the renderer's frame function (`main+0x67a2c0`) writes 1 into the switch every frame, after our live write.
3. Game's anti-aliasing: the main view always takes the game's DLSS path, which the game turns on again every frame (`main+0x6edb20`).
4. Full-resolution effects: `TransReduction` picks the buffer the effects use, not its size.

## Fix
1. `fsapi::add_aoc_overlay`: a generated layer over the add-on's RomFS that only replaces files it has; `gfx_ns2.cpp` rewrites both copies.
2. An entry hook on "are reflections drawn for this view" (`main+0x70b5d0`) answers no while the option is off. **New hook site: needs a re-lift**
   (install.ps1 / Set up does it); an exe without it keeps reflections on and logs a warning at the first area load or change.
3. 4. `post_aa` and `transparency_res` removed from the F1 page, the launcher and the settings; an old value in nxrt.ini is ignored.
5. Reflections are listed on the F1 page and in the launcher (`kGfxVerified`, `UNVERIFIED`).

## Regression check
- Unit: `romfs_generated_layer_over_add_on` (the add-on layer replaces, adds nothing, leaves the base alone), `a_scripted_config_reaches_the_config_sink`,
  `an_old_status_file_is_removed_at_the_start` (this one shown to fail without its fix; the other two test new functions).
- In game: `tests/tt/live_slot.tt` with `tools/test/live.py`, `compare.py` and `trace_diff.py` (docs/DIAGNOSTICS.md, "Does a setting change the picture").
- **User, 2026-12-24, installed dev 7dcdf92 after Set up: reflections work, seen in Satorl Marsh** (`ma0501`). The play log agrees: off, on, off, on between 204 and 227 s
  (`work\logs\play-1798135677.log`), no error line.

## Diagnostics added
- Kept: `agent-run.ps1 -SetIni sec.key=v` (a saved setting; `-Set` goes through the environment, which also beats a change made in play).
- Kept as tools: `tools/test/compare.py`, `trace_diff.py`, `live.py`, `tests/tt/{live_slot,live_slot1,gfx_option_0115}.tt`; a scripted `@config` now also
  reports to `option_saved`.
- Kept: `[gfx] headless_size = window` (a headless run draws at the size a window would have; `agent-run.ps1 -Headless` sets it, so its
  pictures and GPU numbers are at 3840x2160 from here on, not comparable with older headless runs at 1280x720).
- Removed: a file-open probe in `fs_romfs.cpp`.

## Verify steps
1. DONE 2026-12-24 (user, Satorl Marsh). After the install (it re-lifts once): F1 > Advanced graphics, stand at the Colony 9 lake, reflections off: the mirror image on the water goes; on: it is back.
2. Turn bloom off, quit, start again: bloom is still off (no glow around bright lights and the sky).

## History
- 2026-12-23 10:40: new
- 2026-12-23 10:43: status new -> in-progress; severity S3 -> S2; area  -> gfx; branch  -> feature/gfx-options-check
- 2026-12-23 12:25: status in-progress -> fix-ready
- 2026-12-24 10:04: status fix-ready -> verifying
- 2026-12-24: verify step 1 passed (user). Step 2, a setting that survives a restart, is still to be tried by the user; they expect it to work. Light shafts and cloud shadows continue in 0134.
