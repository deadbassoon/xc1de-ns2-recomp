---
id: 0046
title: Shadows flicker and alias (tree shadows, the player's shadow redraws) at some angles
type: bug
status: in-progress
severity: S3
area: gfx
found_in: dev@55194a0
branch: feature/shadow-flicker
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
User, 2026-12-14, dev@55194a0, own display only (cannot say whether it shows elsewhere): shadows flicker and alias. Seen on
tree shadows and on Shulk's own shadow standing in Colony 9 by day, which looks re-rendered, similar to issue 0022's flicker.
Not constant; more noticeable at certain camera angles.

## Repro
1. Colony 9, daytime, stand still near trees; turn the camera slowly through a few angles; watch the tree shadows and the
   player's shadow. User settings (nxrt.ini): `fps = 120`, `shadow_scale = 4`, `cloud_shadows = console`, `upscaler = dlss`,
   `[upscale] render_quality = native`, `lock_render_size = 1`, draw 4, grass 4.

## Expected / Actual
- Expected: stable shadow edges, as on the Switch 2.
- Actual: shadow edges shimmer / alias; the player's shadow seems redrawn now and then.

## Evidence
- 0022's cause was the game's dynamic-resolution swing at 120 fps + shadow_scale 4 turned into DLSS mode changes; fixed by the
  ladder lock (dev has 9c41a04). Is any of that swing left (log `gfx:` resolution / ladder lines), or is this the shadow map itself?
- Leads [guess]: shadow_scale 4 (E5, `[gfx] shadow_scale`, nvn_gpu_texture.cpp: square power-of-two depth targets scaled) without
  the matching texel-snapping / filter-radius scale the game expects (shadow edge crawl as the camera moves); cascade switching
  at angles; DLSS reacting to shadow edges without motion vectors for them; cloud shadows. A/B: shadow_scale 1 vs 4, fps 60 vs
  120, DLSS vs TAAU/bilinear, same camera.
- Investigator, 2026-12-14 (feature/shadow-flicker = dev@c4e306b, no code change since 55194a0 = the installed DLL):
  - [measured] User session `work\logs\play-1797269070.log` (~1 h, the user's ini: shadow_scale 4, fps 120, DLSS K, native,
    lock_render_size 1): `xc1de: dynres: top rung held` at 5.2 s and only **2** `DLSS: mode` lines in the whole hour (DLAA at 5.3 s,
    Performance 1920x1080..3840x2160 at 29.4 s, then none). 0022 had 383+382. So 0022's swing / DLSS mode churn is gone; not the cause.
  - [measured] Same log: the shadow maps are made once at 4x (DEPTH16 2048->8192 x4, 1024->4096 x8, 256->1024 x5, 5.2 s) and never
    remade (no `now rendered at` line for a DEPTH16 texture): no per-pass up/down remake of a shadow map (shadow_map_wanted rule 2).
  - [read in code] A live `@config gfx shadow_scale` does not reach `gfx::tuning().shadow_scale` (only the F1 page's
    `option_saved`, gfx_ns2.cpp:1029, stores it); A/B of the scale needs one run per value.
  - [read in code] The scene camera jitter that the runtime adds for DLSS (`temporal_jitter_block`, temporal.cpp:364, bound at
    nvn_replay.cpp:3243) needs a perspective camera block of >= 272 bytes in vertex slot 0; the cascade casters are orthographic and
    their light-matrix block is 48 bytes (comment at nvn_replay.cpp:3244), so the shadow maps are not jittered.
  - [read in code] Sun-shadow resolve variants in the shader cache (`spirv-dis`/`spirv-cross` over all 11829 files): 3bfd76e981a8a250,
    477de85c14a28f96, d1e33c5fce50011a use `sampler2DShadow` for the three cascades, each a 4-tap PCF whose tap offsets are the
    game's constants `fp_c3[16..23]` (UV units of the console's map size); 3bfd76e9 adds a manual gather PCF over tcb_10 with
    bilinear weights from `fract(uv * fp_c3[34].xy - 0.498)`. The variant drawn on the test spot is a299a459f92d0361 (run I below),
    gather-based for every cascade. The map size is a game constant, not `textureSize`, so the support-buffer scale of a scaled map
    cannot reach it.
  - Runs (sandbox `work\sandbox\shadow-flicker\runs\`, DLL = build of dev@55194a0 clean = the install's, `-UserIni -DebugMode`,
    fixture film-0027 slot 2 = Colony 9 outskirts by day, 13:01; settings off their defaults (summary.json): the user's ini
    (`gfx.shadow_scale 4`, `dlss.upscaler dlss`, preset K, `upscale.render_quality native`, `lock_render_size 1`,
    `xc1de.grass_distance 4`, `draw_distance 4` [the runtime warns the key is unknown], `transparency_res full`, ...),
    `xc1de.fps 120 (agent-run)`, `debug.enabled 1 (-DebugMode)`; scripts in the agent's scratch, same as `perf_rotate.tt` after a
    burst of HDR shots (each holds ~3.7 s; the game step is fixed at 1/120 for them)):
    - A `20261214-103235` (s4, 13 still frames): [measured] the tree's dappled shadow on the rock is identical frame to frame with
      the camera still (max-diff image: only wind-blown grass and the minimap change). Shadows are stable at rest.
    - B `20261214-104005` (s4) vs C `20261214-104748` (`-Set gfx.shadow_scale=1`): [measured] motion-aligned residual on the rock
      while the camera turns (11 px per 2 frames): mean 4.5-4.7 in both; zoomed crops of the leaf shadows look the same. This spot
      does not show the effect (or the metric is too coarse for it).
    - Perf [measured], perf_rotate turns on this day spot, the two measured 10 s windows (mean fps / 1% low):
      s4 B `104005` 103.8 / 57.9, 102.6 / 62.9; s4 F `111404` 109.0 / 67.7, 108.8 / 62.7; s2 E `110640` 115.6 / 85.3,
      115.7 / 92.4; s1 C `104748` 112.1 / 67.9, 112.4 / 67.3. The same variant differs by ~6 fps from run to run here (B vs F;
      other agents built and ran in parallel, and the sandbox pipeline cache warmed from run to run), so s1 vs s2 is noise;
      s4 is 3-9 fps under them. None holds 120.
    - G `112139` (s4, `prof.trace` + `prof.gpu_passes`, the last 21 s of the run = the measured turns): GPU 5.5 ms a frame, of it
      DLSS 1.57 ms, the shadow passes 0.63 ms (one 8192^2 pass a frame 0.42 ms, two 4096^2 0.21 ms, one 1024^2 0.01 ms). The hitch
      lines put the render thread's replay at 6.5-7.6 ms a frame: at 120 fps the frame is bound by the render thread, not the GPU.
      So shadow_scale 4 is not where 120 fps is lost; s2 saves at most ~0.5 ms GPU. Every cascade map is redrawn every frame (one
      2048 map, two 1024 maps, one 256 map a frame; the 4 / 8 / 5 maps are frames in flight), so no cascade is stale.
      VRAM: the maps take ~800 MB of D16 at s4 (4x 8192^2 + 8x 4096^2 + 5x 1024^2) vs ~50 MB at s1.
    - H `112957` (s4, `nvn.trace_sec 140`, frame 15809; D/D2 with `trace_after_fs=3bfd76e9` never fired: that resolve variant is
      not drawn on this spot; variants 477de85c14a28f96 (3 cascades only) and d1e33c5fce50011a (+ a plain sampler2D) exist too):
      [measured] the game keeps a **shadow cache**: draws #74-#89 (fs `426e5dd662e49c3a`, depth func ALWAYS, `gl_FragDepth =
      clamp(texture(src, uv).x - fp_c3[1].x)`, nearest sampler) copy 4 cached maps of each size (t73/75/79/81 1024, t89/91/99/..
      2048, t129..137 256) into the live maps t138 (1024), t140 (2048), t142 (1024), t144 (256) through a quad placed by vs ubo0
      (e.g. `1, 1, -1.150390625, 1.275390625`: a scroll offset in NDC), before the casters are drawn on top. [measured] That offset
      is exactly -589 / +653 console texels (2/1024 NDC each), so at 4x the scroll-copy stays texel-exact (a whole 4 fine texels
      per console texel): the cache copy does not resample. The trace is short after 600 draws (`trace_compact 0`), so the
      resolve draw was not listed.
    - I `113512` (s4, `nvn.trace_sec 140`, `nvn.trace_compact 2`, frame at ~147 s): [measured] the sun-shadow resolve on this spot
      is draw #1003, fs **`a299a459f92d0361`**, into t388 RGBA8 1280x720 (guest size), sampling the live maps tcb_A = t139 DEPTH16
      1024, tcb_C = t141 2048, tcb_E = t143 1024 and tcb_10 = t2279 DEPTH16 1024, all with a plain linear sampler (`cmp 0`). Its
      `fp_c3` (= NVN fs ubo0, 720 bytes) holds: `[16..19].xy = (+-1/2048, +-1/2048)` and `[20..23].xy = (+-1/4096, +-1/4096)`
      (4 taps at +-half a console texel of the 1024 and 2048 maps; `.z` = depth bias -0.0002 / -0.00067), `[31..33].x = 13637`
      (soft-compare slope), **`[34] = (1024, 1024, 1024, 1024)` and `[35] = (2048, 2048, 1024, 1024)`: the console map sizes**.
      [read in code, spirv-cross of a299a459f92d0361] each tap is a manual bilinear PCF: `textureGather` of the 2x2 depths at the
      tap, a soft compare `clamp((ref - d + bias) * 13637)` per texel, and the bilinear weights `fract(uv * fp_c3[34/35] - 0.498)`.
      The frame also has 32 forward draws that sample t139 / t141 with a compare sampler (`cmp 1 func 4`).

- Investigator round 2, 2026-12-14 evening (after the user's A/B; DLL = main checkout's build of dev@477f590 clean = the installed one,
  this branch has no code change against it). What the shadow pipeline is [measured in run I's trace + read in the SPIR-V]:
  - Three sun cascades (t138 1024, t140 2048, t142 1024; + t144 256) are **scrolling windows over a static cache**: each frame 4 cached
    tiles per cascade are copied in (draws #74-#89, whole-texel offsets, per-tile depth offset), then only the moving casters are drawn
    on top. A fourth map (t2278, 1024, `tcb_10`, light matrix `fp_c3[37..40]`, ~10 world units wide against 55 / 300 for cascades 0 / 1)
    holds the **characters** (13 skinned objects in run I); the party is not drawn into the cascades at all. The resolve
    (a299a459f92d0361) writes x = cascades x characters, y = characters, z = cascades into t388, which the lighting draws
    (#1043-#1047) sample directly: **no temporal filter of the shadow mask in the game's frame**.
  - Skinned casters get their bone matrices from a 384000-byte storage palette (vs ssbo0) that vertex-shader passes write on the GPU
    (vs 66795c2bd63770d2 and others: points, raster discard, `vp_s0[gl_VertexID]` = bones x object matrix), 63 such passes a frame,
    each before the draws that read it; one capture (= one submission) a frame (`mirror_capture ... 1161 captures` in 10 s at 116 fps),
    so the order palette write -> caster draw -> resolve is kept inside a frame.
  - In-frame consistency [measured, run I frame 15848 and run J frame 16013]: for every map the resolve's matrix equals the casters'
    light matrix (`fp_c3[4..15]`, `[37..40]` = bias x `vp_c4` of the caster draws, rotation part bit-equal, offset = exactly +0.5
    console texel in x and y for all four maps). No map is sampled with another frame's matrix inside one traced frame.
  - The sampled textures (t139/t141/t143/t2279) are second texture objects over the render targets' storage (same pool address);
    the runtime shares one image for them (nvn_gpu_texture.cpp:724), so no copy can go stale.
  - Run J `20261214-215851` (fixture colony9-commercial-1022, `-UserIni`, `xc1de.fps 120 (-Set)`, user's ini otherwise: s4, DLSS K,
    native, lock_render_size 1): FAIL (freeze: `nvn.shot_frames` with the HDR ini costs ~1.6 s a frame and ran into the end of the
    script). The fixture loads into a fight in the shade of a building; 15 consecutive presented frames show no sun shadow of Shulk.
    Not a usable spot as scripted.

## Root cause
Found in code with the game's constants measured; not yet seen on screen in a sandbox (the test spot's rock and grass looked the
same at s1 and s4, run B/C), so the user's A/B below confirms it.

`[gfx] shadow_scale` makes the shadow maps 4x larger (nvn_gpu_texture.cpp:909 `compute_shadow_scale`) and tells shaders through the
support buffer, but the game's shadow resolve does not ask the texture for its size: it filters with its own constants for the
console size [measured, run I: `fp_c3[34] = 1024`, `[35] = (2048, 1024)`, taps `+-1/2048`, `+-1/4096`]. In
fs a299a459f92d0361 every tap is a manual bilinear PCF: `textureGather` returns the 2x2 texels around the tap **on the 4x grid**, and
the weights are `fract(uv * 1024 - 0.498)` **on the console grid** [read in code]. At 4x:
1. the weights no longer belong to the gathered texels: across one console texel the gathered quad changes 4 times while the weight
   ramps once, so the filtered value jumps at every fine texel (a sawtooth instead of a ramp): stair-stepped, aliased edges;
2. the 4 taps sit +-half a console texel (= +-2 fine texels) apart with a 1-fine-texel footprint each, so the filter skips the texels
   between them: the 8192 map's fine detail (leaves, the player) is point-sampled, not filtered.
Both move with any sub-texel change of the light-space projection: camera position (cascade fit), the sun (time of day moves it every
frame at 120 fps) and the characters' animation. That is shimmer on tree shadows and a player's shadow that "redraws" as it changes
[guess for the on-screen part: plausible from 1-2, not yet observed]. The 3 Dref variants (3bfd76e9, 477de85c, d1e33c5f) have only
problem 2 for the cascades (a hardware compare tap is bilinear on the fine grid) and problem 1 for 3bfd76e9's tcb_10.

Ruled out [measured]: 0022's resolution / DLSS mode swing (2 mode lines in the user's hour), per-pass remakes of the maps, stale
cascades (every map is redrawn every frame), the game's shadow cache copy (whole console texels, exact at 4x), DLSS jitter reaching
the shadow casters [read in code].

## Fix
Proposed (for `xc1de-feature`; not implemented):
- Scale the game's shadow filter constants with the map's scale, per draw, from a copy of the block (the game's memory untouched),
  as `ufs_scale_for` / the `ufs_*` tuning does for one shader (nvn_replay.cpp:1804, applied at :3296-3310; gfx_tuning.h:29-34). That
  mechanism is one shader, one scale and a 32-float mask; it needs a small table instead: {fs hash, block 0, float index, power of
  the scale}. For a299a459f92d0361: `fp_c3[34]`, `[35]` (floats 136-143) x s, the tap offsets `fp_c3[16..23].xy` x 1/s (the
  console's half-texel 4-tap pattern at the fine grid: correctly filtered, 4x sharper penumbra). s = the bound map's own
  `tex_scale` (tcb_A/C/E/10 each; a map capped or failed stays right), not the setting.
- Do the same for 3bfd76e981a8a250 (offsets `[16..23]`, `[41..44]`, size `[34]`), 477de85c14a28f96 and d1e33c5fce50011a
  (offsets) after checking each block layout with spirv-cross, and for the forward shaders that sample t139/t141 with a compare
  sampler (run I: 32 draws; find their fs hashes with `nvn.trace_sec` + `trace_compact 2` and check their offset constants).
- Where: the table and the copy in the runtime next to `ufs_scale_for` (RT change, MODIFICATIONS.md); the hashes in
  `xc1de/src/features/gfx_ns2.cpp` (game data, registered at start like the other gfx_ns2 hooks). Only when shadow_scale > 1.
- Cheap alternative if the table is too much: offer only shadow_scale 2 (half the mismatch, still wrong) or drop 4. Not preferred.

Performance (the user asked) [measured, runs B-G]: at 120 fps the frame is bound by the render thread (replay 6.5-7.6 ms a frame),
not the GPU (5.5 ms, of it DLSS 1.57 ms, shadows 0.63 ms at s4). shadow_scale 4 vs 2 or 1 is a 3-9 fps difference inside a 6 fps
run-to-run noise here; it is not where 120 fps is lost, and the fix above adds no GPU work. No cheap shadow-side win found; s2 would
save ~0.5 ms GPU and ~600 MB of VRAM.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->
Proposed: (1) a runtime unit test of the table rewrite: a 720-byte block with run I's values and s = 4 gives `[34] = 4096`,
`[35] = (8192, 4096)`, offsets `+-1/8192`, `+-1/16384`, other floats unchanged; s = 1 leaves the block alone (fails before: no
rewrite). (2) An agent-run: a tests/tt script on film-0027 slot 2 with `nvn.trace_sec` that logs the bound copy's values for
a299a459 (fails before: the game's 1024 / 2048). Visual: a still + slow turn near Colony 9's trees at s1 vs s4 after the fix,
shadow edges compared by a person (manual checklist).

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
Before the fix (user A/B, confirms the cause, 2 minutes): Colony 9 by day where the shimmer shows, camera turning slowly; F1 >
Graphics > shadow resolution 4 -> 1 (applies live), then back to 4. Expected if the cause is right: at 1 the edges are soft and
calm (blockier), at 4 they shimmer. If they shimmer at 1 too, the cause is elsewhere (next lead: DLSS on shadow edges, A/B
`[dlss] upscaler`). A clip (`tools/dev/uicap/capture.cmd shadow46 20`) of both helps.
After the fix:
1. Same place, shadow resolution 4: tree and character shadow edges stay still while the camera turns slowly; sharper than at 1.
2. Shadow resolution 1: unchanged from before the fix.

## History
- 2026-12-14 10:28: new
- 2026-12-14 (main session): filed from the user's report; status triaged, next: investigate (xc1de-investigator): reproduce in a
  sandbox (Colony 9 by day, shots/short capture while turning), A/B the leads in Evidence, find the cause, propose a fix with
  file:line. Consider perf cost of shadow_scale 4 at 120 fps while there.
- 2026-12-14 10:29: status new -> triaged
- 2026-12-14 10:29: status triaged -> in-progress; branch  -> feature/shadow-flicker
- 2026-12-14 11:45 (xc1de-investigator): cause found in code with the game's constants measured (sandbox runs A-I, 9 runs): the
  shadow resolve's manual gather PCF and tap offsets use the console map sizes (`fp_c3[34..35]` = 1024 / 2048), so at
  shadow_scale 4 its bilinear weights and tap spacing do not match the 4x maps (Root cause). Not yet seen on screen in a sandbox;
  user A/B in Verify steps confirms. Fix proposed (per-draw constant rewrite by the maps' scale, table next to `ufs_scale_for`).
  Perf: shadows cost 0.63 ms GPU at s4; 120 fps is bound by the render thread, no cheap shadow-side win. Next: user A/B, then
  xc1de-feature.
- 2026-12-14 15:04: status in-progress -> in-progress; branch feature/shadow-flicker -> feature/shadow-flicker
- 2026-12-14 evening (user, on dev @ 477f590): the A/B rules out the resolve-size lead as the main cause: at shadow quality **1x**
  the artefact is unchanged, only its resolution changes. Description: Shulk's shadow looks like two "layers" of shadow offset from
  each other (blurry), then it sharpens again; intermittent, angle-dependent. Tree foliage shadows in the Colony 9 residential area
  flicker/shimmer in a way that looks unintentional. Leads to check now: two shadow maps or cascades out of step (a stale map from
  the previous frame sampled with this frame's matrices: present_ahead, mirror_capture ordering of the shadow constant buffer or the
  map's write-back, a cascade/matrix UBO updated after the map was drawn), a temporal filter blending two different shadow frames,
  cascade selection flipping. Next: investigate again (xc1de-investigator on Fable).
