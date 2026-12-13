# XC1 DE NS2: graphics enhancement settings (draw distance, grass radius, LOD, shadows)

## Context

The port now runs at 60/90/120 fps with FSR 3, anisotropy and texture LOD bias, but nothing extends what the game draws:
draw distance, object/map LOD distance, grass and foliage radius, shadow distance and resolution all stay at console values.
A repo-wide search found no setting and no reverse-engineering notes for any of these in XC1 DE. The runtime has two
precedents: Pokopia's `view_distance`, `lod_distance` and `quality_preset` (CONFIG.md:185-189) and Fortune's Weave's
`shadow_size` (`games/fefw/fefw_res.cpp:308`). It also has an F1 Graphics tab already wired for quality hooks
(`kDisplayOptQuality`, `play_game.h:72,103`), which XC1 DE NS2 does not use: `games/xc1dens2` registers no `GamePlay`.

Goal: give players a "beyond console" graphics tier. Every new knob defaults to the console value and changes nothing
unless set. The fps work (`arm_frame_rate_ns2`, `xc1de/src/xc1de_boot.cpp:1430-1655`) is the template.

Decisions made with the user:
- Prefer no re-lift. Use guest data writes and `fn_lookup`/`fn_register` vtable wrappers first. Add entry or mid hook
  sites to `xc1de/sites/sites-main.txt` (one re-lift at Set up) only where nothing else reaches the value.
- UI: launcher **and** the F1 Graphics tab, applied live where the game allows.

## What is already known (from exploration)

- `romfs/monolib/shader/lib_nx.ini` (4.7 KB, plain text, loaded by `main` at `/monolib/shader/lib_nx.ini`) holds
  render-quality switches: `shadowHalf=on`, `TransReduction=on` with `trans_red_scl*=0.5`, `red_Auto`/`red_AtMin*`
  (dynamic resolution), `ssao`, `tssao*`, `ssr*`, `dof`, `ao_av_FadeOutStart/Distance`, `cam_near`/`cam_far`
  (0.1 / 80000), `gpucount=64`. It has **no** draw-distance, LOD or grass keys.
- The romfs mod overlay already exists (`runtime/src/services/fs_romfs.cpp:149-725`, `[fs] mods` folder, LayeredFS
  layout), so a replacement `lib_nx.ini` can be served without touching game files.
- Rodata string anchors in `main` for the static analysis. Get code refs with `work/fps120/ptr.py`:
  - Map LOD: `mapLod1..5`, `maplodlist%02d%02d`, `GimmickMapLodUpdater`.
  - Object LOD: `LODOBJ`, `LODOBJ2`, `LODSTOP`, `s1..s5LODSTOP/LODtype/LODsub`, `lodid`, `aLOD1`, `bLOD1/2`, `glod`.
  - Distance tiers: `far1..far6`, `setDispOffArea`, `clipList`.
  - Camera: `t3dFar`, `t3dCurFar`, `t3dOldFar`, `setNearfar`, `camAtr/NearFar`, `cam_far`.
  - Distance fade, the likely grass and foliage path: `gFadeParamCenter`, `gFadeParamMul`, `gDistAlpha`,
    `ENABLE_DIST_ALPHA`, `gClipParam`.
  - Shadows: `gTShadow`, `shadowHalf`, `shadowRaytraceDistance`, `ENABLE_FULL_SCREEN_SHADOW`.
  - There are no "grass", "foliage" or "plant" strings, so grass has to be found through the distance-fade uniforms
    or the map loader.
- Existing settings object: entry `main+0x844120`, `[self+8]` is the settings object. The `XC1DE_SETTINGS_SCAN` code
  at `xc1de_boot.cpp:3169-3202` matches lib_nx.ini values in it. It is from the old 3.0.1 binary and is not armed on
  NS2, but the value-matching method carries over.
