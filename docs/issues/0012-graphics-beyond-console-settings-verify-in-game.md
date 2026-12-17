---
id: 0012
title: Graphics beyond console settings - verify in game
type: feature
status: verifying
severity: S3
area: gfx
found_in: dev@8a37830
branch: feature/xc1de-graphics-settings
plan: docs/plans/xc1de-graphics.md
reports: []
soak:
---

## Summary
Merged into dev 2026-12-11 (it was already installed through the integration build): `[gfx] shadow_scale`, the
`[xc1de]` lib_nx.ini switches (`transparency_res`, `dynamic_res`, `ambient_occlusion`, `ssr`, `bloom`, `god_rays`,
`cloud_shadows`, `post_aa`, `lens_flare`, `lib_nx`), draw / LOD / grass distance from the map data, the F1 Graphics
tab with live Apply, the launcher section. The plan says nothing was verified in game.

## Repro
n/a (feature).

## Expected / Actual
- Expected: each switch changes the picture as described; live ones change on Apply; nothing changes until saved.
- Actual: unverified.

## Evidence
Plan sections "Status (2026-12-10)" and "Status (2026-12-10, later)". `lens_flare` is stored but nothing reads it.

## Root cause
n/a (feature). Design: plan.

## Fix
Merged: commits 9d8173b..83767c4 on feature/xc1de-graphics-settings (merge 369963a into dev).

## Regression check
Unit test `shadow_scale_targets` (run standalone: `nxrt_gfx_tests` crashes at start, issue 0015). The lib_nx rewrite
was unit-checked. Golden images per switch come with 0007; until then: docs/testing/manual-checklist.md (gfx row).

## Diagnostics added
- `[xc1de] gfx_blink` + F2 (debug key: blinks one live effect every 2 s with a label).
- `XC1DE_GFX_POKE_FILE`, `XC1DE_GFX_FADE_PROBE` (debug mode only; raw env: converted by 0004).

## Verify steps
1. F1 > Graphics: set each switch, Apply: the picture changes (AO, SSR, bloom, light shafts, AA), the log says
   `graphics: live: ...`; nothing changes before Apply.
2. `shadow_scale` 2 and 4: sharper shadow edges, no acne; fps acceptable; the log says `shadow maps at Nx`.
3. Draw / LOD / grass distance 2-4 in an open area (Gaur Plain): further detail and grass; note fps.
4. Anything the NS2 build ignores: list it here so it can leave the launcher.

## History
- 2026-12-10: implemented on feature/xc1de-graphics-settings, installed via the integration build
- 2026-12-11 10:50: merged into dev (369963a); converted to an issue; status verifying
- 2026-12-17: Issue review: branch feature/xc1de-graphics-settings predates the 0028 realign (dev history was rewritten), so git cannot show it as merged; the text above says it was merged 2026-12-11. Do not trust the branch field.
