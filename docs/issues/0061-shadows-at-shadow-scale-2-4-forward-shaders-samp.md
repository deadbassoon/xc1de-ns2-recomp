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