- Host-side levers: the per-shader uniform patch path at `runtime/src/gfx/nvn/nvn_replay.cpp:3150-3244`
  (`ufs_scale_for` at :1753 is fragment-only, one shader, multiply-only, no ini key), and the shader hash lists
  (`fs_list_matches`, :4105). Shadow maps are never scaled host-side (`nvn_gpu_texture.cpp:857`, power-of-two skip).
- Performance: at 120 fps the render thread is already the limit (`work/fps120/PLAN.md:42-47`). Every distance knob
  costs frame time, which the UI hints must say.

## Plan

### Phase 1: lib_nx.ini overrides (no reverse engineering, ships first)

Generated, not shipped: no game bytes go in the repo (INVARIANTS rule 3).

1. New `[xc1de.lib_nx]` ini section. Each `key = value` overrides that key in the player's own `lib_nx.ini`.
2. Implement it at runtime in a new `xc1de/src/xc1de_gfx_ns2.cpp`:
   - At boot, before the game opens the file, read `<romfs>/monolib/shader/lib_nx.ini`.
   - Apply the overrides line by line, keeping order and unknown lines.
   - Write the result to `<install>/mods/.xc1de-gfx/romfs/monolib/shader/lib_nx.ini` and add it as the
     highest-priority layer.
   - First check how `fs_romfs.cpp` builds its layer list at mount (`read_mod_layers`, `overlay_dir`). If it cannot
     take a generated layer at that point, add a small API there: `nxrt::fs::add_overlay_file(romfs_path, host_path)`.
   - With no overrides set, generate nothing.
3. Named settings mapped onto these keys. Each one is a no-op at its default.
   - `[xc1de] shadow_quality`: `console` | `full`. `full` sets `shadowHalf=off`.
   - `[xc1de] transparency_res`: `console` | `full`. `full` sets `TransReduction=off`.
   - `[xc1de] dynamic_res`: `console` | `off`. `off` sets `red_Auto=off`, which overlaps `lock_render_size`;
     document which one wins.
   - `[xc1de] ambient_occlusion`: `console` | `high`. `high` raises the `tssao*` and `ao_av_FadeOutStart` values.
4. Verify each key in game before exposing it. NS2 may ignore some of them, so log the overrides that were applied.
   A key that shows no visible change gets dropped from the UI, but stays usable through `[xc1de.lib_nx]`.

### Phase 2: static analysis to find the distance parameters (research, no shipping code)

Work in `work/gfx/`, reusing the `work/fps120/*.py` tools (`ptr.py`, `xref.py`, `movconst.py`, `fieldref.py`,
`bl.py`, `vtables.py`, `disasm.py`) and the same Python (`F:\Games\XB\app\tools\python\python.exe -I`).

Live-probe aid, built first: `XC1DE_GFX_POKE_FILE=<path>`, a text file re-read every 500 ms.
- Lines look like `main+0xADDR f32 = 2.0`, `main+0xADDR f32 *= 2`, or `ptr main+0xG +0x1A0 f32 *= 2` (one
  dereference of a global).
- Read-only pages are made writable with `nxrt::mem::protect` before the write.
- Every write is logged with the old and new values.
- This lets candidates be confirmed in game without a rebuild for each guess, the way `skip_fs_file` and
  `hot_state_file` work in the NVN layer. Development only: env var, no launcher field.

Targets, in priority order. For each one record the address, its kind (rodata constant, .data global, struct field,
per-map file data), its writer and readers, and how to reach it without a re-lift:

| # | target | start from |
|---|---|---|
| A | Object draw distance (how far placed objects and NPCs are drawn) | `far1..far6`, `setDispOffArea`, `clipList`, `LODOBJ`, `LODSTOP` |
| B | Map/terrain LOD switch distances | `mapLod1..5`, `maplodlist%02d%02d`, `GimmickMapLodUpdater` |
| C | Grass and foliage radius / fade | who fills `gFadeParamCenter`, `gFadeParamMul`, `gDistAlpha` (uniform lookups by name, then the values written) |
| D | Camera far plane that is actually used for culling | `t3dFar`/`t3dCurFar`, `setNearfar`, `cam_far` |
| E | Shadow distance (cascade split / range) and shadow map size | `gTShadow` users, the shadow render-target allocation (power-of-two depth target) |

