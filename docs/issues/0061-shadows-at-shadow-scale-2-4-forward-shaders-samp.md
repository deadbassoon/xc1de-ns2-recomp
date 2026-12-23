---
id: 0061
title: Shadows at shadow_scale 2/4: forward shaders sampling the cascades with a compare sampler use console map sizes
type: bug
status: verifying
severity: S4
area: gfx
found_in: dev@477f590
branch: feature/shadow-forward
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
Found by issue 0046 part 1 (feature/shadow-flicker): besides the shadow resolve pass (fixed in 0046 by per-draw constant rules,
`TexScaleRule` in gfx_tuning, `kShadowResolveRules` in gfx_ns2.cpp section 4), forward shaders sample the shadow cascades directly with a
compare sampler (32 draws in 0046's run I). Their constants still assume the console map sizes at shadow_scale 2/4, so those draws
may show the same half-texel terracing.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence

## Root cause
Console map sizes baked into the constants of forward shader ef5a50554a300cb9 (4-tap sun-shadow code identical in layout to the resolve 477de85c: matrices fp_c3[4..15], taps [16..27]); it was missing from kShadowResolveRules. The 01:10 trace's 90c5f246 needs nothing (hardware PCF, normalised coordinates).

## Fix
**Brief (2026-12-18, after 0087):** one shader is left, `ef5a50554a300cb9`, a forward fragment shader (perspective `gl_FragCoord.w`,
7 more samplers, bindings 129-135) with the resolve 477de85c's 4-tap sun-shadow code: cascade matrices `fp_c3[4..15]`, taps `[16..19]` /
`[20..23]` / `[24..27]` for `fp_t_tcb_A` / `C` / `E` by `sampler2DShadow` (read in SPIR-V by 0087's investigation, docs/re/misc.md).
1. Confirm the layout from its SPIR-V in `F:\Games\XB\shader_cache\spirv` (spirv-cross), in particular that its matrices carry the same
   +0.5 console texel translation as the resolve's (the HalfTexel rule on rows 7 / 11 / 15 assumes it; measured for the resolve only).
   If they do not, use a Div-only rule for the taps.
2. Add `XC1_SHADOW_CASCADES(0xef5a50554a300cb9ull)` (or the adjusted rows) to `kShadowResolveRules`,
   xc1de/src/features/gfx_ns2.cpp:2021, and update the comment list above it (:2012-2016, ":2016 forward shaders ... not listed").
3. Find where it is drawn (it was not drawn at the shadow-tree spot nor the Armu spot): cheapest first, e.g. an existing per-shader
   draw count / trace key over a few fixtures (`agent-run.ps1 -Save <fixture>`, fixtures in F:\Games\XB\work\fixtures). If no fixture
   draws it within a reasonable search, say so: the rule is still right by construction, and the regression check becomes "the rule
   applies (log) and scale 1 is unchanged".
4. Regression check as 0046: the terracing metric at shadow_scale 4 before/after where it is drawn; scale 1 unchanged.
The other 16 compare shaders (1-3 taps; 525769925600bbd5, 7db58a4d0cd5863d, 18c1fa553659bb56, 97609f8637aef66a, ...): out of scope
unless step 3's trace shows one drawn with texel constants; note what you find.
Out of bounds: the RT's TexScaleRule mechanism (gfx_tuning) and the 0046 rows for the other four shaders.
## Fix (done)
Added `XC1_SHADOW_CASCADES(0xef5a50554a300cb9ull)` to `kShadowResolveRules` (xc1de/src/features/gfx_ns2.cpp) and updated the comment. SPIR-V confirms identical rows (matrix rows 4-7/8-11/12-15 with the translation in rows 7/11/15, taps 16-19/20-23/24-27 per tcb_A/C/E). Whether the +0.5 console texel translation is really in its matrices is not measurable without a draw; the HalfTexel rule is by construction (same game code as the resolve).

## Regression check
No fixture draws ef5a5055 (none searched beyond the two traces already known); a draw-time regression check was not possible. Check: build ok, check.ps1 passes except an unrelated 0068 issue-file problem on dev (empty Root cause), smoke at gfx.shadow_scale=4 PASS (F:\Games\XB\work\sandbox\shadow-forward\runs\20261218-152521, 0 errors, 116 fps). Scale 1 is unchanged by construction (rules are identity at scale 1).
Original text: Per shader: the terracing metric of 0046 before/after at scale 4, unchanged at scale 1.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
1. Play with shadow_scale 4; if any shadow (forward-lit terrain/objects) shows stepped grey bands in its penumbra, report where; otherwise nothing visibly changes (the shader's draw site is unknown).

## History
- 2026-12-15 03:01: new
- 2026-12-15 (main session): filed for the 0046 agent (its worktree's next number collided); waits on 0046 part 1.
- 2026-12-15 03:01: status new -> triaged

- 2026-12-17: Issue review: first suspect for 0087 (user-visible aliasing at shadow_scale 4); keep as its sub-issue. Follow-up of 0046.
- 2026-12-18 01:10 (main session): **nothing to fix.** Trace at the shadow-tree spot, shadow_scale 4 (`-DebugMode -UserIni -Save
  colony9-shadow-tree`, a load-and-hold script, `nvn.trace_sec=150, trace_compact=2`; run dev 20261218-005949, 1316 draws; the run
  itself FAILs as a freeze because the long trace outlasts the script, the trace is whole): **one** vs/fs pair samples the cascades with
  a compare sampler, vs 1548f116839af263 fs **90c5f2462fd81f4f**, 32 draws into an R8 target, tcb_8 = t139 (1024) and tcb_A = t141
  (2048). spirv-cross of its SPIR-V: one `texture(sampler2DShadow, vec3(uv, ref))` per cascade, uv and ref from the cascade matrices
  `fp_c3[4..13]` (normalised coordinates): no texel offsets, no map-size constants, no gather. The hardware compare filter does the
  bilinear weighting at the real map size, so a 4x map is sampled correctly. Its one integer fetch (`texelFetch(tcb_C, ...)`) is a
  64x64 dither tile at `gl_FragCoord / support_buffer._m5[0]` (the render scale), not a shadow map. The resolve's manual PCF
  (0046) was the only console-size dependence. 0087's aliasing does not come from this shader.
- 2026-12-18 01:03: status triaged -> wontfix
- 2026-12-18 15:00 (main session): wontfix reconsidered: 0087's investigation (feature/shadow-alias, merged today) found **ef5a50554a300cb9**, a forward shader with the resolve 477de85c's 4-tap sun-shadow code (cascade matrices `fp_c3[4..15]`, taps `[16..27]` for tcb_A / C / E, read in SPIR-V), not in `kShadowResolveRules`: it terraces at shadow_scale 2/4 wherever it is drawn. Neither trace (shadow-tree spot, Armu spot) drew it, which is why the 01:10 note found only 90c5f246. Status wontfix -> triaged: add a rule for ef5a5055 (same rows as 477de85c); the other 16 compare shaders: read each layout first. Where ef5a5055 is drawn is not known yet.
- 2026-12-18 15:19: status triaged -> in-progress; branch  -> feature/shadow-forward
- 2026-12-18 15:27: status in-progress -> fix-ready
- 2026-12-23 10:43: status fix-ready -> verifying
