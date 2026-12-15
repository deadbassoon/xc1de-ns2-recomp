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
  - Runs K-M (sandbox `shadow-flicker`, fixture colony9-commercial-1022 = commercial district 10:22 by day, the party in a fight at
    the edge of a building's shadow, sun shadows of all three on flat ground; `-UserIni -DebugMode`; settings off their defaults
    (summary.json): the user's ini (`gfx.shadow_scale 4`, `dlss.upscaler dlss`, preset K, `upscale.render_quality native`,
    `lock_render_size 1`, `nvn.mirror_capture auto`, `nvn.present_ahead auto`, `nvn.mirror_gfx_storage_writeback 0`, ...),
    `xc1de.fps 120 (-Set)`, `debug.enabled 1`, the trace keys `nvn.trace_compact 2`, `trace_span 2`, `trace_snap_fs a299a459`,
    `trace_targets 388`, and `NXRT_NVN_TRACE_FRAME=14900,...` from the environment (a comma list cannot go through `-Set`). Script:
    load slot 1, `@rate 120`, right stick 0.3 held (0.13-0.44 degrees a frame), then the listed consecutive frames are traced with the
    resolve's target t388 saved per frame (`work\sandbox\shadow-flicker\work\trace\snap_f<frame>_d<draw>_t388_RGBA8.png`):
    - K `20261214-221038` (s4, frames 14900-14909, PASS). [measured] Per frame, in world space (resolve matrix x the frame's view
      matrix): all four maps keep orientation and scale to 1e-7 and move by **whole console texels only** (cascade 0: +1, -1, +1, +1,
      +2 ... texels a frame; the character map 0, 0, 0, +1 ..., once +14), and the cache copy offsets of the same frame move by the
      same whole numbers; resolve matrix = caster matrix in every frame. The raw mask of Shulk's shadow is the same picture in all
      10 frames: nothing is stale, nothing lags, nothing blends over time. But the picture itself is wrong: the penumbra consists of
      **exactly five levels** (mask values 102 / 140 / 178 / 217 / 255 = 0, 1, 2, 3, 4 of the 4 taps lit; histogram of the crop) in
      terraces about one console texel wide (10 px at 4K) with hard edges and thin lines between them: four hard copies of the
      shadow, each shifted by half a console texel. On the presented frames (12 `@shot`s one frame apart) the same notched double
      outline shows around Shulk's shadow. **This is the "two offset layers" at shadow_scale 4, seen in the raw mask and on screen.**
    - L `20261214-222025` (`-Set gfx.shadow_scale=1`, + `trace_snap_sampled 1`, frames 14900-14905, PASS; its 12 `@shot`s came out
      black and are not used). [measured] The same checks hold (whole-texel moves, matrices equal). The raw mask of Shulk's shadow at
      1x is one smooth blob with a continuous ramp (every level between 102 and 255 occurs), the same in all 6 frames: the game's own
      filter working as designed on a 3.7 cm texel (the character map spans 38 world units on 1024 texels; cascade 0 is 4.9 cm, cascade
      1 is 29 cm a texel). **No double layer and no frame-to-frame change in the raw mask at 1x.**
    - M (s1, `-Shots 14300:14317:1`: 18 consecutive presented frames during the turn) was queued behind eight other agents' runs and
      cancelled by the investigator before it started (turn budget). **Not measured: what the presented picture does at 1x while the
      camera turns.** The command is in "Fix", step 0.
  - Leads from the user's A/B, checked [measured unless marked]:
    - a stale map sampled with a newer matrix (present_ahead, capture order, write-back): not in any of the 17 traced frames (K, L, I,
      J); the maps are render targets written and sampled on the GPU in replay order, their matrices are uniform data captured with
      the frame's one submission, and the skinning palette is written by vertex shaders earlier in the same frame, never written back
      and never read by the CPU [read in code: boot.cpp:141, nvn_replay.cpp:3351-3371]. Caveat: a traced frame takes 1.5-9 s, so a
      race that needs the game to run a frame ahead of the GPU cannot show in a trace; none was found by reading either. A/B runs of
      `present_ahead 0` / `mirror_capture 0` were not spent: there was no moving artefact in the raw masks to compare.
    - a temporal filter on the shadow mask: none; t388 is sampled directly by the lighting draws of the same frame. The only temporal
      stage after it is the upscaler (DLSS).
    - cascade selection flipping: the cascades do step back and forth by one texel while the camera turns one way (+1, -1, +1), but
      as whole texels with the copy and the matrix in step, which changes nothing in the picture at 1x.

