---
id: 0061
title: Shadows at shadow_scale 2/4: forward shaders sampling the cascades with a compare sampler use console map sizes
type: bug
status: triaged
severity: S4
area: gfx
found_in: dev@477f590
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
Console map sizes baked into the shaders' constants (as 0046 part 1).

## Fix
xc1de-feature, after 0046 part 1 merges: identify the forward shaders (0046 run I trace), read their uniform layouts, add rules
for them with the same mechanism; check each in game at shadow_scale 4 (mask / crop method of 0046) and scale 1 unchanged.

## Regression check
Per shader: the terracing metric of 0046 before/after at scale 4, unchanged at scale 1.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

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
