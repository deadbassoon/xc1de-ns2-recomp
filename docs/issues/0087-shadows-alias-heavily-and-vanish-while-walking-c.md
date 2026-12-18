---
id: 0087
title: Shadows alias heavily and vanish while walking (Colony 9, Armu)
type: bug
status: wontfix
severity: S2
area: gfx
found_in: dev@480e7f8
branch: feature/shadow-alias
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
User, 2026-12-16 ~11:05, installed dev@480e7f8 on defaults (own ini: `[gfx] shadow_scale = 4`, DLSS preset K, 3840x2160, 120 fps):
"still seeing some heavy aliasing and instability in some shadows. It's not the offset issue." Saved in Colony 9 with some Armu on the
right; walking forward shows the aliasing and a shadow disappearing. Related, not assumed the same: 0046 (shadow flicker / alias, the
resolve pass' half-texel terracing at shadow_scale 2/4, fix-ready) and 0061 (forward shaders that sample the cascades directly still use
console-size constants at shadow_scale 2/4, triaged). First split: does it show at `shadow_scale = 1`? Then 0061 vs a cascade / culling
cause (a shadow that vanishes is not aliasing).

## Repro
1. Fixture `shadow-armu-c9` (user's slot 3 = `bfsgame02`, captured 11:1x; slot 1 in the sandbox load menu): load, walk forward toward the
   Armu on the right. `agent-run.ps1 -Save shadow-armu-c9 -UserIni` (the user's shadow_scale 4), then `-Set gfx.shadow_scale=1` for the split.

## Expected / Actual
- Expected:
- Actual:

## Evidence
Investigator, 2026-12-16 afternoon. DLL for every run = the main checkout's `build\rt` (dev@480e7f8 clean, built 10:35 = the
installed one; this branch has no code change against it). Sandbox `work\sandbox\shadow-alias`.
- [measured] User session `work\logs\play-1797447357.log` (10:55-11:09, the sighting): shadow maps made once at 4x, none remade;
  0046's rewrite is live: `tex_scale_floats: patched fs` for a299a459 / 477de85c / d1e33c5f / 3bfd76e9 (108 / 50 / 50 / 68 loads).
  So the resolve's terracing (0046 part 1) is fixed in what the user ran; what is left is elsewhere.
- [read in code] `kShadowResolveRules` (xc1de/src/features/gfx_ns2.cpp:2021) lists those four shaders only (comment at :2017: the forward
  shaders are not listed = issue 0061).
- [measured] Every fragment shader in `F:\Games\XB\shader_cache\spirv` (11829 modules) with a depth-compare sample
  (OpImageSampleDref*/OpImageDrefGather; scratch script over the SPIR-V words): **20**. Four of them (3bfd76e9, 477de85c, d1e33c5f,
  **ef5a50554a300cb9**) have 20 compare taps each; **ef5a5055 is not in the rule list**. spirv-cross: ef5a5055 is a *forward* shader
  (perspective `gl_FragCoord.w`, 7 more samplers, bindings 129-135) whose shadow code is 477de85c's, same `fp_c3` rows: cascade
  matrices `[4..15]`, taps `[16..19]` / `[20..23]` / `[24..27]` for tcb_A / C / E by `sampler2DShadow`. At shadow_scale 4 its taps
  sit half a console texel apart on a 4x map and its matrices keep the +0.5 console texel translation: the terracing and 0.375-texel
  offset that 0046 fixed in the resolve, unfixed for whatever draws with it. The other 16 take 1-3 compare taps (e.g. 525769925600bbd5,
  7db58a4d0cd5863d: tcb_E; 18c1fa553659bb56: tcb_A / tcb_C with constants in `fp_c4_1`; 97609f8637aef66a: tcb_8), layouts not read.
- Run 1 `20261216-143008` (fixture shadow-armu-c9 slot 1, `-UserIni -DebugMode -Set hdr.mode=off`; settings off their defaults
  (summary.json): the user's ini = `gfx.shadow_scale 4`, DLSS K, 3840x2160, `xc1de.fps 120`, grass 4, ...; `hdr.mode off` and
  `debug.enabled 1` from the command line. Started 14:30, the user closed OBS during or just before it: may have been attached; no
  bearing on a picture. PASS, 15537 frames, errors 0. Script: load, then walk forward (`stick left 0 1 for 40`) with a 4K `@shot`
  after each step, 14 steps: Shulk runs from the Commercial District gate toward two Armu at the right railing, 17:04-17:09 game time).
  [measured, by eye on crops of the 4K shots]:
  - **The Armu cast no shadow while Shulk is far from them** (w08, w09: the ground under their legs is lit, other shadows on the same
    ground (lamp post, NPC) are there), **and a full, soft shadow once he is close** (w10 on: dark shapes under and left of them).
    That is a shadow appearing / vanishing with the player's distance, not aliasing.
  - The NPC's and the lamp post's shadows look smooth and continuous in single frames; the steps are 40 frames apart, so nothing
    temporal can be judged from them.
- Runs 2-3 `20261216-143426` (s1) / `144110` (s4): FAIL, freeze at the shot after w06. [measured + read in code] A tooling trap, not
  this issue: 12 `@shot` lines in a row with no frame between them. `screenshot_provider` (RT/src/gfx/play/play.cpp:597-608) runs
  on the render thread at the frame boundary and waits up to 1 s for the earlier request, which only that thread's next end of frame
  takes: 1 s per shot, 12 s > the 10 s watchdog. Put `@sleep 20` (or any frame) between shots.
- Runs 4-5 `20261216-144510` (`gfx.shadow_scale 4`) / `145326` (`gfx.shadow_scale 1`): same script, a burst of 12 shots about 2 frames
  apart with the stick held, then `@shot nvntrace_w11` (a traced frame) with `nvn.trace_compact 2`. Both FAIL after the trace (the
  full target dump of a traced frame takes > 10 s: watchdog); every shot before it is there. Settings as run 1 + `-Set` scale and trace key.
  - [measured] **The Armu shadow vanishing does not depend on shadow_scale**: w07 = no Armu shadow at s4 *and* at s1, w08 = a shadow
    at both (crops side by side, same positions to a few px).
  - [measured] **The Armu shadow's jagged edge is the same shape at s1 and s4** (burst b05, 4x nearest-neighbour zoom of the same
    edge): blocks ~20 px at 4K, the same blocks at both scales, crisp at s4, soft at s1. If they were map texels they would be 4x
    smaller at s4. So the blocks are the caster's own outline (the shell's fringe / blanket tassels), drawn sharper at s4. Between
    burst frames the blocks move with the Armu's walk cycle and the camera.
  - [measured, trace at w11 s4 frame 15733] Shaders that sample a shadow map in that frame: only the resolve **a299a459f92d0361**
    (draw #935, rewritten by 0046: taps `[16..19]` = +-1/2048, `[20..23]` = +-1/4096, sizes `[34]` 1024 x4, `[35]` 2048 2048 1024
    1024, i.e. the game's console constants, scaled in the shader) and **90c5f2462fd81f4f** (34 draws, #939 on: full-screen quads into
    two R8 160x90 targets with blend ADD / MIN, one compare tap per sample of t139 / t141: volumetric slices, no texel constants, so
    shadow_scale changes nothing for them). These are the "32 forward draws with a compare sampler" of 0046 run I: the premise of 0061
    (forward shaders filtering with console constants) does not apply to anything drawn on this spot. ef5a5055 is not drawn here.
  - [measured, same trace] Casters: cascades t138 (A, 1024), t140 (C, 2048), t142 (E, 1024) get the cache copy (4 quads each,
    fs 426e5dd6) and then moving casters by vs 694a162d / fs e66bea55; C and E get the same objects (index counts 1752 5160 1176 684 804
    60 1710 480 96 in both), A gets other ones (468 870 66 144 822 ...). The character map t2278 (1024; light matrix `fp_c3[37..40]`,
    ~24 m across = 2.3 cm a console texel) gets 76 draws (skinned characters). [guess] The Armu far from the player are in C / E only,
    while the resolve uses A (+ the character map) on the ground near the player: an Armu outside the character map's window but
    inside A's range casts no shadow until it enters the character map. Not shown: which draws are the Armu.