## Root cause
Two different things; the first is found and seen, the second is not reproduced.

**1. shadow_scale 2 / 4: the resolve filters the larger map with the console's constants** [measured: runs I, K; read in the SPIR-V].
`[gfx] shadow_scale` makes the maps larger (nvn_gpu_texture.cpp:909 `compute_shadow_scale`), but fs a299a459f92d0361 (and the three
other resolve variants) filter with the game's constants for the console size: tap offsets `fp_c3[16..27]`, `[41..44]` = +-half a
console texel, sizes `[34]`, `[35]` = 1024 / 2048 for the bilinear weights `fract(uv * size - 0.498)`, and a +0.5 console texel bias
inside each resolve matrix (uv translation of `[7]`, `[11]`, `[15]`, `[40]`: measured exactly 0.5 texel against the casters' matrix).
At 4x a tap's `textureGather` returns four *fine* texels while its weights ramp over a *console* texel, and the four taps sit 4 fine
texels apart with a 1-texel footprint. The result is not a filter: four hard copies of the shadow, each offset by half a console
texel, summed in steps of 25 % (run K: five levels only). On screen: a notched, doubled outline around every shadow edge, most
visible on the character map (the player's shadow) because it is the finest map; on foliage the 4 taps skip the texels between them,
so leaves that move in the wind switch whole taps on and off (shimmer). This is the earlier diagnosis, now seen in the raw mask and
on the presented frame; the user's A/B does not contradict it, it says there is more.

**2. What the user still sees at 1x ("the same, only coarser"; two layers that blur and sharpen; shimmering foliage shadows in the
residential area): not reproduced** [measured: run L]. At 1x the raw shadow mask is the game's own filter, smooth, and identical frame
to frame while the camera turns; the maps move in whole texels; nothing in the frame is out of step. So what is left is (a) the game's
own low-resolution shadows (3.7 cm a texel for characters, 4.9 / 29 cm for the scenery: a moving caster's soft edge swims on that
grid, on the console too) seen at 4K through (b) DLSS, which gets no motion vectors for a shadow that moves over still ground and so
lags and re-converges on it ("blurs, then sharpens") [guess: both plausible, neither shown], or (c) a state left by switching the
setting live in the F1 menu (the live maps are remade at the new size at their next pass, the 4 cached tiles of each cascade only
when the game next redraws them; a restart at 1 was not part of the A/B) [guess]. Deciding between them needs the user's eyes on a
build started at 1x, see Verify steps.

Ruled out [measured]: 0022's resolution / DLSS mode swing; per-pass remakes of the maps; stale cascades or matrices (17 traced frames);
the shadow cache copy (whole console texels); a temporal filter on the mask; aliasing of the sampled and the rendered map (one image,
nvn_gpu_texture.cpp:724); DLSS jitter reaching the casters [read in code].

## Fix
Proposed (for `xc1de-feature`; not implemented). Part 1 is the fix for what is found; step 0 and part 2 are for what is not.

0. First, one sandbox run that the investigator could not get through the queue: the presented picture at 1x during the turn.
   `powershell -File tools\dev\agent-run.ps1 -Save colony9-commercial-1022 -Script <turn script> -Seconds 215 -UserIni -DebugMode
   -Wait 3600 -Set xc1de.fps=120,gfx.shadow_scale=1 -Shots 14300:14317:1` (script: load slot 1 as `tests/tt/fixture_slot1.tt`,
   `@rate 120`, `stick right 0.3 0`, `@sleep 60000`; each shot costs ~1.6 s with the user's HDR ini). Crop Shulk's shadow from the 18
   frames: if it changes from frame to frame while run L's raw mask does not, the upscaler is the cause of part 2 (then A/B
   `-Set dlss.upscaler=taau`); if it is as steady as the mask, part 2 is the game's own resolution or the live switch.

1. **shadow_scale 2 / 4** (cause 1): rewrite the resolve's filter constants per draw by the bound map's scale, from a copy of the block
   (the game's memory untouched), as `ufs_scale_for` / the `ufs_*` tuning does for one shader (nvn_replay.cpp:1804, applied at
   :3296-3310; gfx_tuning.h:29-34). That mechanism is one shader, one scale and a 32-float mask; this needs a small table
   {fs hash, block 0, float index, rule}. For a299a459f92d0361, with s = the bound map's own `tex_scale` (tcb_A / C / E / 10 each, so
   a map that was capped or failed stays right), not the setting:
   - sizes `fp_c3[34].xyzw`, `[35].xyzw` (floats 136-143) x s (which component belongs to which map: `[34].xy` is tcb_10 [read in code, spirv-cross
     output lines 955-962]; `[35].xy` = 2048 is tcb_C by its value [guess]; check all four against the gather lines);
   - tap offsets `.xy` of `[16..19]` (tcb_A), `[20..23]` (tcb_C), `[24..27]` (tcb_E), `[41..44]` (tcb_10) x 1/s; their `.z` (depth
     bias) stays;
   - the half-texel bias inside the resolve matrices: uv translation `.xy` of `[7]`, `[11]`, `[15]`, `[40]` minus
     `0.5 / size x (1 - 1/s)` (measured: the matrix is the casters' matrix + exactly 0.5 console texel; left alone, every shadow
     sits 0.375 console texel off at 4x: 1.4 cm for characters, 11 cm in cascade 1).
   The result is the console's filter on the fine grid: a real 4-tap bilinear PCF, penumbra 4x narrower. Then the same for
   3bfd76e981a8a250, 477de85c14a28f96 and d1e33c5fce50011a (hardware compare taps: offsets and the bias only; 3bfd76e9 also the
   gather part for tcb_10) after reading each layout with spirv-cross, and for the forward shaders that sample the cascades with a
   compare sampler (32 draws in run I: list their fs hashes with `nvn.trace_sec` + `trace_compact 2`, check their offset constants).
   Where: the table and the copy in the runtime next to `ufs_scale_for` (RT change, MODIFICATIONS.md); the hashes and indices in
   `xc1de/src/features/gfx_ns2.cpp` (game data, registered at start like the other gfx_ns2 hooks). Only when a map's scale is > 1.
   Check with the investigator's method: run K's command, the mask crop of Shulk's shadow must show a continuous ramp (many levels,
   not five) about a quarter as wide as run L's.
   Until that lands: `shadow_scale = 1` is the only correct setting; 2 and 4 are sharper and wrong. Consider defaulting the F1
   option's label to say so, or hiding 2 / 4.

