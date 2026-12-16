---
id: 0081
title: MT replay A2: the Vulkan back-end thread (replay_backend = thread), syncs at unconverted sites
type: feature
status: in-progress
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
1.

## History
- 2026-12-16 04:57: new
- 2026-12-16 04:57: status new -> triaged
- 2026-12-16 04:57: status triaged -> in-progress; branch  -> feature/rec-thread
