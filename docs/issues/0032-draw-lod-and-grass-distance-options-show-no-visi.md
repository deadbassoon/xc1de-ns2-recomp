---
id: 0032
title: Draw, LOD and grass distance options show no visible change
type: bug
status: resolved
severity: S2
area: gfx
found_in: next@bf09733
branch: feature/map-distances-visible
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
The user (2026-12-13) on next @ bf09733: changing draw distance or grass distance shows no visible difference; reloading between areas in Colony 9 did not change the grass render distance.

## Repro
1. F1 Graphics (or nxrt.ini [xc1de] grass_distance / draw_distance), set 4.
2. Travel or load a save so the area loads again; compare grass and object range with 1.

## Expected / Actual
- Expected: grass and map objects drawn visibly further at x4.
- Actual: no difference seen.

## Evidence
- F:\Games\XB\work\logs\play-1797180597.log: the hooks are active and scale the data: l.3469-3488 chunk hook active, ma0000 `grass x2: 2 of 2 grid radius(es), 5 of 5 fade distance(s) raised`; l.4063-4066 at 81 s ma0101 props `draw x2, LOD x2`, grass x2. l.6982 at 548 s `grass_distance = 4: applies the next time an area loads`, and no area load follows before the exit at 595 s, so x4 was never applied in that session (the user's reload did not reload map data).
- So x2 was applied and still looked the same. Open: does raising the map data's grid radius / fade distances change what is drawn, or does another limit cap it (shader fade, a per-frame grass instance budget, LOD tables, the camera far plane)? Was it ever confirmed visually on dev (issues 0012 / 0026 checked crashes, not the look)?
- Code: xc1de/src/features/gfx_ns2.cpp (map distances, entry hooks main+0x982c40 / 0x982de0), fx_arena.cpp (grass arena gate).

### Investigation 2026-12-13 (xc1de-investigator, next @ bf09733 DLL, fixture film-0027)
Runs (all `agent-run -Save film-0027 -DebugMode`, script = title > Load Game > UP > slot 2 (Colony 9 outskirts, chapter 3, 13:01) > shot 45 s after the load; the camera does not move, so the frames are comparable):
- x1: `F:\Games\XB\work\sandbox\map-distances-visible\runs\20261213-094117` (draw/LOD/grass 1)
- x4: `...\runs\20261213-094916` (draw 4, LOD auto, grass 4; log: ma0101 `grass x4: 4 of 4 grid radius(es), 8 of 8 fade distance(s) raised`, props 34+29+152 distances scaled)
- x2: `...\runs\20261213-103158` (draw 2, grass 2; this shot came out 3840x2160 because the install's nxrt.ini changed between runs: compared after downscaling to 1080p)
- Side by side crop of the mid field: `...\runs\20261213-094916\mid_x1_vs_x4.png` (top x1, bottom x4).

Findings:
1. [measured] Grass distance works. At x4 grass tufts are placed out to the shoreline; at x1 the far field past ~y 600 is bare ground texture. Edge density (mean |dx|, x 560-1580) per 40-px band: y 560: x1 2.37, x2 2.59, x4 4.35; y 600: x1 5.75, x2 6.75, x4 7.23. Rows below 640 (near grass) are unchanged (differences there are wind and character animation). So the change is real but confined to a band of small, sparse tufts in the middle distance; the dense near carpet does not visibly grow. At x2 (what the user had applied) the change is small: easy to miss without an x1 frame of the same spot to compare against.
2. [measured] Draw / LOD distance x4 changes nothing visible in this view: every pixel above y 520 (cliffs, the Colony 9 structure, the trees on the cliffs) is identical between x1 and x4 (only the minimap differs).
3. [measured] Why, from the data (`work/gfx/maps_survey.py` layouts over `F:\Games\XB\nup_dump\romfs\map\ma0101.wismda`): Colony 9 has 3 prop chunks; the far distance of each prop is 6060..90060 in 00000.te (15 props) and 2060..5060 in 00001.te (12 props), so they are never reached in view and scaling them changes nothing; only 00002.te (91 props, min 34, median 228, max 1560) has distances a camera meets, and those are small props (town clutter). Most of what is seen far away is the map's terrain/model (MapModel, MapLowModel, MapChildModel cull_distance), which the hook does not touch (work/gfx/FINDINGS.md "Not covered"). All maps (props with far distance <300 / 300-2000 / >=2000): ma0101 50/41/27, ma0301 (Gaur Plain) 1/28/28, ma0401 57/68/39, ma0501 14/62/19, ma0601 39/66/22, ma1001 2/15/62, ma1401 16/100/24, ma1901 0/0/38, ma2001 0/0/36, ma2501 0/0/66. So draw_distance can only show on the maps with many 300-2000 props, and then on individual props popping in, not on the skyline.
4. [read in code] The grass grid radii are read every frame straight from the decompressed chunk: fn 0x6a0a80 / 0x69e940 store `[grid+8] = T + G[4]` (a pointer into the chunk buffer, no copy), and fn 0x69fc60 reads the radius at 0x69fdf0 (`ldr s8, [rec, #8]`) for each group each frame. So rewriting the radii in that buffer later would take effect without an area load (the hook would need to keep the buffer address; a group only rebuilds its cells when the camera moves into a new cell, 0x6a30c4..0x6a30e8, or after the pool reset below).
5. [read in code] Cell memory for grass comes from a free-block pool of the grass manager (`[[grp+0x168]+0x120]`, allocator fns 0x6a0a00 / 0x6a1040). When it is empty (0x6a3538 / 0x6a3550 `cbz x1, 0x6a3b10`) the group's last camera cell is set to -10000 (0x6a3b14..0x6a3b24, 0xc61c4000) and the function returns 0: the group is rebuilt from scratch the next frame. Raising radii grows the cells needed with (r/cell)^2, so if the pool is fixed-size, larger grass_distance values could hit this every frame: grass appearing and disappearing. [guess] This is a candidate mechanism for issue 0022 (grass flicker; the user had grass_distance 4 when reporting it). Not measured: needs the probe in Fix step 3. Hand to the 0022 investigator.
6b. Foliage unload path (xc1de-investigator, 2026-12-13 afternoon; static, work/fps120 tools on main_ns2.bin, no new game run).
   Names: M = the map streaming object (vtable 0xbbaef8, made in fn 0x6c43e0 from fn 0x67ced0); F = one foliage model of M
   (pooled inside M, lists at [M+0x1058/0x1060] free and [M+0x1068/0x1070] loaded); B = F's block handle in M's stream pool.
   - [read in code] Load: fn 0x6c5a00 (M vtable slot 2, the per-frame map update) -> bl fn 0x6c6200 -> `blr x8` at 0x6c62cc through
     the member-function table at 0xbf5580 (GOT 0xbe3b90), entry 3 = fn 0x6d0e50 = the foliage load-complete callback: x0 = M,
     x1 = request, F = [x1+8], w2 bit 0 = success, buffer = [[F+0x18]+0x18]; it calls fn 0x742660(F, [M+0x38], .., buffer), which
     stores the buffer at [F+0x30] and reads T = buffer + [buffer+8] (the grid setup of finding 4). So buffer = chunk_hook's dest.
     Called only through that table (no B/BL to 0x6d0e50 / 0x6d0e54).
   - [read in code] Unload of one foliage model: fn 0x6ce890(M, F): clears F's bit in [M+0x18c8], [M+0x1984] -= [F+0xe8],
     fn 0x6cea00(M, [F+0x70]) (frees F's sub-objects), fn 0x742a40(F, M) (grass teardown, counterpart of 0x742660), [M+0x193e]--,
     F moved to the free list, `str xzr, [F+0x18]`, then tail call fn 0x72fb40(M+0x1418, B) = the free: B goes back to M's
     stream pool (coalescing free list at [pool+0x18], block size +0x20, used flag +0x24). The memory is NOT unmapped here: the
     block is handed to the next chunk load (decompressed into on a loader thread, guest-87..90).
   - [read in code] Callers of fn 0x6ce890: fn 0x6c60c0 (from 0x6c5a00 slot 2 and 0x6c6520 slot 3), fn 0x6ceba0 (from 0x6c5a00),
     fn 0x6c44c0 "unload all" (from the destructor 0x6c4450 slot 0, which the deleting destructor 0x6c45e0 slot 1 calls, and from
     the thunk 0x6c47e0 slot 8 `b 0x6c44c0`). 0x6ce890, 0x72fb40, 0x6c44c0, 0x6c60c0, 0x6ceba0 are reached by direct calls only;
     the slot methods 0x6c4450, 0x6c45e0, 0x6c5a00, 0x6c6520, 0x6c47e0 have no B/BL callers (except D0 -> D1) and one data ref each
     (vtable 0xbbaef8): every way into an unload goes through one of those five vtable slots.
   - [read in code] Area change (the crash case): M's teardown (slot 0/1/8 -> 0x6c44c0) unloads every F as above; M's pool then goes
     back to the general allocator (main's malloc/free 0x76f0/0x7760 -> fn 0x967170; VAMM pages: nn::os::AllocateMemoryPages /
     FreeMemoryPages from fn 0x969a40..0x96a400) -> svcUnmapPhysicalMemory, RT `unmap_physical_memory`
     (RT/src/kernel/svc_memory.cpp:842). [guess] that M's pool is freed in that teardown (pool owner not traced).
     [measured] run 20261213-135647: ma0000's buffer 0x23a2588000 lies in the VAMM alias region, and after the move to ma0101 the
     live write faulted at 0x23a258858c (xc1de_boot_crash.txt: AV writing, foliage_write <- grass_apply_live, watcher thread).
     In run 20261213-140011 the same record read changed values instead (block reused or remapped).
   - [measured] Thread: in work/prof/samples-o2.folded (2026-12-10) fn 0x6c5a00 runs on guest-83 (the game loop) under
     f_710067a040 -> 0x67a2c0 -> 0x67a640, with 0x6ceba0 / 0x6c60c0 (the unload callers) below it. f_710067a040 is the frame that
     fx_arena already wraps (fn_register on 0x653c10). The thread of slots 0/1/3/8 was not sampled (rare): unknown.
   - [read in code] Grass per frame: 0x6c5a00 -> fn 0x6ced60 -> fn 0x742de0(F, ...) -> fn 0x69fc60([F+0xc8], .., [F+0xc0], [F+0x20]):
     the radius reads of finding 4 run on the same thread, inside the same slot-2 call, as load-complete and unload.
   Answers: (1) fn 0x6ce890 -> tail fn 0x72fb40 frees F's block into M's pool, on the thread running M's slot 2/3 (slot 2 =
   guest-83, measured) or M's destructor; whole-area unmap follows M's teardown. (2) 0x6ce890 / 0x72fb40 themselves need a re-lift,
   but all their callers are behind M's vtable slots 0, 1, 2, 3, 8 and the load callback is behind the 0xbf5580 table: all six are
   fn_register-wrappable like fx_arena's 0x653c10, no re-lift. The RT seam (a callback from unmap_physical_memory / unmap_memory /
   SetHeapSize shrink, address-range check under the svc's g_mu, rare calls) is feasible and cheap, but it only sees the area-change
   unmap, not the pool reuse of a stream-out, so it is a backstop at most. (3) Yes: M's slot 2 (0x6c5a00) on guest-83, before the
   original runs: load-complete, grass reads and stream-out all happen inside that call on that thread. (4) Not from chunk_hook
   (it sees the xbc1 header and dest; nothing points back from the buffer). F is x1+8 in the load callback and x0 of
   0x742660 / 0x742de0 / 0x742a40; the grid state is [F+0xc0] / [F+0xc8] (args of 0x69fc60); the group's "last cell" slot that
   0x6a3b14 sets to -10000 is reached through a stack pointer in 0x69fc60's callees, offset not resolved.
6. [measured, tooling] A testtools script whose last step is `@shot` ends in a watchdog FREEZE: `tt::end_run` runs on the render thread and calls `wait_screenshot_writes()` (RT/src/gfx/vk_renderer.cpp:99, up to 15 s) for a shot that is only captured on the next presented frame, which that wait blocks (freeze report in runs 20261213-094117/094916: `wait_screenshot_writes <- tt::end_run <- present_on_render_thread`). The last shot is lost and the verdict is FAIL. Workaround: a `@sleep` after the last `@shot` (run 20261213-103158: PASS). Worth its own tooling issue.

## Root cause
Not a broken hook: the data path works, the options promise more than they can show.
- grass_distance: works [measured, finding 1], but only moves the edge of the sparse far tufts; at x2 in Colony 9 (radii 10/30/30/30 -> 20/60/60/60) the change is small. The user's x4 never took effect (no area load after the change; moving between Colony 9 districts does not reload map data), and there was no x1 frame to compare the x2 one with.
- draw_distance / lod_distance: scale only the per-prop LOD tables of `/seamwork/inst/out/*.te` (gfx_ns2.cpp:1127 `scale_prop_lods`). In Colony 9 those props either already reach 2000-90000 units or are small clutter, and the far scenery is terrain / map models the hook does not touch [measured, findings 2-3]. So on most maps the option has no visible effect.

## Fix
DONE (xc1de-feature, 2026-12-13 evening, commits 2127d3e..): live writes only on the game thread that owns the foliage.
- `gfx_ns2.cpp` section 3: fn_register wraps M's vtable slots 0/1/2/3/8 (0x6c4450, 0x6c45e0, 0x6c5a00, 0x6c6520, 0x6c47e0) and the
  load callback 0x6d0e50 (checked by their code words + fn_lookup; the vtable data itself is relocated by the guest rtld after
  install, so it cannot be compared at install: the first attempt did and disarmed itself).
- chunk_hook stays (proven, gives the map name): scales at load and records the chunk unbound. The load callback (after the original,
  on success) binds it: F = [req+8] read before the call, B = [F+0x18], dest = [B+0x18], [F+0x30] == dest; bumps the generation.
- Slot 2 wrapper, under g_fol_mu, before the game's update: when the posted generation is not settled and M is not busy, each of M's
  chunks still owned (F holds B, B the buffer, F's data points at it) and unchanged (buffer == what was written last) is written with
  plain stores; then busy[M]++, unlock, original, lock, busy[M]--, drop M's chunks no longer owned ("streamed out"). Slot 3: busy +
  the same check. Slots 0/1/8: drop M's chunks ("dropped at teardown"), busy, original, drop again. g_fol_mu never held across game code.
- F1 (`option_saved`) and the watcher only post (`grass_post`: g_grass_want + generation); the watcher still runs the probe.
  Removed: cas_f32 + __try/__except, the per-value is_mapped, the watcher's writes, grass_apply_live, FoliageLayout ==.
- The five review findings: no SEH left; a change during decompression is caught (the bound chunk is compared with the posted
  factor); the fast path reads the setting once; a write cannot fail half-way (ownership and content are checked before any store);
  no is_mapped on the written values. Rule 5 (raised grass stays when the arena drops; only raises wait), held-at-40, the arena gate,
  `@config`, field_0032 and grass_probe kept.
- [measured] run 20261213-200319 (grass_trace): slots 2, 3, 1 and the load callback all run on guest-83, M's vtable = main+0xbbaef8.
  Area change ma0000 -> ma0101: slot 3 streamed ma0000's foliage out (record dropped) at 113.24 s, then slot 1 deleted M; the new M
  (same address) bound ma0101 at 113.53 s. Same buffer 0x23a2588000 as the crash run 135647.
- Follow-up, not done: applying while standing still (Fix step 6, the group's "last cell" offset is unresolved).
- Review fixes (9ed2bbd): foliage_owned reads [F+0x18] / [B+0x18] / [F+0x30] through guest_read (a failed read = not owned, dropped);
  settling is per map (g_maps: busy, done generation): a map only settles its own chunks. (The 10 s aging of 9ed2bbd was removed
  in 7ed9419: a menu, cutscene or long load may stop the map update, and a stopped map costs nothing. Memory is bounded instead: a
  map's entry and chunks go at its teardown; past 8 chunks the oldest unbound goes, else the oldest bound with a W line; past 16 map
  entries the idle ones without chunks go.) A recorded chunk whose foliage
  does not point at it is not bound and warned once (not only under grass_trace); F1 says "applies at the next area load" when the
  wrappers are not armed (g_grass_live).

Design (investigator, 2026-12-13, finding 6b): replace the watcher-thread writes with writes on the game thread that owns the
foliage. Hook M's vtable slots and the foliage load callback with fn_register (as fx_arena wraps 0x653c10; no sites, no re-lift);
unload drops records under g_fol_mu before the memory goes, and only M's own update writes.
1. Records keyed by (M, F, B, dest) plus the console / current values. Validation (cheap, no ReadProcessMemory needed on the owning
   thread): [F+0x18] == B && [B+0x18] == dest && [F+0x30] == dest. F is pooled inside M, so its fields are readable while M lives.
2. Load callback 0x6d0e50 (table 0xbf5580 entry 3; wrap with fn_register at main+0x6d0e50): if w2 & 1, F = [x1+8], B = [F+0x18],
   dest = [B+0x18]; scale the buffer before calling the original (it is decompressed and not yet parsed: 0x742660 runs inside), then
   record under g_fol_mu. This can replace chunk_hook and its two entry-hook sites (sites-main.txt) entirely; or keep chunk_hook for
   the at-load scaling and use the callback only to bind dest -> (M, F, B).
3. Slot 2 (0x6c5a00, the per-frame update, guest-83): x0 = M. Before the original, under g_fol_mu: if no other unload-capable call
   of M is in progress (per-M busy count, see 4), validate M's records and apply the pending factor (an atomic set by F1 /
   grass_apply_live / the config watcher, which no longer write themselves) with plain stores. Then busy[M]++, unlock, original,
   lock, busy[M]--, validate M's records again (drops what this frame streamed out), unlock. Writes happen only here, so they
   never overlap a stream-out (same thread) nor the grass reads of 0x69fc60 (same call). g_fol_mu is never held across the original.
4. Slot 3 (0x6c6520): busy[M]++ / original / busy[M]-- + validate, as in 3 without the writes. Slots 0 (0x6c4450), 1 (0x6c45e0),
   8 (0x6c47e0): under g_fol_mu drop every record of M, then call the original (teardown, M's pool goes and may be unmapped).
   Thread of these slots is unknown: the scheme does not depend on it (the writer holds g_fol_mu while writing; a teardown waits
   for it, drops, then frees).
5. Optional backstop (RT, logged in MODIFICATIONS.md): `nxrt::mem::on_unmap(fn)` called from unmap_physical_memory / unmap_memory /
   SetHeapSize shrink with the range, before decommit; xc1de drops overlapping records under g_fol_mu. Not needed if 1-4 hold.
6. Optional, enables "applies while standing still": F is in hand at the write, so the group's last cell (grid state under
   [F+0xc0] / [F+0xc8]) can be set to -10000 (0xc61c4000) as 0x6a3b14 does, forcing a rebuild next frame; the offset needs
   reading 0x69fc60 -> 0x6a2fc0's use of [sp+0x68] first.
First step for xc1de-feature: a debug log (once per slot) of the thread and M for each wrapped slot, to confirm slot 2 = guest-83
and see where 0/1/3/8 run on an area change (title ma0000 -> ma0101 with film-0027 is enough).
Regression check: field_0032 (live x1 -> x4 -> x1 still applied, now logged from the slot-2 wrapper) plus an area change after a
live raise with grass x4 (`event_theater_0026.tt` or field_0032 extended by a warp): no crash, a "dropped at teardown" log line for
the old map's record, and the new map's chunk raised at load; and no live write logged from a non-game thread.

Done on feature/map-distances-visible (xc1de-feature, 2026-12-13):
- (superseded by DONE above: the watcher no longer writes) `xc1de/src/features/gfx_ns2.cpp` section 3 (now "Grass distance"): the chunk hook keeps every loaded foliage chunk (buffer,
  layout, console radii / fade distances, what was written last). A watcher thread polls `config_generation()` (100 ms) and the
  fx arena state; the F1 page calls `grass_apply_live()` directly. On a change each chunk is checked to be intact (copy via
  `ReadProcessMemory`: same layout, same values as written last; else dropped as unloaded) and rewritten (`WriteProcessMemory`)
  from the console values x the factor (cap 300 as before). Each group then places grass to its new radius the next time the
  camera enters another grid cell (a step or a camera turn): no forced rebuild (the group object is not reachable without a
  memory scan or a new hook site). A chunk decompressed over a kept buffer drops it first.
- Safety line: a kind-2 group runs fn 0x6a46e0 (10-unit cells) when level + [[main+0xc0fd10]+0x3b18] >= 6 and radius >= 40, else
  fn 0x6a2fc0 (cells from the level); both keep the group's cells indexed in their own unit, so a live change never moves a group
  across radius 40 (held at 40 / 39.99 until the next area load, logged). The bias read was 0 in the runs, so Colony 9's level-4
  groups are not affected (x4 live: 40 120 120 120).
- Effect arena gate (issue 0026) kept: above 1 only while `xc1de_fx_arena::enlarged()` holds, at a load and live; the watcher
  raises grass once the arena holds (before: an area loaded without it stayed at console until reloaded).
- draw_distance / lod_distance removed: prop LOD scaling, keys (`config/key-docs.tsv`, `keys.tsv`), F1 entries, `kGfxVerified`
  rows, launcher fields + UNVERIFIED ids + locale strings. `kGfxVerified` grass_distance stays false (launcher UNVERIFIED too).
- F1 / launcher text: what it covers (sparse tufts in the middle distance, not the near grass, 4x shows most) and "applies live
  as you move or turn the camera".
- testtools (RT): `@config <section> <key> <value...>` = `config_set` mid-run (unit test `tt_script` group); MODIFICATIONS.md.

Original proposal (investigator): DECISION (the user, 2026-12-13): options that do not visibly apply are dropped, per this
investigation: draw_distance and lod_distance are removed (code, keys, F1, launcher); grass_distance stays, applies live, and is
listed in F1 Advanced graphics only after the user has seen it work (kGfxVerified stays false until then).
1. Make grass_distance apply live: keep the foliage chunk's buffer address and grid record offsets from `chunk_hook` (gfx_ns2.cpp:1212) per loaded map, and on an F1 / config change rewrite the radii (and layer distances) from the saved console values times the new factor (same cap as `scale_foliage`). Finding 4 says the per-frame code reads them from that buffer. Check first (debug run) that a live change rebuilds the cells (the group may need its last cell reset to -10000, as 0x6a3b10 does, to rebuild at once) and that the fx_arena gate (gfx_ns2.cpp:1218) still holds.
2. draw_distance / lod_distance: DROPPED (the user's decision): remove their hooks, config keys (keys.tsv, key-docs), F1 entries and launcher fields. Extending them to terrain / MapLowModel / MapChildModel cull_distance is new reverse engineering (its own issue).
3. Probe for finding 5 (and 0022), debug key `[xc1de] grass_probe` (kDebugKeys): an entry hook on fn 0x6a2fc0 / 0x6a3ba0 / 0x6a46e0 (sites-main.txt, re-lift) that counts calls returning 0 with `[grp+0x80]` and the group's last cell = -10000 (pool exhausted), and logs once a second: per group radius, cell, returns 0 count. If x4 shows nonzero counts, size the pool or cap the radius below exhaustion.
4. Text: the F1 description should say the value applies at the next area load (or live, after 1) and what it covers.


## Regression check
**Current (game-thread writes, 2026-12-13 evening):** `tests/tt/field_0032.tt` now raises grass to x4 on the title (ma0000 written
live), loads the save (area change with raised grass), checks Colony 9 loaded at x4, then x4 -> x1 -> x4 live. `field_0032_check.py`
asserts: ma0101 loaded at x4; live `x4 -> x1` and `x1 -> x4`; ma0000's record dropped by its map (teardown or stream-out); no chunk
found changed; ma0000 not written after Colony 9 loaded; every live write on the thread that bound the chunks (a guest thread).
- Before (the watcher-thread design, log of run `F:\Games\XB\work\sandbox\map-distances-visible\runs\20261213-140011`): check
  **FAIL** (live writes on host thread `-`, ma0000 found changed, never dropped). The same design crashed in run 20261213-135647.
- After (2127d3e + code-word check, `-DebugMode -Set xc1de.fps=120,xc1de.grass_trace=1 -Unset xc1de.grass_distance`):
  `...\runs\20261213-200319` agent-run PASS (0 errors), check **PASS** (bind and live threads: guest-83; ma0000 dropped).
- 0026 at grass x4 (`event_theater_0026.tt -DebugMode -Seconds 420 -Set xc1de.fps=120,xc1de.fx_arena_probe=1,xc1de.grass_distance=4,xc1de.grass_trace=1`):
  `...\runs\20261213-200640` PASS, 0 errors, no `fx arena overflow/full`; ma0000 -> ma1401 -> ma0101 -> ma0000, each old record
  dropped by stream-out on guest-83 before the next map bound.
- After the review fixes (9ed2bbd): field_0032 `...\runs\20261213-202004` agent-run PASS (0 errors), check **PASS** (guest-83,
  ma0000 dropped, no aging or bind warning); smoke 60 s `-Set xc1de.grass_distance=1` `...\runs\20261213-202312` PASS, 0 errors,
  115 fps (ma0000 recorded and bound at x1).
- After removing the aging (7ed9419): field_0032 `...\runs\20261213-202611` agent-run PASS (0 errors), check **PASS**.
- Smoke 60 s, no -Set (the sandbox ini has grass_distance 4): `...\runs\20261213-201330` PASS, 0 errors, 116 fps steady.

Earlier (watcher design):
`tests/tt/field_0032.tt` + `tests/tt/field_0032_check.py <run dir>`: loads fixture film-0027 slot 2 (Colony 9 outskirts), x1 at
load, `@config xc1de grass_distance 4` mid-run, camera turn, shot, `@config ... 1`, turn, shot. The check asserts on the log that
the loaded `ma0101/bin` chunk is rewritten live at both changes (`x1 -> x4 live: 4 grid radius(es)` and back). The shots are only
reported: the camera does not return to the same view after a turn (drifts with or without `@rate 60`), so a same-band image
comparison was not reliable (tried: x4_live 2.41 vs x1 2.28 at y 560 in different views). The look itself: shot x4_live shows
grass out to the shore where x1 has bare ground (run 20261213-132848, shots x1_before / x4_live / x1_after).
- Before (pre-fix gfx_ns2.cpp of fc8d165 + the `@config` step): `F:\Games\XB\work\sandbox\map-distances-visible\runs\20261213-134001`:
  agent-run PASS, check **FAIL** (`live x4: not seen`).
- After (08b1816, debug mode + grass_probe): `...\runs\20261213-132848`: agent-run PASS (0 errors), check **PASS**.
- Unit: `scripts\build.ps1 -Test -Filter tt_script`: passed (`config_step`).
- Issue 0026 arena gate at grass x4 (849d155): `event_theater_0026.tt -DebugMode -Seconds 420 -Set xc1de.fps=120,xc1de.fx_arena_probe=1,xc1de.grass_distance=4`:
  `...\runs\20261213-134334` PASS, 0 errors, no `fx arena overflow` / `fx arena full` lines; ma0000, ma1401, ma0101 loaded at x4.
- Earlier runs 20261213-132307 / 132558 crashed in the probe thread (reading a freed X); fixed by reading through ReadProcessMemory.

Proposed by the investigator: `tests/tt/field_0032.tt` (the script used here: title, Load Game, UP, A, A, `@sleep 45000`, `@shot field_45`, `@sleep 3000`) with `-Save film-0027`, run at grass 1 and 4; assert in a small py check that the 40-px band edge density at y 560-600 (x 560-1580, 1080p) is at least 1.5x higher at 4 than at 1 (measured 2.37 -> 4.35). For a live-apply fix: one run that changes `grass_distance` through `config_set` mid-run and shots before/after.
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
- `[xc1de] grass_probe` (kDebugKeys, documented in key-docs; gfx_ns2.cpp `grass_probe_tick`): samples the grass cell pool's free
  list at [X+0x120] (~650/s) and logs once a second how often it was empty, the free node count and each chunk's radii. Hooks on
  fn 0x6a2fc0 / 0x6a3ba0 / 0x6a46e0 as the issue proposed would need new sites and a re-lift, so it samples instead. Result in
  Colony 9: never empty in x1 or x4 (free nodes 2 at x1, 8..66 after x4 live): no sign of exhaustion here; hand to issue 0022
  for Gaur Plain. Keep as a debug key until 0022 is settled, then remove.
- `xc1de_fx_arena::last_x()` (accessor for the probe).
- `[xc1de] grass_trace` (kDebugKeys, keys.tsv, key-docs; gfx_ns2.cpp `grass_trace_once`): the first call of each wrapped slot and
  the load callback with its thread and M (and a load whose buffer is no recorded chunk). Result: all on guest-83 (run 200319).
  Keep with grass_probe until the user has verified the live apply, then remove both.
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1. Load a save in an open grass field (Colony 9 outskirts towards the shore, or Gaur Plain), daytime; grass distance at Console.
   The dev panel (debug mode) lists Grass distance among the unverified options; or set `[xc1de] grass_distance` there.
2. Stand still and look across the field: note where the grass tufts stop and bare ground starts.
3. Set Grass distance to 4x; close the panel; turn the camera once around (or take a few steps). (Standing still with the camera
   unmoved does not apply it: a follow-up.) Within a second the sparse tufts
   reach much further out (towards the shore in Colony 9); the grass near you looks the same.
4. Set it back to Console and turn the camera again: the far tufts go away. No area change or reload needed.
5. Travel to another area (a landmark warp) and back with 4x set: no crash, grass still reaches far in the new area.
6. Say whether it is worth keeping (then it gets listed in F1 and the launcher); the launcher no longer has Draw / LOD distance.

## History
- 2026-12-13 09:05: new
- 2026-12-13 09:06: status new -> triaged
- 2026-12-13 09:07: status triaged -> in-progress; branch  -> feature/map-distances-visible
- 2026-12-13 10:45: investigated (xc1de-investigator): grass works but the visible change is small; draw/LOD has no visible effect in Colony 9 (data); proposal: live grass apply, drop or redescribe draw/LOD, grass pool probe (possible link to 0022)
- 2026-12-13 13:09: status in-progress -> in-progress; branch feature/map-distances-visible -> feature/map-distances-visible
- 2026-12-13 13:50: status in-progress -> fix-ready

- Review fixes (gfx_ns2.cpp): (1) grass_apply_live: a chunk keeps its factor when the arena is not enlarged (rule 5); only raises wait for enlarged(), lowering applies. (2) foliage_write live: per-value InterlockedCompareExchange against the last written (or console) value, first mismatch drops the chunk; foliage_intact removed. A plain write/CAS on an unmapped page crashed (field_0032 run 20261213-135647, host AV in foliage_write), so each swap is preceded by nxrt::mem::is_mapped on the 4 bytes: guest memory is NOT always mapped after an unload. (3) chunk hook: g_fol_mu no longer held across fn(c); fast path (setting 1 and fx arena not armed) records nothing.
- Runs after: field_0032 `F:\Games\XB\work\sandbox\map-distances-visible\runs\20261213-140011` (agent-run PASS, 0 errors, check PASS: x1->x4 and x4->x1 live); smoke 60 s defaults `...\runs\20261213-140325` PASS, 0 errors. build-dll and check.ps1 ok. 0026 not rerun (arena gate: only finding 1's per-chunk rule changed).
- SEH on the CAS (coordinator request): the swap is now in a noinline `cas_f32` helper called inside `__try/__except(EXECUTE_HANDLER)` in foliage_write (fault = mismatch, chunk dropped); is_mapped stays in front as the cheap filter. Crash handlers checked: crash.cpp installs an unhandled-exception filter (runs only if no __except handles it) and a vectored handler that returns CONTINUE_SEARCH for everything but EXCEPTION_STACK_OVERFLOW; the other VEHs (memory.cpp heap_fault lazy commit, write_watch) only act on their own pages. Same pattern as tt_game.cpp write_mem. A fault could not be provoked on demand, so the handler path itself is unexercised; the regression run proves no regression: `...\runs\20261213-140631` agent-run PASS 0 errors, field_0032 check result above.
- 2026-12-13 (main session): the 3.5 s worst frames and 63-79 fps windows in runs 140011/140631 are the test script, not the grass code: each 3840x2160 HDR @shot stalls 2.4-3.6 s (the same stalls occur at 83-110 s, before any grass change) and the script holds @rate 60 during the live phase. Steady state 116 fps in both. No regression.
- 2026-12-13 (main session): review of 9b629d9..74a6353 found five more races in the live write (SEH handler may be optimised away without /EHa; a setting change during decompression is lost; the fast path reads the setting twice; a failed write leaves a chunk half-written and untracked; is_mapped drops write-watched pages). Root problem: we write area data from our own thread with no notice of the area's unload. User wants live if possible. Next: investigate the foliage unload path (which thread frees/unmaps the chunk buffer, through which function, hookable without a re-lift?) so that unload drops our record under g_fol_mu before the memory goes, or the writes run on a thread/point where unload cannot. If no such point exists without a re-lift, fall back to applying at area load.
- 2026-12-13 (xc1de-investigator): foliage unload path found (finding 6b): stream-out fn 0x6ce890 -> fn 0x72fb40 frees the block into the map's pool inside the map update (vtable slot 2 0x6c5a00, guest-83); teardown via slots 0/1/8 -> 0x6c44c0, then the pool is unmapped. No re-lift needed: wrap the map vtable slots 0/1/2/3/8 and the load callback 0x6d0e50 with fn_register, write only from slot 2 (Fix, NEXT). RT unmap callback is a backstop only (misses pool reuse).
- 2026-12-13 (xc1de-feature): live writes moved onto the game thread (Fix, DONE): map vtable slot wrappers + load callback bind; watcher/F1 only post. field_0032 (area change at x4) PASS, 0026 at x4 PASS, smoke. Follow-up: apply while standing still (Fix step 6).
- 2026-12-13 20:14: status fix-ready -> fix-ready
- 2026-12-13 (xc1de-feature): review fixes (guest_read owned check, per-map settle + aging, bind warning, F1 text when not live); field_0032 and grass=1 smoke PASS.
- 2026-12-13 (xc1de-feature): 10 s aging removed (7ed9419), bounded by teardown and the caps instead; field_0032 PASS.
- 2026-12-13 20:34: status fix-ready -> verifying
- 2026-12-13 (user, dev @ 3f9ad4b): live changes apply fast enough and Console vs x1.5..x4 differ visibly; warps Colony 9 <-> Tefla Cavern at x4 without problems. Resolved. The extra distance is only the far tufts, not the dense ring: follow-up issue 0037. One CPU temperature rise (59 -> low 70s C) on one warp, not reproducible; the session log shows no errors and 115-116 fps around the warps.
- 2026-12-13 21:18: status verifying -> resolved