2. **What is left at 1x** (cause 2): no code fix can be proposed before it is seen. After step 0 and the user's check (Verify
   steps), the candidates are: the upscaler on shadow edges that move without motion vectors (then: nothing to fix in the shadow
   path; a softer / larger character shadow filter or another DLSS preset is a taste question), the game's own map resolution
   (then: part 1 *is* the improvement, at 2x / 4x), or the live switch (then: a restart note in the F1 page, or remake the cached
   tiles on a change).

Performance (the user asked) [measured, runs B-G]: at 120 fps the frame is bound by the render thread (replay 6.5-7.6 ms a frame),
not the GPU (5.5 ms, of it DLSS 1.57 ms, shadows 0.63 ms at s4). shadow_scale 4 vs 2 or 1 is a 3-9 fps difference inside a 6 fps
run-to-run noise here; it is not where 120 fps is lost, and the fix above adds no GPU work. No cheap shadow-side win found; s2 would
save ~0.5 ms GPU and ~600 MB of VRAM.

**Implemented (xc1de-feature, 2026-12-15, part 1 only; commits 6dfd6a9 + cf6f80a):**
- Runtime: `nxrt::gfx::TexScaleRule` + `set_tex_scale_rules` / `apply_tex_scale_rule` (`RT/include/nxrt/gfx_tuning.h`,
  `RT/src/gfx/gfx_tuning.cpp`): a game lists pairs of floats of a fragment shader's uniform block tied to a sampler's texture, with a
  rule (`Mul` size, `Div` texel offset, `HalfTexel` translation). `build_set` (`nvn_replay.cpp`, `tex_scale_hits` next to the `ufs`
  path) resolves each listed sampler's texture for the draw and, only when its own `tex_scale` is not 1, binds the block from a copy
  in the upload ring with the rules applied; the game's memory is untouched and scale 1 takes the old path. One Info line per shader
  and scale: `nvn: tex-scale constants: fs <hash> block 0: 12 rules, first fp_t_tcb_A x4 (game size 1024x1024)`.