- Run 6 `20261216-145740` (s1, traced frames at w07 / w08, `nvn.trace_targets 388`): FAIL, watchdog during the first trace (draws
  logged up to #610 only). Run 7 `20261216-150522` (same + `diag.watchdog_seconds 60`): PASS, 18107 frames, traces at frames 15441 and
  16872; but the Armu had wandered and had a (faint) shadow in both traced frames, so the pop was not caught in a trace. Runs 2-7 were
  after the user closed OBS.

- [upstream scan 2026-12-17, docs/plans/upstream-scan-2026-12-17.md §C1] xc2 `92f85e0` hooks XC2's shadow cache manager
  (cascade resolution, splits, per-cascade bias) and its character shadow object (live RT resize, far range), and in replay adds
  slope/constant depth bias scaled by `1024 / extent` for square D16 depth-only passes when the cascades are scaled. We scale
  the textures (shadow_scale) but do not adapt the depth bias. XC2's addresses do not carry over; the design does: a candidate
  for the blocky edge at scale 2/4 and for widening the character shadow range (with 0061).

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->
Narrowed, not found. Two different things, neither caused by shadow_scale on this spot:

1. **"A shadow disappearing"** = the Armu (large NPC creatures) cast no shadow beyond some distance from the player and get one
   closer in. [measured: runs 1, 4, 5] the same at shadow_scale 1 and 4. Hypothesis [guess, from the run 4 trace]: the game draws
   characters' shadows into the character map (t2278, ~24 m window) and far ones only into cascades C / E, while the ground near the
   player is resolved from cascade A; an Armu in the gap has no shadow. That is game logic (which caster goes into which map) and
   would be the same on the console; nothing in the runtime picks casters. Not proven: the Armu draws were not identified, and the pop
   was not caught in a traced frame (run 7).
2. **"Heavy aliasing and instability"** on this spot = the Armu's shadow outline: blocky (~20 px at 4K) and crawling as they walk.
   [measured: runs 4, 5] the blocks are the same at s1 and s4 (the caster's own shape), only crisper at s4. Every shader that reads a
   shadow map in the traced frame is either fixed by 0046 (a299a459) or has no texel constants (90c5f246). So no remaining
   console-constant filter is in play here. [guess] What the user sees as "heavy aliasing" is that hard, fringed outline drawn sharp
   (4x maps, 0046's narrow penumbra) and moving every frame; on the console's 1x maps it is softer.
   Not covered: other places. ef5a50554a300cb9 (a forward shader with the resolve's 4-tap code, not in `kShadowResolveRules`,
   xc1de/src/features/gfx_ns2.cpp:2021) *will* terrace at s2 / s4 wherever it is drawn: a real 0061 item, not seen here.

## Fix
No code fix proposed yet. Next steps, in order:

1. **Needs the user** (one look, no capture card needed): on the installed build at this save, walk toward the Armu as before and
   say *which* shadow aliases and which one vanishes: (a) the Armu's own shadow (blocky outline, appears when you get close), or
   (b) something else (the lamp posts, Shulk / the party, buildings, foliage). Then the same walk once with `shadow_scale = 1` in the
   F1 menu *and a restart*: is the aliasing (not the vanishing) gone, softer, or the same? If (a) and "softer at 1": it is the game's
   fringed caster outline made sharp by 4x maps; options are a taste call (2x as the default, or a wider filter at s4 = scale the tap
   offsets by less than 1/s in `kShadowResolveRules`, a per-map softness rule). If (b), F12 a screenshot and note the time of day.
2. **Probe for `xc1de-feature`** (only if the vanishing is to be fixed or proven game-side): a debug key `[nvn] shadow_caster_log`
   (kDebugKeys) that logs, once a second, per DEPTH16 shadow target the number of draws and the set of (index count, first index)
   pairs, plus the character map's light-matrix translation (`fp_c3[40]` of the resolve). Walk the fixture until the Armu pop; the
   pair whose count moves from C / E to the character map at the pop names the Armu and proves (or kills) the gap hypothesis.
   Cheaper than frame traces, which cost ~10 s each and need `diag.watchdog_seconds 60`.
3. **0061**: add ef5a50554a300cb9 to `kShadowResolveRules` with `XC1_SHADOW_CASCADES` (same rows as 477de85c, read in SPIR-V); the
   other 16 compare shaders: read each layout first. Replace 0061's premise with run 4's finding (the 32 forward draws are 90c5f246,
   which needs no rule).

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-16 11:11: new
- 2026-12-16 14:28: status new -> in-progress; branch  -> feature/shadow-alias
- 2026-12-16 15:15: investigator: 7 sandbox runs; vanishing and blocky Armu outline are the same at s1 and s4; the only shadow samplers on the spot are 0046's fixed resolve and 90c5f246 (no texel constants); ef5a5055 found missing from the rules (0061). Needs the user's answer (Fix step 1).
- 2026-12-16 21:25: user: shadow resolution "console" (debug menu) + reload did not change the glitches nor the shadow behaviour; on 16d31b8 vertex explosions near the Armu too (issue 0089, suspected regression). Which shadow (Armu or other) still to answer.
- 2026-12-16 21:35: user: the shadow that is jagged and vanishes is the Armu's (matches the investigation: character-shadow map near the party, far Armu in the gap)
- 2026-12-17: upstream design reference added (xc2 92f85e0, depth bias scaled with the shadow map size)
- 2026-12-17: Issue review: part of group GFX-SHADOW with 0046 (part 1, resolve pass, merged) and 0061 (forward shaders at shadow_scale 2/4, first suspect). Scan C1 (xc2 live CSM / per-cascade bias / depth bias scaled by map size) and C2 (NVIDIA depth bias) have no issue yet: treat as a checklist here once the shadow_scale = 1 split is answered.
- 2026-12-18 (main session): first suspect 0061 cleared (wontfix): the one forward shader comparing against the cascades (fs 90c5f2462fd81f4f) has no map-size constants.
- 2026-12-18 15:00 (main session): feature/shadow-alias (investigation only, docs) merged into dev. User (Fix step 1): (a), the vanishing shadow is only the Armu's; hard-angled shadows in general can alias hard depending on view angle and distance; "if nothing can be done here that's fine". The shadow_scale = 1 split was not tried in play (the sandbox runs 4/5 show the same blocks at s1 and s4). Proposed: wontfix for the vanishing (game-side caster selection, Root cause 1); the general sharpness at s4 is a taste option (Fix step 1), and ef5a5055 (Fix step 3) goes back to 0061. Status in-progress -> triaged, awaiting the user's yes on wontfix.
- 2026-12-18 15:06: status triaged -> wontfix
