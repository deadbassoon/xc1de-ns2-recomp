---
id: 0063
title: Set cache: ~1,430 descriptor set misses a frame (cache emptied per submission, uniform offsets in the key)
type: feature
status: resolved
severity: S3
area: fps
found_in: dev@477f590
branch: feature/set-cache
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
Found by issue 0059 (runs of feature/set-skip @ 96fa12f, perf_rotate, film-0027, 120 fps, ~1,850 draws/frame, `[nvn] replay_stats`).
The descriptor-set time of the replay is not in the repeats 0059 skipped (those are cheap) but in the misses: of ~2,660 set builds a
frame ~1,430 miss the set cache and ~90 more miss with the inputs of their layout's last build; `alloc+update` is 0.20-0.22 us/draw
(~0.4 ms/frame of the 1.24 ms sets zone, unpinned). Two causes are visible in the counters:
- the set cache is emptied during the frame (`g_set_cache.clear()` at the start of each submission, `nvn_replay.cpp`): 256 texture
  sets a frame are built again only because of that (line `texture sets built/frame by what changed: ... set cache emptied 256`);
- uniform buffer sets carry the buffer offset in their key (0052's `miss_uboofs` class): a set per offset. Almost no program pushes
  set 0 here (`sets/frame` 2,660 vs 2,600 cached-path builds), so `[nvn] push_uniforms` does not apply to them: find out why
  (device limit, a binding that is not a buffer), or use dynamic offsets.
Also ~400 hit+same builds a frame are sets with buffers or storage images (0059 does not cover them: building them has effects).
Next: an investigator reads why push_set0 is off for most layouts and whether sets can outlive a submission.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence
Investigator, 2026-12-15/16, worktree feature/set-cache @ fdbc06e (= dev 70869d4). Line numbers are of that tree.
Runs (RTX 4090, `[nvn] replay_stats 600`, perf_rotate unless named; settings off their defaults from `summary.json`):
- B0 `set-skip/runs/20261215-024243` (DLL 96fa12f, clean; `-Set xc1de.fps=120, debug.enabled=1, nvn.replay_stats=600,
  sched.render_place=3, nvn.set_skip=0`): 1,851 draws/frame, sets 0.65 us/draw (alloc+update 0.19), sets/frame 2,688, 43.6 % cached;
  set builds 2,691 = hit+same 878, hit other 295, miss with last inputs 92, miss 1,427. Log: `uniform buffers: descriptor sets
  ([nvn] push_uniforms = false, VK_KHR_push_descriptor yes, 32 push descriptors a set)`; `set 0 pushes/frame: full 0 ...`.
- `set-skip/runs/20261214-222147` (same DLL, set_skip on): texture sets built by what changed: set cache emptied 257/frame.
- 0049's pair, colony9 fixture (DLL e384726): off `replay-small-fixes/runs/20261214-145459` sets/frame 2,287, 41.2 % cached;
  on `.../20261214-150014` (`nvn.push_uniforms=1, nvn.ubo_only_rebind=1`) 1,607 draws, sets/frame 2,163 of them 1,102 pushes
  (full 862 + delta 240, 32 none), 25.5 % cached, alloc+update 0.11 us/draw (0.26 off), sets 0.65 (0.81 off).
- `perf-survey/runs/20261214-140833` (55194a0, 240 fps, push on): 1,859 draws, sets 0.68, alloc+update 0.12 us/draw.
- In every push-on run: 0 lines `a program's uniform set ... is not pushed` (the check logs the first 4).
- P1 `set-cache/runs/20261215-235930` (this investigation): the same DLL as B0 (set-skip build 96fa12f, clean), perf_rotate film-0027,
  PASS, errors 0, `ma0101` loaded, `loaded` shot present; `-Set xc1de.fps=120, nvn.replay_stats=600, sched.render_place=3,
  nvn.push_uniforms=1, nvn.ubo_only_rebind=1`, debug.enabled=1 (agent-run), `NXRT_NVN_SET_SKIP=0` (env; dev's keys.tsv has no set_skip
  row; `skipped 0 more (set_skip)` confirms it off). Steady state (4 windows): 1,832-1,866 draws/frame (B0 1,821-1,863); **replay
  4.25-4.33 ms/frame (B0 4.62-4.69), draw setup 2.92-2.98 (B0 3.22-3.28); sets 0.50-0.51 us/draw (B0 0.65-0.66), alloc+update 0.07
  (B0 0.19-0.20)**; pushes 1,008-1,027 full + 248-254 delta + 67-68 none a frame; 146-152 ubo-only draws; set builds 1,166-1,190 =
  hit+same 476-486, hit other 187-195, miss with last inputs 77-78, miss 425-431 (B0: 92 + 1,427). The "texture sets built by what
  changed" line counts only with set_skip on (all 0 here). Fps not compared (OBS attached, displays possibly at 60 Hz).

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->
**Q1, why set 0 is not pushed.** [read in code + measured] Not a device limit and not the layout shape: `[nvn] push_uniforms` is
**off by default** (`nvn_pipeline.cpp:692-700`, `config_get_bool("nvn","push_uniforms",false)`; keys.tsv:309), set so in HANDOVER 71
("measured neutral"). The per-layout test (`nvn_pipeline.cpp:808-818`: every set-0 binding a single UNIFORM/STORAGE buffer, count <=
`maxPushDescriptors`) passes for every program seen: the device pushes 32 a set and no push-on run logged a refused layout. 0049
re-measured the keys (`push_uniforms` + `ubo_only_rebind`) at -0.15 us/draw alloc+update (-0.25 ms/frame at ~1,600 draws) and left
the defaults off only for want of an equal-picture pair and a validation run (0049 History, 2026-12-14). Set 0 holds every UBO of
the program, whose offsets are the game's per-draw uniform ring: with sets that is a new set per draw (the ~1,430 misses are mostly
these: with push on, perf_rotate's misses fall from ~1,519 to ~505 a frame, P1 vs B0, same DLL).

**Q2, can sets outlive a submission.** [read in code] Three things make `g_set_cache.clear()` (`nvn_replay.cpp:8709`, each
submission; `:9030`, pipeline reset) necessary today:
1. Set lifetime: every set comes from `Frame::alloc_set` (`nvn_gpu.cpp:659`), the pools of the submission slot. The slot is reset
   (`vkResetDescriptorPool`, `nvn_gpu.cpp:525`) when it is acquired again, 72 submissions later (`kSlots`, `nvn_gpu.cpp:47`,
   ~11 submissions a frame), after waiting only for that slot's own serial: a later submission that bound the set may still run.
2. Handle reuse: the key (`build_set`, `nvn_replay.cpp:3265-3267` and every `mix(...)`) hashes raw handles (VkImageView, VkSampler,
   VkBuffer, VkBufferView, VkPipelineLayout) plus offsets and layouts. Views and buffers are destroyed through `defer_destroy` (texture
   re-creation `nvn_gpu_texture.cpp:1798`, buffer views `:3168`, `:3225`, pool copies `nvn_gpu_pool.cpp:270`, `Device::destroy_image`
   / `destroy_buffer` `vk_device.cpp:1305`, `:1355`); a new object can get the same handle value afterwards, and a long-lived entry would
   then answer a set that points at the destroyed one. Within one submission no destroy runs between lookups (retire runs in
   `acquire_slot`), so today's per-submission cache never sees this.
3. Per-submission memory in set 0: support buffer, push-constant buffers, patched / unaligned / TSR-jittered UBO copies are
   `F->upload` allocations of the slot (`nvn_replay.cpp:3283-3405`); a set over them is worth nothing in the next submission.
None of the three applies to sets whose bindings are all combined image samplers (the texture sets): their views and samplers are
long-lived objects of the texture / sampler caches, and the key already contains view, sampler and image layout. Those sets can live
across submissions if (a) they are allocated from pools the replay retires only after the last submission that could bind them has
completed, and (b) the cache is emptied whenever an object a set can reference is destroyed (a destroy epoch), and on pipeline reset.
Sets with buffers stay per submission (or pushed, Q1).

**Q3, dynamic offsets.** [read in code + guess for other drivers] Not recommended. Push descriptors already remove the per-draw set
(and `lean_draws` pushes only the changed bindings, `push_set0` `nvn_replay.cpp:4018`); every target driver has VK_KHR_push_descriptor
(NVIDIA, AMD, Intel, RADV on the Deck) [guess, from driver feature lists]. Dynamic UBOs would cap set 0 at
`maxDescriptorSetUniformBuffersDynamic` (NVIDIA 15, AMD Windows 8, RADV 16 [guess]) for all stages together, need all offsets on every
bind, still miss whenever a buffer (pool copy vs upload copy) or range changes, and need a second set-0 layout path. Keep it as the
fallback only for a device without push descriptors (none in sight).

## Fix
Step A DONE 2026-12-16 (feature/set-cache, commit "push_uniforms and ubo_only_rebind on by default"). Step B not started (left as described). Two steps, each behind its own key, A first (it is the size of the problem; B is the remainder). RT = `third_party/fefw-recomp/runtime`.

**Step A: push set 0 by default** (takes over 0049 item 3; 0049 then resolves without it - decision recorded below).
1. `RT/src/gfx/nvn/nvn_pipeline.cpp:694`: default of `push_uniforms` `false` -> `true`; rewrite the comment above it (`:688-691`)
   to cite 0049 / 0063 (alloc+update 0.26 -> 0.11 us/draw, sets 0.81 -> 0.65). `RT/src/gfx/nvn/nvn_replay.cpp:365`: default of
   `ubo_only_rebind` `false` -> `true`, comment `:361-363` likewise. `config/keys.tsv:309` and the `ubo_only_rebind` row: default
   `true`, text "default on since 0063 (measured -0.15 us/draw)". A device without VK_KHR_push_descriptor keeps sets (`:696`, as now).
2. Checks 0049 asked for (the reason it stayed off): (a) a still-scene shot pair with keys `nvn.push_uniforms=0,nvn.ubo_only_rebind=0`
   vs defaults, with a deterministic scene: `tests/tt/save_pictures_0011.tt` (menus, no battle; 0049's `shots_pair_0049.tt` loads into
   a live fight and so differed by game state); compare the shot pairs (mean per-pixel difference, or `tools/test/compare.py` if it
   exists by then): within the noise of two shots of one run; (b) one run with the Vulkan validation layer if the SDK is installed
   (`-Set gfx.validation=1`, a debug key); if not, record that it was not available. (c) perf_rotate film-0027 at 120 with
   `nvn.replay_stats=600`: `set 0 pushes/frame` non-zero, alloc+update <= 0.12 us/draw.

**Step B: texture sets live across submissions** (`[nvn] set_cache_keep`, default `false` = today; flip only if B's run shows the gain).
1. New header `RT/src/gfx/nvn/nvn_set_cache.h`: move `SetCache` (`nvn_replay.cpp:185-217`) there unchanged and add
   `struct KeptSetCache { SetCache map; uint64_t epoch = 0; size_t cap = 8192; uint64_t flush_epoch = 0, flush_cap = 0, flush_reset = 0; }`
   with `bool stale(uint64_t now_epoch) const` and `void note_flush(int why)`. Pure logic, no Vulkan calls (unit-testable).
2. Destroy epoch: `RT/src/gfx/nvn/nvn_gpu_internal.h` + `nvn_gpu.cpp`: `uint64_t descriptor_epoch()` (atomic load, acquire) and
   `void bump_descriptor_epoch()` (fetch_add, release). Call `bump_descriptor_epoch()` immediately BEFORE every vkDestroyImageView /
   vkDestroySampler of the NVN layer: `nvn_gpu_texture.cpp:1799, 2706, 2743, 2746, 2748, 2753`, and in `Device::destroy_image`
   (`RT/src/gfx/vk_device.cpp:1305`; it is outside nvn: give Device a `std::function<void()> on_view_destroy` hook set by nvn_gpu
   init, or an `extern std::atomic<uint64_t>` in vk_gauges.h next to the gauges - pick the gauge file, it is already shared).
   Buffers and buffer views need no bump: kept sets hold none (step 3).
3. `ProgLayout` (`nvn_pipeline.h:44-68`): add `bool keep_set[4] = {};` In the layout build (`nvn_pipeline.cpp:756-806`) set
   `keep_set[s] = (s != 0 && has_set[s] && every binding of s is VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER)` (storage images
   and texel buffers excluded: the early-z scratch view and shadow buffers are per-run objects).
4. Kept pools, `nvn_gpu.cpp`: `VkDescriptorSet alloc_kept_set(VkDescriptorSetLayout)` - like `Frame::alloc_set` (`:659-688`) but
   from `g->kept_pools` (grown with `new_dpool()`, `:331`); `void retire_kept_sets()` - moves `g->kept_pools` into a
   `defer_destroy([pools]{ for (p : pools) vkResetDescriptorPool(...); push back to g->kept_free; })` (defer_destroy runs once every
   submission made so far, and the one being recorded, has completed: exactly the last possible use) and starts a new generation
   from `g->kept_free`. Keep `vk_gauge_descriptor_sets()` balanced. Destroy all kept/free pools at shutdown.
5. `build_set` (`nvn_replay.cpp:3796-3849`): when `keep_on() && pl.keep_set[set]`: (i) if `g_set_keep.stale(descriptor_epoch())`
   -> flush (map.clear(), `retire_kept_sets()`, remember the epoch, count `flush_epoch`); (ii) `find` in `g_set_keep.map`; hit ->
   `++g_rs.set_hits; ++g_rs.keep_hits`, return; (iii) miss -> if `used >= cap` flush (count `flush_cap`), `alloc_kept_set` instead of
   `F->alloc_set`, update (template or writes, same code), `put`. Other sets: unchanged (`g_set_cache`, cleared per submission at
   `:8709`). At `:9030` (pipeline reset, layouts die) flush the kept cache too (count `flush_reset`).
6. `[nvn] replay_stats`: one more line `nvn.rstats: kept sets/frame: hits H, misses M, flushes epoch E cap C reset R (set_cache_keep on|off)`
   next to the `set 0 pushes` line (`nvn_replay.cpp:887-890`). Reuse feature/set-skip's "texture sets built by what changed" counter
   (its `kSwCache` class, `nvn_set_skip.h` on that branch) only if cherry-picking it is cheap; the kept line is enough to judge B.
7. Debug key `[nvn] set_cache_keep_check` (kDebugKeys, `RT/src/diag/config.cpp`): on a kept hit, also record the writes (the `D`
   vector of the stats code at `:3812-3818`) per key in a side map at put, and compare on hit; mismatch -> `NXLOG_W("nvn.setkeep", ...)`
   (first 20) and a counter in the kept line. Guards hash collisions (the key is a 64-bit FNV of raw handles, now living for seconds).
8. keys.tsv rows for `set_cache_keep` (default false) and `set_cache_keep_check` (debug); MODIFICATIONS.md line.

**Expected** A [measured, P1 vs B0, same DLL]: sets 0.65 -> 0.51 us/draw (alloc+update 0.19 -> 0.07), replay -0.35 ms/frame at
~1,850 draws (4.65 -> 4.29); 0049's colony9 pair agrees (-0.16 us/draw). B [estimate]: what is left after A is ~505 misses/frame at ~0.26 us each (P1: 0.07 us/draw x 1,850 / 505), 0.13 ms/frame
in all; a kept cache answers at most the texture-set part of it - 257/frame were "set cache emptied" in perf_rotate (push off) - so
~0.05-0.07 ms/frame, ~0.03 us/draw, and only while the epoch does not move every frame (texture streaming destroys views: the
kept line's `flushes epoch` must be well under 1/frame in perf_rotate's measured turns, else B gains nothing and stays off).

## Regression check
Step A results (DLL feature/set-cache 0e8f226, RTX 4090, ini reference, OBS attached, other agents building: CPU numbers only):
- Still-scene pair, save_pictures_0011 film-0027, 110 s: defaults (push on) `set-cache/runs/20261216-002445` PASS errors 0; `-Set nvn.push_uniforms=0,nvn.ubo_only_rebind=0` `.../20261216-003333` PASS errors 0. Log lines confirm "pushed with each draw" vs "descriptor sets". `list1` shots compared: visually identical (same list, thumbnails, text); mean abs per-pixel diff 1.52/255, 6.5 % of pixels differ > 8, which is the animated cloud background and selection pulse (no two-shots-of-one-run baseline taken: not a pixel-exact test).
- perf_rotate 120 fps, defaults `.../20261216-003711` (-Set xc1de.fps=120,nvn.replay_stats=600,sched.render_place=3; 150 s so no PERF_END result.json: agent-run FAIL "no testtools result.json", errors 0, ma0101 loaded): `set 0 pushes/frame: full 977 delta 242 none 69 (push_uniforms on, ubo_only_rebind on)`, alloc+update 0.09-0.10 us/draw (<= 0.12), sets 0.64-0.71 (contended by parallel builds; P1 0.51). Before: 0 pushes, alloc+update 0.19-0.20 (B0 run).
- Validation (Vulkan SDK 1.4.363.1 present): `.../20261216-004253` save_pictures_0011 with `-DebugMode -Set gfx.validation=1`: 8 errors, all one VUID (geometry shader ClipDistance+CullDistance sum > maxCombinedClipAndCullDistances, vkCreateGraphicsPipelines), none about push descriptors or descriptor sets. Menu scene only; not compared against a validation run of off.
- Unit test `RT/tests/gfx/test_nvn_set_cache.cpp` (model: feature/set-skip's `test_nvn_set_skip.cpp`): SetCache put/find/clear/grow
  as before; KeptSetCache: stale after an epoch bump, flush at cap, a flushed key misses, counters count each cause.
- agent-run perf_rotate film-0027, 120 fps, `nvn.replay_stats=600`: A: `set 0 pushes/frame` > 0 with defaults (0 before);
  B with `nvn.set_cache_keep=1,nvn.set_cache_keep_check=1`: `kept sets/frame hits` > 0, `0 mismatches`, errors 0, `loaded` shot is
  Colony 9. A save_pictures_0011 run with B on (texture-heavy menus, many view creations) for the epoch path.

## Open decisions (for the user / main session)
- Step A moves 0049 item 3 here; 0049 can resolve on its item 2 alone. If the main session prefers it in 0049, do A there and B here.
- Step B is worth ~0.03-0.05 us/draw at best: implement only after A is measured, and keep it off if the epoch flushes every frame.

## Diagnostics added
None (no probe added; existing `[nvn] replay_stats`, `gfx.validation` used).

## Verify steps
1. Install the build; play a field area (Colony 9) for a minute: the picture is as before (menus, characters, grass, shadows).
2. Dev panel / log: `nvn.pipe: uniform buffers: pushed with each draw` and `set 0 pushes/frame` non-zero; CPU zone "sets" (rstats us/draw) about 0.1 us/draw lower than with `nvn.push_uniforms=0`.

## History
- 2026-12-15 04:56: new
- 2026-12-15 (main session): moved from feature/set-skip (filed there as 0060, a number dev had taken).
- 2026-12-15 07:42: status new -> triaged
- 2026-12-15 (main session): 0059 closed wontfix; its replay_stats counter of why texture sets are built lives on feature/set-skip (nvn_replay.cpp, nvn_set_skip.h) for reuse here.
- 2026-12-15 23:41: status triaged -> in-progress; branch  -> feature/set-cache
- 2026-12-16 (investigator): Q1-Q3 answered (Root cause). push_set0 is off only because `[nvn] push_uniforms` defaults to false; every layout qualifies (32 push descriptors, 0 refusals). One run P1 `set-cache/runs/20261215-235930` (set-skip DLL 96fa12f reused, push_uniforms + ubo_only_rebind on) vs B0 `set-skip/runs/20261215-024243`: sets 0.65 -> 0.51 us/draw, alloc+update 0.19 -> 0.07, replay 4.65 -> 4.29 ms/frame, misses 1,519 -> 505/frame. Fix: A flip the two defaults (0049 item 3's checks), B optional kept texture-set cache with destroy epoch and deferred pool retire, key off. Dynamic offsets rejected. Next: xc1de-feature (Sonnet) on Step A, then B if A's run leaves it worth it.
- 2026-12-16 00:48: status in-progress -> fix-ready
- 2026-12-16 (feature agent): Step A done and verified (see Regression check); Step B left for a later agent. Decision for user: 0049 can resolve on item 2 alone.
- 2026-12-16 (feature agent, extra guards asked by the main session; runs under `F:\Games\XB\work\sandbox\set-cache\runs\`, DLL 0e8f226):
  1. Menu noise baseline (save_pictures_0011 `list1`, mean abs pixel diff / share of pixels > 8): on `002445` vs on `015847` 0.97 / 3.8 %; on `002445` vs off `003333` 1.52 / 6.5 %; on `015847` vs off `003333` 0.78 / 2.5 %. The on-vs-off pair is not larger than on-vs-on in both combinations (one on run is the outlier against both); within noise.
  2. Field scene, perf_rotate film-0027, `loaded` shot (still scene, a live fight, characters animate): on `004849` (R1), off `005230` (R2, `-Set nvn.push_uniforms=0,nvn.ubo_only_rebind=0`), on `012302` (R3): mean diff / share > 16: R1-R2 8.37 / 17.6 %, R1-R3 5.91 / 14.1 %, R2-R3 6.04 / 12.2 %. All three images looked at (R1, R2): same geometry, textures, lighting, colours, fog, shadows, UI; differences are animation phase (party poses, enemy position, HUD fade-in, floating "miss" text). No black or offset objects, no wrong colours. The `end` shots differ by camera rotation timing (diff 22-26 in all pairs, on-on included) and are not usable as a pair. `-Shots` frame numbers were not used: the script's `loaded` shot is the only fixed point.
  3. Validation, perf_rotate with `-DebugMode -Set xc1de.fps=120,sched.render_place=3,gfx.validation=1`: push on `013253` (PASS, errors 8, 33 fps), push off `014056` (260 s ended before PERF_END at 30 fps: "no result.json" FAIL, errors 8, `loaded` shot present). Both: exactly one VUID, `VUID-RuntimeSpirv-maxCombinedClipAndCullDistances-00710`, 8 times (geometry shader pipeline creation); nothing appears only with push on; no descriptor/push/synchronization message in either log.
  4. Perf (sets zone, last 4 windows of each, 1,730-1,860 draws/frame): on R1 sets 0.49-0.51 us/draw, alloc+update 0.06-0.07, replay 3.76-3.90 ms/frame; on R3 0.48-0.49, 0.07, 3.87-3.92; off R2 0.61-0.62, 0.18, 4.16-4.33. So push on: sets -0.12 us/draw, alloc+update -0.11, replay about -0.35 ms/frame. Caveat: a cmake/ninja process was alive at the start of R1 (no compiler: clang-cl/lld-link/cl/zig); R3 reproduces R1 within 0.02, and P1 (earlier quiet run) gave 0.50-0.51.
- 2026-12-17 15:07: status fix-ready -> verifying
- 2026-12-21 16:28: status verifying -> resolved
- 2026-12-21 (main session): verified by the user on the installed build 3a56b98 (re-lifted 2026-12-18 22:09), sessions play-1797660752 (1.6 h) and play-1797705721 (4.3 h): no error lines, no crash or freeze, 115 fps median at 120; the user saw nothing wrong in the visual steps. `uniform buffers: pushed with each draw` logged; picture as before. Resolved.