- Game data: `kShadowResolveRules` in `xc1de/src/features/gfx_ns2.cpp` section 4, registered in `install()`. Layouts read with
  spirv-cross: a299a459f92d0361 (tcb_A: matrix row 7, taps 16-19, size [34].zw; tcb_C: 11, 20-23, [35].xy; tcb_E: 15, 24-27, [35].zw;
  tcb_10: 40, 41-44, [34].xy: the [guess] about [35] is confirmed), 3bfd76e981a8a250 (same rows, sizes only for tcb_10),
  477de85c14a28f96 and d1e33c5fce50011a (cascades only; d1e33c5f's tcb_10 is a plain texture with another layout, left alone).
- Found on the way: the resolve's `fp_c3` is NVN uniform block **0** (N - 3), not 3; the first build listed block 3 and changed
  nothing (run `20261214-224722`: no log line, mask still terraced). gfx_tuning.h says so now for `TexScaleRule::block`.
- Not done: the forward shaders that sample the cascades with a compare sampler (32 draws in run I; hashes and constants not read),
  the F1 label, part 2. The forward shaders need their own issue (not filed from this worktree: its issue numbers are behind dev's).

**Step 0 result (presented frames at 1x during the turn)** [measured]: run `20261214-224102` (`-Shots 14300:14317:1` as proposed)
shows Shulk in the building's shade at those frames, no sun shadow of him: not usable. Repeated as run `20261214-224818`
(`-Shots 14900:14917:1`, `gfx.shadow_scale 1`, DLL 6dfd6a9 = no rewrite at 1x; shots are 1920x1080 copies of the presented frame):
Shulk's shadow on the ground has the same shape and edge in all 18 consecutive frames (0.15 s of the turn, crop strip looked at);
no doubling, no blur-then-sharpen. So the upscaler is not shown to disturb the shadow here; but the window is short, the camera
moves under 1 px a frame at that spot, and the shadow's contrast in this scene is low. Part 2 stays open: it needs the user's
place (Verify steps 1-3), not this fixture.

## Regression check
1. Unit test `tex_scale_rules` (`RT/tests/gfx/test_tex_scale_rules.cpp`, 5 cases): a 720-byte block with run I's values and the a299a459
   rules at s = 4 gives `[34]` = 4096, `[35]` = (8192, 8192, 4096, 4096), taps +-1/8192 and +-1/16384 with their depth bias kept, the
   uv translation of rows 7 / 11 / 15 / 40 smaller by 0.375 console texel, 48 floats changed and no other; s = 1 leaves the block
   alone; a short block is not written past its end. Before the fix: does not build (no such function). After:
   `ctest --test-dir third_party\fefw-recomp\runtime\build\release -R tex_scale_rules`: Passed.
2. Raw mask, run K's method (fixture colony9-commercial-1022, `-UserIni -DebugMode`, `xc1de.fps 120 (-Set)`, `nvn.trace_compact 2`,
   `trace_span 2`, `trace_snap_fs a299a459`, `trace_targets 388`, `NXRT_NVN_TRACE_FRAME=14900,14901,14902,14903` from the environment,
   the user's ini otherwise: `gfx.shadow_scale 4`, DLSS K, native, `lock_render_size 1`; sandbox `shadow-flicker`). Metric: in a crop of
   a party member's ground shadow in t388 (1680,1560-1960,1720, channel G), the share of penumbra pixels that sit on the three levels
   a sum of four hard taps gives (140 / 178 / 217, +-1):
   - before, s4: run K `20261214-221038` (dev cbe96c8) 29.7 % (crop 1300,1440-1580,1640), and run `20261214-224722` (6dfd6a9, the
     build whose rules did not match) 24.1 % / 24.4 % (frames 14900 / 14903): terraces, most frequent penumbra levels 178, 140, 217.
   - after, s4: run `20261215-024336` (cf6f80a clean, PASS, errors 0): **3.3 % / 3.1 %**, one smooth ramp about a quarter as wide,
     the log has the `tex-scale constants ... 12 rules ... x4` line; the moire on the flat stone slab in the character channel is
     gone as well.
   - s1 unchanged: run L `20261214-222025` (dev) 4.9 %; run `20261214-224818` (6dfd6a9, `gfx.shadow_scale 1 (-Set)`, frames 14930 /
     14931) 4.8 % / 4.7 %, no `tex-scale constants` line (the copy path is not taken).
   The mask check is a manual run (a traced frame and a crop chosen by eye: the fixture is a fight, positions differ run to run);
   the unit test is the automated part. Smoke: the three runs of the fixed DLLs PASS with 0 errors.

3. Review round 1 (commit d85a25f), both findings in `RT/src/gfx/nvn/nvn_replay.cpp`:
   - (1) edited blocks start from the bytes the unedited path binds: `nvn_block_source.h` (new, pure) + `mirror_capture_bytes`
     (`nvn_gpu_pool.cpp`): this submission's capture, else the bytes remembered from the last capture of that address, else the pool.
     Unit test `nvn_block_source` (4 cases: captured bytes win over live memory that already holds the next frame; not captured this
     submission gives the remembered bytes; never captured gives the pool; one run of the same pool must hold the whole range).
     Before: no such source (the copy was `host_ptr(bind.addr)`; the header did not exist). After: Passed. In game the resolve's block
     came from the capture in every frame of both runs below (`nvn: edited uniform block: first one from this submission's capture
     (..., 784 bytes)`, and no line for the other two sources).
   - (2) `tex_scale_hits` no longer calls `tex_gpu` (it made the image at scale 1): `tex_scale` only. Test
     `gfx_nvn_texgpu: tex_scale_reads_without_creating_the_image` (a new 1024 DEPTH16 texture: `tex_scale` returns 1 and leaves
     `t->gpu` null, `tex_gpu` creates it). Passed; with the old lookup the texture has an image after it.
   - `ctest -R "tex_scale_rules|nvn_block_source|nvn_texgpu|nvn_capture_order"`: 4 of 4 passed. `check.ps1` ok.
   - Mask table again on d85a25f clean (same method, crop 1680,1560-1960,1720, both PASS, errors 0):
     s4 run `20261215-030836` (frames 14900 / 14903): **2.9 % / 2.9 %**, `tex-scale constants ... 12 rules ... x4` logged;
     s1 run `20261215-035051` (`gfx.shadow_scale 1 (-Set)`, frames 14930 / 14931): 5.3 % / 5.4 % (run L before the fix: 4.9 %), no
     `tex-scale constants` and no `edited uniform block` line: the copy path is not taken at 1x.
   - Not changed: the temporal-jitter cached path (`g_tsr_cache`, vertex block 0) still reads the game's memory for its header; it
     predates this issue.

## Diagnostics added
None left as a probe. The Info line `nvn: tex-scale constants: ...` (once per shader and scale, a state change) stays: it tells a
log whether the resolve was rewritten.
Also kept: `nvn: edited uniform block: first one from <source>` (once per source, three lines a run at most): where an edited
block's bytes came from.

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
Needs info from the user, on the installed build as it is (no fix yet), 5 minutes:
1. Set shadow resolution to 1 in the F1 menu, **quit and start the game again** (the earlier A/B switched live). Colony 9 by day,
   where Shulk's shadow showed two layers. Does it still? If yes: is it while the camera moves, while Shulk moves / idles, or also
   with everything still?
2. At that moment press F12 a few times (screenshots) or record 20 s (`tools\dev\uicap\capture.cmd shadow46 20`), and note the
   place and the in-game time. A save there (slot + what to do) would let an agent reproduce it: the sandbox has no fixture in the
   residential area.
3. Same place, `[dlss] upscaler = taau` (launcher: upscaler) instead of DLSS: same artefact, or gone?
After the fix of part 1 (this branch):
1. Shadow resolution 4, same place: the notched double outline around Shulk's shadow is gone; edges are smooth and sharper than at 1.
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
- 2026-12-14 22:40 (xc1de-investigator, round 2, 4 sandbox runs J-L + one cancelled): the shadow pipeline traced over 10 + 6
  consecutive frames while the camera turns. Nothing is out of step in any frame (matrices equal, maps move in whole texels, no
  temporal filter, one image for the rendered and the sampled map), so the present_ahead / capture / cascade leads are ruled out as
  far as a trace can show. Seen in the raw mask and on screen at shadow_scale 4: the player's shadow is four hard copies half a
  console texel apart (five grey levels): the "two offset layers", cause = the first diagnosis (resolve constants at console size),
  fix proposal extended (tap offsets, sizes and the half-texel bias in the matrices). At 1x the raw mask is smooth and steady: what
  the user sees at 1x is not reproduced; next: step 0 of Fix (one queued run), then the user's three checks in Verify steps
  (restart at 1x, where / when, DLSS vs TAAU). Status stays in-progress (needs-info for part 2; part 1 is ready for xc1de-feature).
- 2026-12-15 (xc1de-feature): part 1 implemented (runtime rule table + the four resolve shaders), unit test, masks before / after
  at s4 and at s1 (Regression check); step 0 run twice (Fix, "Step 0 result"): the presented shadow at 1x is steady over 18 frames
  in this fixture, part 2 not reproduced, still needs the user's checks 1-3. Left: the forward shaders' cascade taps (new issue to
  file), part 2.
- 2026-12-15 03:00: status in-progress -> fix-ready
- 2026-12-15 (review round 1 of part 1, two important findings in `RT/src/gfx/nvn/nvn_replay.cpp`): (1) the patched-copy path
  copies the block from live guest memory (`host_ptr(bind.addr)`) instead of the buffer `resolve_read` returned (`br`: a mirror
  chunk or snapshot), so with `mirror_capture` serving the block from a device mirror, or the game already rewriting it for the next
  frame, a scaled draw gets other constants than the unscaled path; (2) `tex_scale_hits` calls `tex_gpu(last_tex)`, which creates the
  image at scale 1 when none exists yet, so a shadow map first reached through this lookup loses shadow_scale. The follow-up for the
  forward shaders is issue 0061. Status back to in-progress.
- 2026-12-15 03:03: status fix-ready -> in-progress
- 2026-12-15 (xc1de-feature, review round 1 fixed, d85a25f): both findings fixed with unit tests, mask table rerun (s4 2.9 %, s1
  5.3 %; Regression check 3). Status fix-ready.
- 2026-12-15 04:21: status in-progress -> fix-ready
- 2026-12-15 (review round 2 of part 1, two important findings): (1) `nvn_block_source.h` `Remembered` is only updated when an edited
  draw replays in the same submission that captured its address; captures in other submissions and pages re-copied by
  `cap_ensure_slow` after a lost run never update it, yet rule 2 returns it as if the device copy still held it (frame N+1's ring
  captured in a submission without the resolve, resolve replays in the next: stale frame-N matrices and taps); (2) the block-source
  fix does nothing for polled pools (heap pools always, vamm pools with `mirror_capture_at = replay`): only `cap->runs` reach
  `g_cap_cur`, so it falls back to live pool memory. The reviewer asks to weigh applying the rules in the shader (the block bound
  exactly as the unscaled path binds it) against patching the reconstruction further. Status back to in-progress.
- 2026-12-15 04:25: status fix-ready -> in-progress
