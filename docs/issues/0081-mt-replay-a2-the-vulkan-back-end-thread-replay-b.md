---
id: 0081
title: MT replay A2: the Vulkan back-end thread (replay_backend = thread), syncs at unconverted sites
type: feature
status: verifying
severity: S3
area: fps
found_in: dev@75edcb6
branch: feature/rec-thread
plan: docs/plans/mt-replay.md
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
Step A2 of `docs/plans/mt-replay.md` (read "Design: Stage A", "Steps" A2-A3, "Gate G0 result", the status lines of 2026-12-16;
issues 0076 = rec_hash, 0078 = A1, both in dev). A1 gave the replay a `Rec` recorder (`third_party/fefw-recomp/runtime/src/gfx/nvn/nvn_rec.{h,cpp}`)
with `inline` and `loopback` modes; `Frame::cmd()` syncs before every unconverted direct use of the command buffer.
A2 adds `[nvn] replay_backend = thread` (debug key until A5's policy; default stays `inline`):
- a back-end thread (`nvn-vk`) that plays loopback's records into the command buffer from a chunked single-producer /
  single-consumer queue; the front publishes at pass ends and every N records; `Rec::sync()` waits until the back end has played
  everything (the existing `cmd()` sync points make every unconverted site correct by construction);
- `sync()` at the end of each submission before `vkEndCommandBuffer` / submit (moving the submit to the back end is A3);
- the prologue command buffer gets its own pool if the back end can be recording `F->cb` while the front records the prologue;
- lifetime audit (plan "Lifetime"): `flush_deferred_destroys`, `replay_abort_submit` and the device-lost path must sync or drop
  the queue first; list every site checked in the issue.
Guards (plan A2): rec_hash in-run equality, back end vs front (extend loopback's compare to `thread`), 0 mismatches and 0 unsynced
direct calls over `perf_rotate.tt`, `tests/tt/cutscene_glitch_0073.tt`, `film_0027.tt`, `event_theater_0026.tt`, `save_pictures_0011.tt`
(+ its check script); validation layer run (`gfx.validation=1`) with no new VUID (the geometry-shader ClipDistance one is known);
the device-lost path once (checkpoint report still names a pass); new rstats: syncs/frame, back-end busy ms, front ms. Expected
(plan): front -1.0 ms or better at <= 20 syncs a frame; measure A B A B against dev (inline) on perf_rotate the way 0078 did
(replay ms/frame / draws over the PERF_MEASURE..PERF_END rstats windows) plus the front/back split. Also one `sched.host_cpus=ff000`
pair (4-core stand-in): the plan expects no gain or a loss there; record it for A5's policy.
Out of bounds: default flips, A3's submit move, A4's descriptor moves, Stage B. Mechanical commits; stop at a clean commit with
"Resume here" if the leg nears ~100 turns.
## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence

## Root cause
Not a defect: step A2 of the MT replay plan (the Vulkan back-end thread).

## Fix
**`[nvn] replay_backend = thread`** (debug key, like `loopback`; default stays `inline`). `RT/src/gfx/nvn/nvn_rec.{h,cpp}`:
- `RecMode { Inline, Loopback, Thread }` (`rec_mode()`, read once); `Rec::reset(cb, mode)`.
- **Back end** (`Backend` in nvn_rec.cpp, one per process, created at the first thread-mode reset, thread `nvn-vk` registered with
  `diag_register_thread`): a single-producer / single-consumer stream of 64 KiB chunks (an oversized record gets its own). The front writes
  records exactly as loopback does (same encoders, same header = player + size); publish = `chunk->pub` (words readable) then `published_`
  (records, release). A full chunk: its final `pub`, then `next` (release) to a recycled or new chunk. The consumer plays until it has played
  `published_`, follows `next` at a chunk end, counts left chunks (`chunks_done_`, the producer recycles them in order), then `played_`
  (release). Hand-over: every pass end (`Rec::end_rendering`) and every `[nvn] rec_publish` records (default 32; checked before a new record is
  allocated, so a published record is always complete).
- `sync()` (every `Frame::cmd()`, i.e. every unconverted site, plus the end of the submission): publish, then wait until `played_` = queued
  (spin `[nvn] rec_spin` pauses, then `SwitchToThread`). After it the back end touches no buffer until the next publish, so direct recording,
  `vkEndCommandBuffer`, submit, pool reset and `retarget` (split_flush) are safe. The target buffer changes only while it is idle.
- The back end spins (then yields) while a submission is open and sleeps (`std::atomic::wait`) between submissions: `Rec::end()` after the
  submission's last sync (`nvn_gpu.cpp` `submit_on_render_thread`, before the tail timestamps / `vkEndCommandBuffer`); the next `reset` wakes it.
- `Rec::drop()` (abort path): loopback drops the pending records; thread waits until the back end has played them into the buffer about to be
  discarded. `~Rec` ends and releases the back end; a second thread-mode Rec (a nested submission) syncs the first and turns it inline.
- `nvn_gpu.cpp`: the prologue has its own command pool `Slot::pro_pool` (created, reset in `acquire_slot` and the abort path, destroyed at
  shutdown): the front records the prologue while the back end records `cb` (one pool = one thread at a time).
- rec_hash (`nvn_rec_hash.cpp`): the submission target (`t_main`) and the played stream (`g_played`) are no longer thread-local: the back end's
  played calls and the front's direct calls hash into the same submission hash (in true order, since sync orders them; a spin lock covers a site
  that missed its sync, which is then counted as unsynced). The front stream and the prologue stay per thread. So loopback's in-run compare works
  unchanged for thread.
- rstats (`[nvn] replay_stats`): `nvn.rstats: backend thread: syncs/frame S (W waited, X ms/frame waiting), records/frame, publishes/frame, back
  end busy Y ms/frame` (`rec_stats()`); the line's `replay ms/frame` is the front's, waits included.

**Lifetime audit** (plan "Lifetime"; records hold raw handles; every vkDestroy / destroy_* in `RT/src/gfx/nvn/*.cpp` was read):
- Deferred by serial (`Frame::defer`, `defer_destroy`, run by `retire()` for serials <= completed): the submission that named the object has
  ended, i.e. passed `Rec::end()` (everything played). Safe. `retire()` also runs mid-recording (`Frame::upload` when the upload pool is empty),
  still only for completed serials; the active slot (serial 0) is skipped.
- `retire()` on a lost device runs **everything** (done = UINT64_MAX), also what the submission being recorded names: now `rec_sync_active()`
  first (nvn_gpu.cpp retire).
- `flush_deferred_destroys()` (pool import retry, render thread, can be mid-recording): idles the GPU and runs every deferred destroy: now
  `rec_sync_active()` first.
- `replay_abort_submit` / the abort path in `submit_on_render_thread`: `f.rec.drop()` before `vkResetCommandPool` (thread: the back end is done
  with `s.cb`); replay_abort_submit itself destroys nothing.
- Immediate destroys that no record can name: import failure paths (`destroy_chunk` in `import_range`'s fail, span import; chunks never bound),
  readback buffers after their copy landed (`nvn_replay.cpp` film probe :423, rt readback :1331), temporaries never recorded (:3507, :7444 failure
  branches), dummy images on a failed clear, pipelines of the prewarm / GPL discard (`nvn_pipeline.cpp` :1557, `nvn_gpl.cpp` :425), DLSS image
  cache eviction (`api_dlss_replay.cpp` `stash`: those images are only named by direct `f.cmd()` sites: synced), texture snapshot/dump buffers
  (after their own wait), shutdown paths (`replay_shutdown`, `tex_shutdown`, `pool_shutdown`, `nvn_mask_clear`, `nvn_present_pass`: device idle,
  no submission open). `pool_gpu_destroy` / `tex_destroy` / `mirror_destroy` (and the `buffer_views_forget` / `forget_buffer_views` in them) run
  deferred, or at shutdown.
- Descriptor pools: reset in `acquire_slot` (every earlier submission ended). `vkUpdateDescriptorSets` of pool-array sets (`update_copy`) on the
  front while the back end binds: the bind does not need the set externally synchronised.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->
Runs are under `F:\Games\XB\work\sandbox\rec-thread\runs\<stamp>`; all `-DebugMode`, reference ini unless `-UserIni`; `settings` off default
quoted per run (besides the agent-run/launch.env ones every run has).
1. **Unit test** `RT/tests/gfx/test_nvn_rec.cpp` (group `gfx_nvn_rec`, 10 tests; 4 new): every value and pointer record through the thread back
   end (played hash == API hash, one call each); 40 rounds of 3000+ records with pass-end publishes, uneven syncs and 64 KiB records (chunks are
   recycled; every record played once, in order: count and hash); `drop()` waits for the back end; a direct call while records are queued is counted
   as unsynced. **Before**: the thread tests do not build without `RecMode::Thread`; sensitivity: a mutation that makes `sync()` return without
   waiting fails them (`g_calls == before + 1`, `front == played`, ...); **after**: 10/10, 30 repetitions 30/30. Whole suite
   (`tools\ci\unit-tests.ps1`): 169/170, the failure is `gfx_pacing.offscreen_loop_holds_240fps`, which fails the same way with the main
   checkout's older build (environment: timing), not this change.
2. **In-run equality, thread** (`nvn.replay_backend=thread, nvn.rec_hash=600, nvn.replay_stats=600`): records hashed at the API == calls the
   back end played, per submission, and 0 direct calls while records were queued:
   | script | run | settings | result |
   |---|---|---|---|
   | perf_rotate.tt (`-Save film-0027`) | `20261216-051627` (DLL db9b604+retire sync) | + `xc1de.fps=120` | PASS; 2 `mpfmap/ma0101` loads, shot `end` = commercial district in combat, intact; **17909 submissions, 0 mismatches, 0 unsynced** |
   | cutscene_glitch_0073.tt (`-Save cutscene-glitch -UserIni`) | `20261216-052058` (4dd074e) | over the install ini | PASS; `ma0301` loaded; shot c60 = the cut to Juju and the old man, nothing broken; **14940 / 0 / 0** |
   | film_0027.tt | `20261216-052330` (4dd074e) | + `xc1de.fps=120` | PASS (script verdict); **37006 / 0 / 0** |
   | event_theater_0026.tt | `20261216-053216` (8b222db) | + `xc1de.fps=120` | PASS (`@pass`); **38102 / 0 / 0** |
   | save_pictures_0011.tt + `save_pictures_0011_check.py` | `20261216-052946` (4dd074e) | (none else) | PASS; check PASS (corr 0.959 / 0.906 / 0.844); **8481 / 0 / 0** |
3. **Validation layer, thread**: perf_rotate, run `20261216-053827` (8b222db; `xc1de.fps=120, nvn.replay_backend=thread, gfx.validation=1`): PASS,
   PERF_MEASURE..PERF_END reached (~37 fps); the only VUID is the known geometry-shader `VUID-RuntimeSpirv-maxCombinedClipAndCullDistances-00710`
   (8x, pipeline creation, issue 0063): **no new VUID** (no threading, command-pool, layout or order complaint).
4. **Device-lost path, thread**: run `20261216-054257` (8b222db; `xc1de.fps=120, nvn.replay_backend=thread, nvn.test_device_lost=4000`, 75 s,
   film-0027): the 4000th batch submit reported `VK_ERROR_DEVICE_LOST` (simulated) at 43.2 s; the report `xc1de_boot_devicelost.txt` and the log
   name a pass (`checkpoints: stage 0x1: pass 3840x2160 c1:37 d:129`); the game ran on for 22 s (guest frames logged), no hang, no crash.
   Verdict FAIL by design (a device-lost report).

5. **Performance, perf_rotate A B A B** (`-Save film-0027`, `-DebugMode`, reference ini, same DLL both sides: A = inline (= dev's stream: inline
   records the same calls, 0078), B = `nvn.replay_backend=thread`; settings off default `xc1de.fps=120, nvn.replay_stats=600` (+ the backend key on
   B); no compiler running at each start; OBS attached: CPU-side numbers only; place checked (2 `mpfmap/ma0101` loads, PERF_END reached).
   us/draw = replay ms/frame / draws over the rstats windows inside PERF_MEASURE..PERF_END ("replay" = the front, sync waits included):
   | DLL | run A (inline) | run B (thread) | run A | run B | A mean | B mean | B - A |
   |---|---|---|---|---|---|---|---|
   | 8b222db (A2, move_layout direct: 138 syncs/frame) | `054453` 2.187 | `054804` 2.249 | `055128` 2.058 | `055453` 2.261 | 2.12 | 2.255 | **+0.13 (worse)** |
   | 2930090 (+ move_layout through Rec: 23.5 syncs/frame) | `061137` 2.117 | `061502` 2.040 | `061828` 2.105 | `062154` 2.019 | 2.111 | 2.030 | **-0.081 (-3.8 %)** |
   Final DLL, per frame: front 3.87 -> 3.72 ms (-0.15 ms); back end busy 2.16-2.21 ms; syncs 23.5 (all wait: the back end trails by a few
   records), front waiting 0.11-0.12 ms; 16.0k records, 655 publishes. Sync sites per frame (the A3 list): `nvn_replay.cpp:6927`
   (`report_from_query`, transfer_pre_barrier) 12.8, `:7601` (copy pre-barrier) 2.0, `:7306` (masked depth clear) 2.0, `:1293` 2.0,
   `nvn_gpu_texture.cpp:1011` (copy_regions_to_image) 1.4-1.7, DLSS `api_dlss_replay.cpp:445` / `:747` 1.0 each, `nvn_replay.cpp:6756` 1.0.
   hitch mean fps / 1% low (2 windows each, display-bound at ~100-106 fps with OBS): no difference beyond noise.
   **Result unpinned: far below the plan's -1.0 ms.** The driver time does leave the front (2.2 ms on the back end), but encoding ~16k records
   costs the front almost as much. On one CCD (items 6, 7) the same DLL gains 1.13 ms and the back end needs 1.5 instead of 2.2 ms: the
   unpinned loss is cache-line traffic of the record ring between the two CCDs (nvn-vk is placed by Windows): issue 0082.
6. **4-core stand-in** (`sched.host_cpus=ff000` + process affinity 0xff000 set by a watcher ~0.1 s after the process appeared; DLL 8b222db, 138
   syncs/frame): A `055818` 2.903 us/draw (front 5.34 ms), B `060144` 2.462 (front 4.48 ms): **-0.44 us/draw, -0.86 ms/frame front**; but hitch
   mean fps 102.3 -> 98.4 and 1% low 22.0 -> 13.3 (2 windows each): the back end competes with the guest threads for 4 cores (the plan's
   expectation: no gain or a loss in frame rate on 4 cores). For A5's policy: thread off (or yield) on <= 4 cores.
7. **One CCD, final DLL 2930090** (23.5 syncs/frame; watcher sets process affinity = the mask ~0.1 s after start, `sched.host_cpus` = the mask):
   | mask | A inline | B thread | B - A us/draw | front ms/frame | back end busy | hitch mean fps / 1% low A -> B |
   |---|---|---|---|---|---|---|
   | `fff000` (6c12t, the 120 fps / 6-core stand-in) | `062522` 2.755 | `062846` 2.137 | **-0.62 (-22 %)** | 5.03 -> 3.89 (**-1.13**) | 1.50 ms | 97.2 / 14.1 -> 101.9 / 19.2 |
   | `ff000` (4c8t) | `063212` 2.925 | `063538` 2.312 | **-0.61 (-21 %)** | 5.34 -> 4.21 (**-1.14**) | 1.71 ms | 100.2 / 17.5 -> 101.2 / 17.6 |
   With all threads on one L3 the plan's expectation (-1.0 ms front at <= 20-ish syncs) is met; unpinned (two CCDs) it is -0.15 ms. One pair
   each (OBS attached, display-bound fps): the fps columns are indicative only.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->
- `[nvn] replay_backend = thread` (debug key, `kDebugKeys`, `config/keys.tsv`): the A2 mode itself; stays a debug key until A5's policy.
- `[nvn] rec_publish`, `[nvn] rec_spin` (debug keys): the hand-over interval and the spin-before-yield count, for A5's tuning.
- `[nvn] test_device_lost` (debug key, tests only, like `test_throw_every`): a simulated device loss at the Nth batch submit (the device-lost guard).
- rstats (`[nvn] replay_stats`, debug): `backend thread:` line (syncs/frame, waits, front wait ms, records, publishes, back end busy ms) and
  `backend thread: syncs/frame by direct site:` (per `Frame::cmd()` call site via `std::source_location`): A3's work list. Promoted: documented in
  `docs/DIAGNOSTICS.md` (row "Recorder equality").
- rec_hash's loopback compare now also covers `thread` (shared submission / played targets across threads).

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1. Default settings: play 10 minutes (Colony 9, a battle, a cutscene): picture and frame rate as before (inline is unchanged; the only default
   change is the prologue's own command pool).
2. Debug mode (`[debug] enabled = 1`) + `[nvn] replay_backend = thread`: the same scenes look the same, no crash or stall; the log has
   `nvn.rec: replay_backend = thread`. Optional: `[nvn] rec_hash = 600` -> `nvn.rechash: loopback:` lines show 0 mismatches, 0 unsynced.

## History
- 2026-12-16 04:57: new
- 2026-12-16 04:57: status new -> triaged
- 2026-12-16 04:57: status triaged -> in-progress; branch  -> feature/rec-thread
- 2026-12-16 06:30 (xc1de-feature): implemented (commits db9b604..2930090 + docs). Thread mode works: 0 mismatches / 0 unsynced over all five
  guard scripts, no new VUID, device-lost path reports a pass. Perf: -0.08 us/draw (-0.15 ms front) unpinned, far below the plan's -1.0 ms;
  on one CCD -1.13 ms front (`fff000`) / -1.14 ms (`ff000`). Follow-up filed: 0082 (nvn-vk placement in the render thread's L3 domain).
  **Open decisions for the user** (none blocking review): (a) keep the `move_layout` conversion (commit 2930090, strictly A3's kind of work, 138 ->
  23.5 syncs/frame) in this branch or move it to A3; (b) whether A3 (convert the remaining sites + move the submit) is still worth doing before
  0082 shows whether the cross-CCD hypothesis holds: the plan's G1-style decision; (c) the issue number 0082 was taken on this branch: renumber
  on merge if dev has an 0082.
- 2026-12-16 06:39: status in-progress -> fix-ready
- 2026-12-16 07:00: review (`/code-review medium`, main session): two findings, fixed in e298eb0. (1) A throw while a record played on
  nvn-vk would reach std::terminate (detached thread, no catch); in loopback the submission's catch dropped it. Now the back end catches,
  skips the rest, and the front's next wait throws once (end/drop log it); rec_hash's g_main_lock is released by RAII. (2) `drop()` played
  the queued records of an aborted recording (they may name objects the unwind destroyed); now the abort path marks them discarded and the
  back end skips what it has not played. Unit tests `gfx_nvn_rec` 11/11 x10 (new: `thread_drop_skips_unplayed_records`,
  `thread_record_that_throws_is_reported_on_the_front`). Runs: perf_rotate thread + rec_hash `20261216-065236` PASS, **18022 / 0 / 0**,
  0 errors; abort path thread + `nvn.test_throw_every=997` `20261216-065556`: 12 recordings threw and were dropped, the game
  ran on, rec_hash 11915 / 0 / 0; verdict FAIL by design (injected errors).
- 2026-12-17 15:07: status fix-ready -> verifying