- Output: `work/gfx/FINDINGS.md`, an address table plus the method used, in the style of `work/fps120/PLAN.md`.
- For each target, include a build check: a relocated vtable slot or a known constant that must match before arming,
  as `arm_frame_rate_ns2` does at :1597-1616.
- If C's values are only reachable in uniform blocks (written per draw, not stored where the CPU can reach them),
  fall back to Phase 4.

### Phase 3: distance settings (game side)

Add these to `xc1de/src/xc1de_gfx_ns2.cpp`, called from `main()` next to `arm_frame_rate_ns2`
(`xc1de_boot.cpp:3973`). Same structure as the fps code:
- a worker thread waits for the build check, then arms;
- the original value is read and stored, and the target is applied as original × multiplier;
- the setting re-applies if the game rewrites the value (map change);
- one log line says what was armed, or why not.

Settings (doubles through `nxrt::config_get_double`, clamped):
- `[xc1de] draw_distance`: 1.0–4.0, 1 = console (A, plus D if culling uses it).
- `[xc1de] lod_distance`: 0.25–8; unset follows `draw_distance` (B, and the object part of A).
- `[xc1de] grass_distance`: 1.0–4.0 (C).
- `[xc1de] shadow_distance`: 1.0–3.0, and `[xc1de] shadow_size`: 0 = game, or 2048/4096 (E). Only if E finds the
  allocation; otherwise leave it out.
- `[xc1de] quality_preset`: `console` | `high` | `ultra`.
  - `high`: distance ×1.5, LOD ×1.5, grass ×1.5, `shadowHalf` off, anisotropy 8, `lod_bias` -0.5.
  - `ultra`: ×2 / ×2 / ×2, anisotropy 16, `lod_bias` -1.
  - An explicit key wins over the preset (Pokopia's rule, CONFIG.md:185).

Live application: values stored in a global or struct field and re-read each frame apply live. Values read only at
map load apply at the next area change; the hint says so.

Hooks: prefer `.data` writes and `fn_register` wrappers on vtable-called functions. If a target needs an entry or mid
hook, add the address-only line to the tracked `xc1de/sites/sites-main.txt` (allowed by INVARIANTS rule 3: no
`patch` lines there). Note in the release notes that Set up re-lifts once.

### Phase 4: host-side uniform override (fallback for grass fade and fog)

Generalise the uniform patch path at `nvn_replay.cpp:3214-3230`:
- Any stage, several entries, and either "set" or "multiply" on a word.
- Keyed by stage, shader hash prefix, block and word, from `[nvn] ubo_patch_file` (hot-reloaded like
  `skip_fs_file`, :539-568).
- Keep `ufs_*` working for Pokopia.
- `xc1de_gfx_ns2.cpp` can then feed `grass_distance` into the grass shaders' fade uniforms when C has no
  CPU-side home. The same mechanism gives an optional `[xc1de] fog_strength` like Pokopia's.

Only build this if Phase 2 shows it is needed.

### Phase 5: UI

**Launcher**: a new "Graphics" section in `launcher/src/pages/settings.js` SECTIONS (file `game`, sec `xc1de`):
- `quality_preset` (select), `draw_distance`, `lod_distance`, `grass_distance` and `shadow_distance` (selects:
  Console / ×1.5 / ×2 / ×3 / ×4).
- `shadow_quality`, `transparency_res` and `dynamic_res` (toggles or selects).
- Labels and hints in `launcher/src/locales/en.js`, each hint stating the performance cost.
- Reuse the unused leftover keys there (`settings.quality*`, `settings.shadowSize*`) where they fit; delete the rest.

**F1**: register a `GamePlay` for XC1 DE NS2:
- In `runtime/games/xc1dens2/xc1dens2_core.cpp` `core_info()`, set `g.play` with
  `display_options = kDisplayOptQuality`, `frame_update = 0` (the external frame boundary is used,
  `play.cpp:324`), `quality_preset` (maps the names onto `DisplaySettings`), and `settings_changed` (pushes
  `view_distance` and the rest into the xc1de setters).
- The xc1de side exposes the setters through a small header (`xc1dens2_game.h`) so the runtime module needs no xc1de
  internals.
- Map the F1 `[display] view_distance` onto `draw_distance`. `[xc1de]` keys in `nxrt.ini` win over F1 (the existing
  rule, `docs/SETTINGS.md`).
- First confirm that registering `play` with `frame_update = 0` leaves F1, input and the frame boundary as they are
  today (`play.cpp:1648`).

**Docs and config**, for every new key:
- a row in `third_party/fefw-recomp/runtime/docs/CONFIG.md` and in `config/keys.tsv`;
- a line in `docs/SETTINGS.md`'s "most likely to touch" table for the preset;
- passes `tools/ci/config_table.py --check`;
- the `TODO-XC1DE.md` roadmap updated.

## Critical files

- New: `xc1de/src/xc1de_gfx_ns2.cpp` (lib_nx overrides, poke-file probe, distance settings), `work/gfx/FINDINGS.md`
  and analysis scripts.
- `xc1de/src/xc1de_boot.cpp`: one call next to `arm_frame_rate_ns2`. Add the new file to the xc1de CMake target.
- `third_party/fefw-recomp/runtime/src/services/fs_romfs.cpp`: a generated overlay file, if needed.
- `third_party/fefw-recomp/runtime/games/xc1dens2/xc1dens2_core.cpp`, `xc1dens2_game.h`: the GamePlay table.
- `third_party/fefw-recomp/runtime/src/gfx/nvn/nvn_replay.cpp`: Phase 4 only.
- `launcher/src/pages/settings.js`, `launcher/src/locales/en.js`, `third_party/fefw-recomp/runtime/docs/CONFIG.md`,
  `config/keys.tsv`, `docs/SETTINGS.md`.

## Verification

- **Stock check**: with every new key unset or at 1, log the watched addresses' values and the lib_nx.ini bytes the
  game reads. They must be identical to a run without the feature, and no overlay file is generated.
- **Recognition check**: the log names what was armed. On a different `main`, it says "not armed" and writes nothing.
- **Visual A/B**: for each knob at ×1 and ×2, take screenshots from fixed spots:
  - Colony 9 overlook toward Gaur Plain (draw distance, LOD);
  - Gaur Plain and Satorl Marsh grass (grass radius);
  - Makna Forest (foliage, shadows);
  - Eryth Sea (far plane).

  Use `XC1DE_GFX_POKE_FILE` during Phase 2, then the real keys.
- **Live check**: change the F1 preset in game. Values that should apply live change on the next frame (log line);
  map-load values change after an area change.
- **Cost**: `[gfx] log_fps = 1` frame times at 60 and 120 fps for console / high / ultra, recorded in FINDINGS.md and
  reflected in the hints.
- **Stability**: a save load and three area transitions at `ultra` with no crash. Watch for the 120 fps load-time
  issue already guarded at `xc1de_boot.cpp:1490+`.
- **Build checks**: launcher build; `tools/ci/config_table.py --check` passes; the launcher Save round-trips every
  new field into `nxrt.ini` and back.

## Status (2026-12-10)

Uncommitted on `feature/xc1de-graphics-settings` (branched from `feature/xc1de-120fps` bdeffc9). Nothing verified in game yet.

- **Phase 1 done** (`xc1de/src/xc1de_gfx_ns2.h`, `fsapi::add_romfs_overlay` in `fs_romfs.cpp`): `[xc1de] shadow_quality`,
  `transparency_res`, `dynamic_res`, `lib_nx`, plus on/off switches `ambient_occlusion`, `ssr`, `bloom`, `god_rays`,
  `cloud_shadows`, `post_aa`, `lens_flare`, `depth_of_field`. The rewrite was unit-checked against the real lib_nx.ini (CRLF kept,
  repeated keys rewritten, missing keys appended, no overrides = identical bytes).
- **Shadow resolution, host side**: `[gfx] shadow_scale = 1|2|4` (`compute_shadow_scale` in `nvn_gpu_texture.cpp`; test
  `shadow_scale_targets`). XC1 DE NS2's shadow maps, from the F11 texture dump: 4x 2048, 8x 1024, 4x 256, square D16.
  Only square power-of-two depth targets of at least 256 scale, by a whole factor, at most 8192 per side; `render_scale()` reports
  scaling on so the support buffer carries the scale. `nxrt_gfx_tests.exe` crashed at startup on this machine (even `--list`), so
  the test's checks were run against the function's source in a standalone build (14/14 pass).
- **Launcher**: "Graphics (beyond console)" section (`settings.js`, `en.js`, `locales/template.json`); `dynamic_res` left out
  (overlaps "lock render size").
- **Phase 2 (research)**: no named draw-distance / LOD globals in main; the lead is the instanced groups' distance fade
  (`work/gfx/FINDINGS.md`, `XC1DE_GFX_FADE_PROBE`, `XC1DE_GFX_POKE_FILE`).
- **Integration build**: the diff applied cleanly onto dev 2b8dbda in a detached worktree (`.claude/worktrees/xc1de-gfx-integ`).
  The two development probes return unless `nxrt::config_debug_enabled()` (dev's debug mode; merged in 1358575).

### To verify in game
1. With the switches set, the log shows `graphics: lib_nx.ini ...` and `generated layer xc1de-graphics: 1 file(s), 1 replaced`;
   compare screenshots per switch, drop from the launcher any the NS2 build ignores.
2. `[gfx] shadow_scale = 2` / `4`: log `shadow maps at Nx their size`; check shadow edges, acne/peter-panning, fps and VRAM.

## Status (2026-12-10, later): F1 tab and live changes

- **The parser** (fn `0x672540`, `work/gfx/FINDINGS.md`) skips `shadowHalf`, `dof`, `gamma`, `cube`, `lutnum`, `luttex1/2`: the
  `shadow_quality` and `depth_of_field` settings had no effect and are gone. `lensFlare` is stored (S+0xd1e) but nothing in main
  reads it: `lens_flare` stays an ini key only.
- **F1**: `GamePlay::graphics_options` (runtime `play_game.h`): the base Graphics tab draws a game's options with its own rows,
  "Apply & Save" writes changed ones to nxrt.ini (`config_write`) and calls `option_saved`. XC1 DE registers a GamePlay with only
  these fields (`xc1de_gfx::game_play_table`), so play mode is otherwise as without one.
- **Live**: `[gfx] shadow_scale` through `gfx::tuning().shadow_scale`; `attach_targets` remakes a shadow map at the new size at
  its next pass (`tex_rescale(..., settings)`: going back to 1 does not block it). AO (`tssao`), `ssr`, `bloom`, `godray`,
  `AntiAliasing`: written into S = [[main+0xc0fd10]+0x70] after checking the build (key table through its GOT slot) and S
  (`AA_Sharpness`, `ao_av_FadeOutStart` as in the file), then each post-effect slot [R+0x1a0+8i] that matches S gets an
  impossible mode in +0x74c, so fn 0x70ae20 copies the switches again on the next frame.
- To verify: each live switch visibly changes on Apply (log `graphics: live: ...`), shadow resolution changes without a restart
  (log `shadow maps at Nx`), and nothing changes until a setting is saved.
