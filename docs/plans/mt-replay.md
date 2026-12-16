# mt-replay: multi-threaded NVN command replay (design)

Issue(s): docs/issues/0051-plan-multi-threaded-nvn-command-replay-vulkan-re.md · Branch: `feature/mt-replay-plan` · Worktree: `.claude/worktrees/mt-replay-plan`

A design document, no code. It is the brief for a later series of feature issues (section "Steps"). Whoever picks one
up reads this file and that issue. File:line is `RT/src/gfx/nvn/...` (`RT` = `third_party/fefw-recomp/runtime`) at
dev@8478a6c; findings are marked [measured], [read in code] or [guess].

## Goal
Take 1.5-3 ms off the render thread's 6.4 ms of replay per frame (Colony 9, 1700 draws) by spreading the work over more
threads, in steps that each ship behind a key, each with a guard test, with the single-thread path kept as the default
until a step is proven. Done for this issue = this document, reviewed.

**Recommendation in one paragraph.** Do not start with N-way parallel recording. Build it in two stages:
**Stage A, a Vulkan back-end thread** (the replay keeps its single state machine and writes a compact command stream;
a second thread makes the Vulkan calls, in the same order), then, only if the numbers still ask for it, **Stage B,
parallel front ends** (several threads replay chunks of the frame into command streams, a serial stitch patches layouts
and plays them in order). A moves the measured 2.2 ms of driver time off the render thread without touching one of the
472 file-scope variables of `nvn_replay.cpp`, and its output can be proven identical to today's call for call. B is the
"weeks, high risk" item of 0047 and becomes smaller and safer on top of A, because a command stream can be patched at
stitch time and a `VkCommandBuffer` cannot. And B's extra gain is not usable today: the frame builder (guest-83, 6.0 ms)
is the co-limiter, so anything below about 5 ms on the render thread buys no frame rate until the builder is faster.

## Context and pointers

### What limits the frame (0047, run R2 `work\sandbox\perf-survey\runs\20261214-123140`) [measured]
- Render thread: replay 6.1-6.4 ms + end of frame = 6.8 ms of work per 8.62 ms frame. Frame builder (guest-83): 6.0 ms.
  GPU 6.0 ms. This PC already sits at the 116 fps VRR cap: the gain here is headroom and 1% low; the fps gain is for
  CPUs at 0.45-0.8x this single-thread speed (0047: 0.6x is about 84 fps with the render thread as the limit).
- One submission per frame, 2 command lists, 18.2 k commands (`nvn.gprof`: `submit 1.19 (1.0/f) ... rec 7.33 (2.0 lists,
  18173 cmds/f)`). The lists are complete when the replay starts (`nvn_gpu.cpp:1224` `submit`), so a pre-scan of the
  whole frame is possible.
- rstats: replay 6.36 ms = draw setup 4.28 + vkCmdDraw 0.38 + rest 1.69; per draw us: sets 0.91, pass 0.55, pipe 0.46,
  dyn 0.25, vb 0.14, call 0.22, head 0.08, fb 0.06.
- **Driver time inside the replay, by caller (sampler, % of the render thread's wall time): begin_draw 6.5, ensure_pass
  6.4, Frame::alloc_set 3.5, build_set 2.8 (vkUpdateDescriptorSet), set_dynamic_state 1.9, bind_sets 1.8, end_pass +
  barriers 3.0 = 25.9 % = 2.2 ms per frame.** This is the part Stage A moves. The other 4.2 ms is the replay's own code
  (state tracking, resolving bindings, hashing, cache lookups): the part Stage B spreads.
- 4-core stand-ins (0047 table): `55` (4 cores, no SMT) replay 5.0 ms, `ff` (4c8t) 5.8-6.2 ms: with SMT the render
  thread already shares physical cores with guest threads and main's job polling (30 points of a core). 2c4t: the
  builder is the limit. So below 6 free hardware threads a new thread competes with the chains that limit the frame.

### Shape of a frame (trace of run `runs\20261214-134812`, one traced frame, 1735 draws) [measured, this session]
Counted from the `nvn.trace` lines (draws grouped by their `rt ... | ds ...` target set, the game's `Barrier` commands
ignored, a dispatch cuts):
- 82 target-set segments. **One holds 897 draws (52 %, the G-buffer), the next 256 (UI on the 4K target), then 98, 80,
  38, 36, 36, 35, 32, 28, 21, 20**; 6 segments hold 80 % of the draws, 12 hold 90 %, the median segment is 1 draw.
- 294 `Barrier` commands, 29 clears, 1 dispatch. The barriers are what restarts the G-buffer pass 275 times (0047
  counted 584 passes, 79 % on the same targets): `Op::Barrier` (`nvn_replay.cpp:8353`) ends the pass unless
  `[nvn] barrier_keeps_pass` (:775, default off) applies. [read in code; the per-restart reason counter of 0047
  "diagnostics wanted 1" would confirm it]
- Consequence for chunking: "one chunk per render-target change" gives one chunk with half the frame. Chunks must cut
  **inside** a target segment, at any draw boundary. That is cheap: a chunk that starts mid-segment just begins its own
  pass with LOAD/STORE (one more restart per cut, against ~500 today), so neither secondary command buffers nor
  suspend/resume are needed.

### The replay's shared state today [read in code]
One state machine on one thread (`nvn-render`, `nvn_gpu.cpp:274`), recording into one primary command buffer `F->cb`
from one command pool per submission slot (`create_slot` :312), submitted by `flush_batch` :355. `nvn_replay.cpp` has
**472 file-scope `g_` variables and 90 mutable function-static locals** (scratch vectors, memo tables, `static const`
config reads are another 61); `nvn_gpu_pool.cpp` 30, `nvn_gpu_texture.cpp` 18, `nvn_pipeline.cpp` 11 more.

| State | Where | Read / written by a draw | Order-dependent? |
|---|---|---|---|
| NVN state `S` (`GState`, ~6 KB: stages, 16 vtx, 6x16 ubo/ssbo, 6x64 tex, targets, raster state, push constants) | :71-125; written by the bind cases of `run_list` :7742-8137 | read everywhere | yes, but a pure function of the command stream: a bind-only scan reproduces it at any cut |
| Dirty bits `g_dirty`, `g_vb_dirty_mask`, `g_ubo_dirty_mask`, `g_ubo_bind_gen`, bound-slot masks `g_bm_*` | :143-145, :354; `mark_dirty` :7675 | written by binds, cleared by `begin_draw` | derived from `S`; "all dirty" is a valid state at any cut (what `end_pass` :1043 already sets) |
| Open pass `P`, pass flags `g_want_depth_ro`, `g_depth_general`, `g_color_general`, `g_color_feedback`, `g_pass_unsafe`, `g_prog_writes` | :134-153, :512-516; `ensure_pass` :1277, `end_pass` :992 (36 call sites: 1195 ... 8824) | every draw | local to the command buffer; closed at a cut |
| Bound Vulkan state of the command buffer: `g_bound_pipeline`, `g_bound_ds*`, `g_bound_vb*`, `g_bound_ib*`, `BoundDynState`, `g_pushed0`, `g_sets_cb`, `g_vb_bound_in_cb` | :217-290, :358, :428 | every draw | per command buffer; `invalidate_bound_state` :266 at a cut |
| Tracked barriers: `g_pending`, `g_tracked`, `g_pending_write_mem`, `g_wm_last_*` | :146-173; `end_pass`, `ensure_pass` :1293-1322, `flush_write_mem_barrier` | pass begin/end, `do_write_memory` | yes: in GPU order. A full memory barrier at a cut resets it (what `split_flush` does, `nvn_gpu.cpp:1090`) |
| **Texture layouts and content flags**: `TexGpu::layout`, `uploaded`, `gpu_written`, `streamed`; `Texture::cpu_dirty` (atomic, written by the game thread's write watch) | `nvn_gpu_texture.cpp`: `tex_transition` :2296, `tex_layout` :2306, `tex_mark_gpu_written` :2315, `tex_ensure_current` :2093 | pass begin (:1340 `fresh` decides CLEAR or LOAD), `prepare_textures` :2393, copies, clears | **yes, the hard one**: the layout is tracked at record time, so a chunk recorded out of order does not know its entry layouts |
| First-use uploads | `tex_ensure_current`; `Frame::prologue` (`nvn_gpu.cpp:546`, sites :2556, :3396, pool :1317); `tex_preupload` in `replay_begin_submit` :8598 | a draw whose texture the CPU wrote | order-free when it goes to the prologue (no command of the submission touched the texture yet); else ends the pass, in order |
| Mirror capture (pool copies): chunk buffers, `used`/`touched`/written bitmaps, `cap_ensure` copies into the prologue, `cap_note_write`, `g_mirror_stale`, `g_cur_frame`, escape counters | `nvn_gpu_pool.cpp`: `mirror_capture_bind` :1490, `resolve_read` :1901, `cap_ensure` ~:1296, `mirror_capture_end` :1847, `mirror_begin/end_submit` :2179/:2170; the capture itself is taken on the game thread at submit (`mirror_capture_take` :1677) | every buffer bind (ubo, vb, ib: `resolve_read` 1.2 %) | reads are idempotent per page (first bind of a page copies it, later ones find it valid); **GPU writes into copies (xfb, compute, `do_write_memory`) are ordered** and feed the write-back at the end |
| GPU-write log `g_gw` (`note_gw`, `gw_settled`, `gpu_wrote`) and compute shadows / `out_*` (results back to game memory) | :449-480, :2674-3070; `nvn_gpu_pool.cpp:2411-2840` | xfb draws, dispatches, any op when `out_any()` (:7750) | yes; rare (1 dispatch a frame) |
| Descriptor sets: per-submission `g_set_cache` (content key -> set), `Frame::alloc_set` (one pool chain per slot), scratch `t_set_scratch` | :185-216, :3154 `build_set`, :3980 `bind_sets`; `nvn_gpu.cpp:659` | 1330 of 1727 draws build a set, 42 % cache hits | no: a cache; a per-thread cache only loses hits. The descriptor pool needs external synchronisation (one per thread) |
| Upload memory `Frame::upload` / `staging` (bump allocator in the slot), `g_push_buf`, `g_cs_c0` | `nvn_gpu.cpp:570-640`; :126 | support buffer, driver constants, pushed uniforms per draw | no; needs a per-thread arena |
| Pipelines: `g_gfx` + direct-mapped `g_gfx_fast` (no lock, render thread only), `prog_layout` under `g_layout_mu`, GPL link state under `g_mu`, `g_pipe*`, `g_pl`, key memo | `nvn_pipeline.cpp:75-84`, :677, :1331; `nvn_gpl.cpp:83` | 1100 lookups a frame, creation on a miss (async workers exist) | no: a cache, but the fast table and `g_gfx` are unsynchronised |
| Texture / sampler resolution: `TpoolSnap`, `SpoolSnap`, `ResMemo`, views (`tex_attachment_view` :2503, `tex_view`), `sampler_for` :2666 | :1682-1870 | 3800 resolves a frame; views are created on a miss and cached in the texture | no (caches), but unsynchronised; view creation mutates the texture object |
| Feedback loops: `g_fb_clone`, `g_fb_use`, `g_fb_valid`, `g_fb_seen`, fb memo | :2060-2290 `feedback_prepare`; `fb_sweep` :8807 | draws that sample their own target (decals on the G-buffer) | yes: the clone is a copy of the target "as of now", recorded in order; `g_fb_valid` is cleared by clears, copies, dispatches, barriers |
| Queries and reports: `g_occ_*`, counter windows `g_cw[2]`, `g_xq_pool`, `g_pending_reports`, `g_docc_*` | :493-570, :6803-7170, :7711-7740; `Op::ReportCounter` :8266, `ResetCounter` :8311 | wraps draws; results are copied to game memory in order | yes: a query spans draws, and a pending report must be flushed before an op that reads its address (`pending_reports_before_op` :7068) |
| Transform feedback: `g_xfb_*`, counter buffer | :532-545, `begin_draw` +432 | xfb draws | yes |
| Early-Z, mask, temporal, scene upscale, DLSS hand-off (`g_earlyz_*`, `g_scene_depth`, `tsr` cache, `take_scene_depth` :8944) | :324-345, :3073-3130, :4608-5110, `api_dlss_replay.cpp` | marked draws; `Op::EvaluateDlss` :8438 records through NGX into the command buffer | yes at their own points; NGX needs the real command buffer |
| Device-fault checkpoints | `ensure_pass` :1427, `vk_device.cpp:1518` (a mutex + map: already thread-safe) | each pass | per command buffer |
| Diagnostics: `g_rs` (rstats, TSC zones), trace (`g_trace*`, `TRACE`), draw ring :5981, `g_draw_idx`, gpass stamps, `rt_check` :802, hot keys :626, `g_dbg_depth` debug labels, `counters()` (atomics) | :571-900 | every draw | no, but all are plain globals |
| Frame bookkeeping: `F`, deferred destruction by serial (`Frame::defer`, `defer_destroy`), `g_rt_cpu_readback` :1172, `film_probe` :381, `g_split_since` (`split_draws` :1054, off) | `nvn_gpu.cpp:654` | end of submission | per submission |

Already correct for more threads [read in code]: `counters()` are atomics; `cmd_checkpoint` locks; `prog_layout` locks;
the GPL workers and texture preparation (`texprep`) already run beside the render thread; destruction is deferred by
serial, so a handle recorded in this submission lives until it has completed. `split_flush` (`nvn_gpu.cpp:1044`) and the
prologue show that the replay can already continue in another command buffer at a pass boundary, and that several
primaries submitted in order work.

### Vulkan rules the design rests on [spec knowledge, to re-check with the validation layer in step A1]
- A command pool and the command buffers allocated from it are externally synchronised: two threads may not record into
  two buffers of one pool at once. Today the prologue and `F->cb` share `s.pool`.
- `vkAllocateDescriptorSets` needs the pool to itself; `vkUpdateDescriptorSets` needs only the set.
- Command buffers of one `vkQueueSubmit2` run in array order; a render pass cannot span two primaries without
  suspend/resume.
- External synchronisation is about simultaneous use, not thread identity: a thread may record into a buffer another
  thread recorded into, once that thread has stopped.

## The options

| | Option | What it needs | Gain on the render thread (base 6.4 ms, R2) | CPU cost | 4-core |
|---|---|---|---|---|---|
| 1 | Chunk per render-target segment, own primary each | everything of option 3 | poor: one segment is 52 % of the draws [measured]; at best 6.4 -> ~4.3 ms with any thread count | as 3 | as 3 |
| 2 | Secondary command buffers inside one dynamic-rendering pass (`VK_RENDERING_CONTENTS_SECONDARY_COMMAND_BUFFERS_BIT`, inheritance info with the attachment formats) | as 3, plus: no state is inherited, so each secondary rebinds everything; pass flags (`depth_ro`, feedback bits) must be known before the pass begins, i.e. before its draws were replayed | no better than 3: cutting mid-segment with a pass restart costs one `vkCmdBeginRendering` (~0.9 us) per cut | as 3 | as 3 |
| 3 | **Stage B: N front ends over equal-sized chunks, cut at any draw boundary** | replay context struct instead of globals; bind-only pre-scan with `S` snapshots; per-chunk layout tracking + stitch; locked or per-thread caches; per-thread descriptor pool and upload arena; serial fallback for chunks with ordered effects | -2.5 to -3.2 ms with 2-3 threads (0047 estimate; serial part ~0.9 ms: pre-scan 0.35 + begin_submit 0.18 + DLSS 0.15 + stitch 0.2) [estimate] | +10-15 % of the replay's CPU (state rebinds at cuts, lost set-cache hits, pre-scan decodes binds twice) | none below 6 hardware threads [0047 measured the shortage; the effect of B is a guess] |
| 4 | **Stage A: Vulkan back-end thread** (the replay encodes its `vkCmd*` calls into a stream; one thread plays it into the command buffer and submits) | an encoder for ~60 `vkCmd*` functions (225 call sites in `nvn/*.cpp`, 155 in `nvn_replay.cpp`), deep copies of pointer arguments, a `sync()` for paths not converted, own command pool for the prologue | -1.3 to -1.9 ms: driver 2.2 ms leaves, encoding ~25 k calls a frame costs 0.3-0.4 ms [estimate from the measured driver share]; -1.8 to -2.2 with descriptor alloc + update moved too | +0.6 ms a frame (encode + decode) and a second thread 25-30 % busy | [guess] neutral or worse on 4 threads; needs the pinned runs |
| 5 | Streaming replay (start replaying a list while the game still records it) | list hand-over before `submit` | 0: latency only, the render thread's work is the same | 0 | - |

Stage A then B is option 4 followed by option 3 *on the command stream*: B's front ends write streams, the back-end
thread plays them in order into **one** command buffer. That removes three of B's hard parts: no per-thread command
pools and no multi-buffer stitching in Vulkan; the entry layout of a texture's first use in a chunk becomes a
placeholder record the stitch fills in (`oldLayout`, and CLEAR or LOAD of a fresh target) before the stream is played;
and the tracked-barrier state stays serial in the back end's order. The floor is then the back-end thread itself
(1.6-2.2 ms), which is below the builder's 5-6 ms anyway.

### Expected numbers, in order of work [estimates on measured shares]
| After | Render thread replay | Note |
|---|---|---|
| today (R2) | 6.4 ms | builder 6.0 ms |
| 0049 (items 2, 3) + item 4 (pass restarts) + item 7 (unchanged sets) | ~4.9-5.2 ms | -1.2 to -1.5 ms single-threaded; the driver share falls to ~1.6 ms (fewer `BeginRendering`, no checkpoint strings, fewer set updates) |
| + Stage A | ~3.6-4.0 ms; back end 1.6-2.0 ms on its own thread | builder is the limit (5.0-5.2 ms after 0050) |
| + Stage B, 3 front ends | ~2.0-2.4 ms (floor: the back end) | no frame-rate gain while the builder is above ~4 ms |

## Design: Stage A (back-end thread)
- **`Rec`**: an object the replay records through instead of `vkCmdX(F->cb, ...)`: `F->rec.bind_pipeline(...)` etc. Two
  modes, chosen once per run by `[nvn] replay_backend = inline | thread` (default `inline`): `inline` forwards to
  `vkCmdX(cb, ...)` at once (today's behaviour, same calls, same order); `thread` appends a fixed-layout record (id +
  arguments, pointer arguments copied behind it) to a chunked single-producer / single-consumer queue.
- **Back-end thread** (`nvn-vk`): plays records into the command buffer. It also runs `vkEndCommandBuffer` and the
  queue submit of the batch as records, so the order on the queue stays the order of recording.
- **`rec.sync()`**: the front waits until the back end has played everything, after which the front may use the
  command buffer directly. Every call site not converted yet (texture uploads, NGX/DLSS evaluate, snapshots, traces,
  the present path) calls it first. This is what makes A shippable in steps: correctness never depends on how many
  sites are converted, only the gain does. rstats counts syncs per frame.
- Hand-over: the front publishes at pass ends and every N records; the back end spins while a submission is open and
  sleeps between submissions (a sleeping consumer would add Windows wake-up latency per hand-over; 0014 measured that
  class of cost). On a machine short of threads it yields instead (key).
- The prologue gets its own command pool (it is recorded by the front while the back end records `F->cb`).
- `Frame::alloc_set`, `vkUpdateDescriptorSets`: first stay on the front (legal: the pool is only used there); moved to
  the back end in a later step (the front hands out a set index of the submission, the back end allocates and updates
  before the bind that uses it).
- Lifetime: records hold raw Vulkan handles. Safe because destruction is deferred until the submission's serial has
  completed; the two places that destroy at once after idling the GPU (`flush_deferred_destroys`, device-lost and
  abort paths `replay_abort_submit` :8852) must `sync()` or drop the queue first. To audit in step A2.
- What does not change: every global of the replay, every cache, layout tracking, mirror capture, queries. The front
  never reads anything back from a command buffer, so nothing in it depends on when the calls are made.

## Design: Stage B (parallel front ends), on top of A
1. **`ReplayCtx`**: the per-recording state of the table above (S, dirty bits, P and pass flags, bound state, set
   cache, scratch, memos, rstats, `Rec` stream, upload arena, descriptor pool) moves from file scope into a struct;
   functions take it (or a `thread_local` pointer to it as the first mechanical step). Process-wide caches stay global
   and get a policy each: pipelines = shared map under a shared mutex + per-context fast table; `prog_layout` = already
   locked; views and samplers = lock on a miss; texture/sampler pool snapshots and `ResMemo` = per context.
2. **Pre-scan** (serial, render thread): walks the submission's lists once, applies only the bind cases to a scratch
   `S`, counts draws, and classifies ops. It picks cuts at draw boundaries for equal draw counts and stores the `S`
   snapshot of each cut. **Serial ops** (every op at or above `Op::DrawArrays` that is not a plain draw or a colour /
   depth clear of the bound targets: copies, `ClearTexture`, dispatches, reports and counter resets, xfb, DLSS,
   `UpdateUniformBuffer`, `FenceSync`, `SignalEvent`, and any draw while `out_any()`, a query window or xfb is active)
   end a parallel region: the chunk containing them is replayed by the stitch thread in order, as today. In the traced
   frame that leaves the G-buffer, shadow and UI runs parallel.
3. **Chunk replay**: a context starts from the snapshot with everything dirty and no pass open, and records into its
   own stream. It keeps its **own layout table**: the first use of a texture in the chunk records a placeholder
   ("needs layout L on entry", for a render target also "CLEAR if never written"); later transitions are ordinary
   records. It reports each texture's exit layout and "written" flag.
4. **Stitch** (serial, in chunk order): for each chunk, fills the placeholders from the true `TexGpu::layout` /
   `gpu_written`, then applies the chunk's exit states to the textures, puts a full memory barrier between chunks
   (the tracked `g_pending` list does not cross a cut), and hands the stream to the back end.
5. **Ordered side effects inside a parallel chunk**, each needs its rule:
   - first-use upload (`tex_ensure_current` on `cpu_dirty`): the pre-scan cannot do these ahead (which textures a draw
     binds is only known by replaying it), so a worker that meets a texture needing an upload takes it from a locked
     "upload once" table; the upload goes to the prologue, which runs before every chunk. A texture that an earlier command of this submission wrote (the case that today
     ends the pass) makes the chunk **fall back to serial**.
   - mirror capture binds: `cap_ensure` copies go to the prologue (order-free) but its bitmaps and chunk table are
     unsynchronised: per-page atomics or one lock for the miss path; `cap_note_write` only happens in serial chunks.
   - feedback clones: the copy is recorded in the chunk's own stream (in order by construction); `g_fb_clone` (the
     clone images) becomes a locked pool, `g_fb_use` / `g_fb_valid` per context.
   - early-Z mask, temporal G-buffer note, scene upscale: serial until looked at (they key on single marked draws).
6. **Determinism**: the cuts depend only on the command stream and the worker count, never on timing, so a frame
   records the same stream every time for a given `[nvn] replay_threads`. The fall-back to serial is decided by the
   pre-scan or by a rule a worker hits deterministically (not by a race); a worker that hits such a rule discards its
   stream and the stitch replays the chunk.

## Steps
Each step is one feature issue, on its own branch, behind a key that defaults to today's behaviour, with tiers 0-2 and
the listed guard before review. Standard perf run for all: `agent-run.ps1 -Script tests\tt\perf_rotate.tt -Set
xc1de.fps=120,nvn.replay_stats=600` (place checked before numbers; compare us/draw, not ms/frame).

**Prerequisites (single-threaded work that comes first; none of it depends on this plan)**
- P1. 0049 (0047 items 2, 3): checkpoint tag, `fs_list_matches`, `run_list` allocations, `push_uniforms` +
  `ubo_only_rebind` defaults. In progress on another branch. It also changes which driver calls a draw makes, so Stage
  A's numbers must be re-based after it.
- P2. 0047 "diagnostics wanted" 1 and 3: rstats passes per frame with the reason of each restart; set-cache hits with
  unchanged inputs. Needed to size items 4 and 7, and as guards for B (a cut adds restarts: the counter shows them).
- P3. 0047 item 4 (fewer pass restarts; first candidate: the 294 game barriers a frame) and item 7 (skip unchanged
  sets). Both shrink the front end and the driver share.
- P4. 0050 (write-watch split) on the builder: without it the builder at 6.0 ms caps what any render-thread work buys.
- **Gate G0** (an investigator run, no code): rerun `perf_rotate` unpinned and with `sched.host_cpus=55/ff/fff` +
  process affinity as in 0047. Go on to A only if the render thread is still the limit or within 0.5 ms of the
  builder on some configuration. Record replay ms, us/draw, builder ms, the driver share (sampler:
  `prof.sample_hz=500`, `prof.sample_out`) in this file.

### Gate G0 result (2026-12-15/16, xc1de-investigator): **GO for Stage A** [measured]
Runs: DLL dev@75edcb6 clean (`C:\...\xc1de-ns2-recomp\build\rt`, the installed build; dev@70869d4 differs in docs only),
reference ini, fixture film-0027 (Colony 9, place checked: 2 `mpfmap/ma0101` loads per run), `tests/tt/perf_rotate.tt`,
sandbox `F:\Games\XB\work\sandbox\mt-replay-plan\runs\<stamp>`, all PASS, errors 0. Settings off default besides the
reference ini (all -Set): `debug.enabled=1`, `xc1de.fps=120`, `nvn.replay_stats=600`, `prof.sample_hz=500`,
`prof.sample_window_s=10`, `prof.sample_out=<tag>.folded`; **P** = the pending prerequisite keys
`nvn.push_uniforms=1,nvn.ubo_only_rebind=1` (0049 item 3, not default yet) and `memory.ww_hot_cold=1,memory.vamm_run_reserve=1`
(0050, not default yet); pinned = `sched.host_cpus=<mask>` + process affinity set by a scratch watcher 65 ms after start
(the runtime logged `host_cpus X: using processors X of X`). `render_place` and `pick` on their defaults (`auto`), so the
runtime placed threads as it would on a CPU with that many processors. Measured turns only (PERF_MEASURE..PERF_END,
log ~154-176 s; sampler windows t160+t170). Compilers were checked before each start (one cmake/ninja build was waited
out before the first run); other agents' sandbox games ran between runs (the agent-run lock), never during one.

| run | variant | replay ms (rstats) | draws/f | us/draw | render thread ms (hitch `replay`) | builder ms: other + submit + sync = chain (its present wait) | builder - render | driver in replay: % of wall = ms (% of replay) | nvn-render busy % (limiter spin) |
|---|---|---|---|---|---|---|---|---|---|
| 234750 | unpinned, dev defaults **(console cores pushed to the frequency CCD: see note 1)** | 5.27-5.66 | 1800-1870 | 2.95 | 5.6-5.7 | 5.2 + 2.0 + 0.6-0.9 = 7.8-8.1 (1.2-1.3) | +2.2 | 20.6 % = 1.9 ms (37 %) | 65.9 (5.2) |
| 002500 | unpinned, dev defaults (rerun: console cores 1554, nvn-render placed on processors 0-1) | 4.11-4.34 | 1800-1880 | 2.3 | 4.4 | 5.1 + 1.85-1.88 (poll 1.76-1.80) + 0.22-0.27 = 7.2 (1.6) | +2.8 | 18.1 % = 1.6 ms (38 %) | 57.7 (6.8) |
| 235111 | unpinned, P | 3.88-4.03 | 1785-1895 | 2.16 | 4.2 | 5.2-5.5 + 0.24 + 0.3-0.5 = 5.8-6.3 (2.7-3.1) | +1.6 to +2.1 | 15.7 % = 1.4 ms (36 %) | 53.4 (5.5) |
| 001544 | `fff` (6c12t, V-cache CCD), P | 3.90-4.13 | 1680-1840 | 2.3 | 4.2-4.4 | 3.75-4.9 + 0.2 + 0.3-0.95 = 4.2-6.0 (3.3-4.7) | -0.1 to +1.6 | 16.8 % = 1.5 ms (38 %) | 55.1 (6.3) |
| 000003 | `fff000` (6c12t, frequency CCD, 32 MB L3: the common 6-core stand-in), P | 5.35-5.66 | 1780-1875 | 3.0 | 5.7 | 5.1-5.3 + 0.25 + 0.55-0.7 = 5.95-6.25 (2.9-3.1) | **+0.25 to +0.55** | 21.5 % = 2.0 ms (37 %) | 69.4 (5.9) |
| 000458 | `ff000` (4c8t, frequency CCD), P | 5.94-6.26 | 1790-1875 | 3.35 | 6.3-6.4 | 5.5-5.6 + 0.28 + 0.5-0.85 = 6.3-6.75 (2.6-2.7) | **0 to +0.4** | 23.0 % = 2.1 ms (36 %) | 76.3 (5.9) |
| 000822 | `55` (4c4t, V-cache CCD, console core model off: < 6 processors), P | 3.66-3.92 | 1650-1875 | 2.15 | 4.0-4.1 | 3.5-3.8 + 0.15 + 0.02-0.08 = 3.65-4.05 (4.6-5.0) | **-0.4 to 0: render thread is the limit** | 14.6 % = 1.3 ms (35 %) | 52.2 (7.1) |

Builder chain = `nvn.gprof` frame - present - acquire (wall time of guest-83, its waits for other guest threads included:
`guestWait` 0.7-2.2 ms in the hitch lines); render thread = the hitch line's `replay` (its `present` 2.6-4.6 ms is limiter +
vkQueuePresent). Driver = sampler samples of nvn-render with an `nvoglv64` frame under `run_list`, as % of the thread's
wall samples, times the frame time (method reproduces 0047's R2: 25.5 % here vs 25.9 % there).

Notes.
1. [measured] Run 234750: `sched: console cores in processor slot 0 of 1 (mask fff000)` and `render_place = auto: no free
   physical core ... reserved by other nxrt processes 3ffc`: some other nxrt process held the V-cache slot at 23:47 (no other
   game was running; not identified), so the "unpinned" run put the console cores on the frequency CCD and left nvn-render to
   Windows. It is a frequency-CCD run with defaults, not the unpinned baseline; 002500 is the rerun.
2. [measured] **fps and 1% low are contaminated** and not used: 11-32 frames over 2x the median per 10 s (worst 42-124 ms,
   1% low 25-39) in every run except `55` (3 per window, 1% low 99-100), one `fff` window (95.8) and the rerun 002500
   (10 per window, 1% low 85-90). Hitch median 8.5-8.6 ms
   (not display-capped; swapchain 1920x1080 SDR, the displays were off). OBS/GameSentenceMiner were attached per the overnight
   brief; that `55` (console core model off) is the clean one is noted, not explained [guess: coincidence of capture timing;
   worth one A/B in 0038 or 0055].
3. [measured] The driver share of the replay is stable at **35-38 %** in every configuration (0047 R2: 36 %); in ms it scales
   with the core: 1.3-1.5 ms on the V-cache CCD, 1.9-2.1 ms on the frequency CCD. Top callers unchanged: begin_draw, ensure_pass,
   run_list (barriers), bind_sets, set_dynamic_state, end_pass; alloc_set + build_set fell from 5.1 % (R2) to 1.4 % with
   push_uniforms/ubo_only_rebind (P).
4. [measured] Against the plan's "expected numbers" row for the prerequisites (replay ~4.9-5.2 ms): on the V-cache CCD with the
   render thread placed the replay is already **3.9-4.1 ms (2.15-2.3 us/draw, R2 3.7)**; on the frequency CCD 5.4-6.3 ms
   (3.0-3.35 us/draw). The builder fell less: its chain is 5.8-6.3 ms unpinned and on the frequency CCD, 3.7-6.0 on `fff`/`55`.
   Unpinned, P against dev defaults (235111 vs 002500): builder chain 7.2 -> 5.8-6.3 ms (write-watch poll 1.8 -> 0.15 ms),
   replay 4.2 -> 3.95 ms (2.3 -> 2.16 us/draw). With today's defaults the builder leads by 2.8 ms everywhere unpinned.

**Decision: GO for Stage A (A0, then A1/A2, gate G1 after A2's numbers).** The gate's condition holds on four of the
configurations: the render thread is the limit on `55` and within 0.55 ms of the builder on `fff000`, `ff000` and in one
`fff` window. On `fff000`, the closest stand-in for the 120 fps / 6-core target, both chains are ~6 ms: a 6-core CPU at
~0.7x this core's single-thread speed has both at ~8.6 ms, i.e. at the 120 fps line, and Stage A's 1.6-1.7 ms (driver
2.0 ms minus encoding ~0.3-0.4) takes the render thread off it. Caveats that go into the A-series briefs:
- Stage A alone raises no frame rate where the builder is the longer chain (unpinned here, `fff000` by 0.3-0.5 ms): the
  builder work (0054/0055, 0063 for the set misses, the 0049/0050 default flips) stays the parallel priority, and G1 must be
  judged on 1% low and busy ms, not on fps at the cap.
- `55` (4 hardware threads) is where the render thread limits, but it has no spare hardware thread for a back end: A5's
  `auto` rule must leave A off below 6 hardware threads unless a `55`-type run shows a gain (plan risk row 4).
- The P keys are part of the measured state; G1's comparison runs must use the same key set (or their new defaults).

**Stage A**
- A0. New probe `[nvn] rec_hash` (debug key): a running hash per submission over every `vkCmd*` the replay issues
  (function id + argument bytes, handles included), logged every N presents and on demand; plus rstats `vk calls/frame`.
  With `[test] deterministic` and a fixture it is the equality check for every later step ("same frame -> same
  stream"). Guard for the probe itself: two runs of the same build and script give the same hashes for the frames a
  script marks (if they do not, 0007's determinism question has to be answered first: then compare per-pass sub-hashes
  of a paused scene, `tests/tt/paused_cutscene_0016.tt`, instead).
- A1. `Rec` in `inline` mode only: convert the draw path (`begin_draw`, `ensure_pass`, `end_pass`,
  `set_dynamic_state`, `bind_sets`, the `do_draw_*` functions, clears). No behaviour change. Guard: `rec_hash` equal
  before/after on the marked frames; rstats us/draw within noise (+-0.05); validation-layer run (`gfx.validation=1`,
  debug) clean.
- A2. The back-end thread, `replay_backend=thread`, `sync()` at every unconverted site and at the end of each
  submission; prologue pool split; lifetime audit. Guards: `rec_hash` computed on the back end equals inline mode;
  validation with thread-safety checks clean over `perf_rotate`, `film_0027.tt`, `event_theater_0026.tt`,
  `save_pictures_0011.tt` + its check script; device-lost path exercised once (the checkpoint report still names a
  pass); rstats: syncs/frame, back-end busy ms, front ms. Expected: front -1.0 ms or better at <= 20 syncs a frame.
- A3. Convert the remaining hot sites until syncs/frame is single-digit in Colony 9 and in a cutscene; move the
  end-of-submission submit to the back end. Guard as A2 + `@shot` pairs inline/thread at fixed frames (equal within
  the tolerance of 0007's compare, or bit-equal where `[test] deterministic` holds).
- A4. Descriptor allocation and update on the back end. Guard: rstats `sets` zone falls by the alloc+update share
  (0.31 us/draw in R2); hash and shots as before.
- A5. Thread policy: `replay_backend=auto` = `thread` when the process has >= N hardware threads (N from the pinned
  runs `55`, `ff`, `fff`, unpinned; 4 runs x 2 modes), spin or yield by the same rule. Default flip only after a soak
  (below). **Gate G1**: if the front is <= the builder on every measured configuration, stop here and close the series.

**Stage B** (only past G1)
- B1. `ReplayCtx` refactor, single-threaded, no behaviour change, in 4-6 mechanical commits by state group (bound
  state; pass; set cache and scratch; memos; diagnostics). Guard: `rec_hash` equal after every commit; us/draw within
  noise; `check.ps1`.
- B2. Pre-scan + cut **single-threaded**: `[nvn] replay_chunks = N` replays the frame as N chunks one after another
  on the render thread, each from its snapshot, with the layout placeholders and the stitch. This is the correctness
  step of B and it has no threads in it. Guards: unit tests for the pre-scan (snapshot at cut k equals the `S` a full
  replay has there, over recorded command lists: needs a list dump/load helper, to add) and for the layout stitch (a
  model test like `test_nvn_capture_order.cpp`); `@shot` pairs N=1 against N=2/3/8 and against random cut positions
  (`[nvn] replay_chunk_seed`, debug) on the four scripts above; rstats passes/frame rises by at most N-1; validation
  clean.
- B3. Caches made safe (pipelines, views, samplers, mirror-capture miss path, fb clone pool), still single-threaded.
  Guard: us/draw within +0.05; hash equal to B2.
- B4. Workers: `[nvn] replay_threads = 0 | 1 | 2 | auto` (0 = off, default). Guards: all of B2 with threads on;
  validation sync checks; a debug key that runs chunks in parallel **and** serially and compares the streams
  (`[nvn] replay_mt_check`, sampled every Mth frame); TSan is not available on this toolchain [guess: check], so the
  stream compare and the random-cut runs are the race detectors.
- B5. Parallelise more chunk kinds only where rstats shows serial chunks holding a large share of draws.

**Soak before any default flip** (A5, B4): the user plays two sessions with the key on (dev panel report on any
artefact); `[nvn] rt_check=1` for one of them; the intermittent-issue checks of 0011 (garbled pictures), 0022/0046
(flicker), 0026 (cutscene crash), 0027 (film pacing) each run once with the key on.

## Risks and how each is tested
| Risk | Stage | Test |
|---|---|---|
| A record copies a pointer argument shallowly (dangling data on the back end) | A | `rec_hash` hashes the bytes the back end sees against inline; validation layer; one encoder unit test per record type with poisoned source memory |
| A site uses the command buffer without `sync()` (two threads on one buffer / pool) | A | validation thread-safety checks; a debug assert in every direct `F->cb` accessor that the back end is idle |
| A handle is destroyed before the back end played its record | A | the lifetime audit of A2; validation (use of a destroyed object); the abort and device-lost paths run under a forced fault |
| Back-end thread starves guest threads on small CPUs; wake latency when it sleeps | A | pinned runs (`sched.host_cpus` + affinity) at 60 and 120; 1% low and builder ms beside replay ms; `auto` rule from them |
| Frame pacing changes (the submit moves to another thread; present ordering) | A3 | `film_0027.tt` + `film_slots.py`; frame-time 1% low in `perf_rotate`; low-latency markers (`extras::lowlat`) still in order |
| Wrong entry layout or lost CLEAR at a chunk cut (black or stale targets) | B2 | layout model unit test; random cut positions with shot pairs; validation (layout mismatch is reported) |
| `S` snapshot differs from the real state at a cut (a bind case the pre-scan misses, `CallCommands` nesting) | B2 | pre-scan unit test over recorded lists; `replay_mt_check` stream compare |
| Ordered effect inside a parallel chunk (upload after a GPU write, write-back, query, xfb, feedback clone) | B2-B4 | the serial-op classification is a table with a unit test; rstats counts fall-backs by reason; 0011 and 0016 scripts; `rt_check` |
| Data race in a cache or a forgotten global (90 function statics) | B3-B4 | B1's refactor makes them visible (nothing mutable left at file or function scope without a comment naming its owner); stream compare; random cuts; soak |
| Non-determinism (cuts or fall-backs depend on timing) | B | same frame, same `replay_threads` -> same `rec_hash`, checked in CI-style runs x3 |
| The work lands on the file that carries most rendering fixes; merges with parallel fix branches | A1, B1 | mechanical commits, each hash-equal; A1 and B1 are scheduled when no other replay branch is open |
| The gain is not usable (builder limits) | all | gates G0 and G1 |

## Out of scope
- Any code. The builder side (0050, main's job polling 0047 item 6). GPU time. Streaming replay (option 5).
- Upstreaming: the runtime is a fork; whether A is offered upstream is the user's call after A3.

## Diagnostics added
None on this branch. Proposed for the series (each under `kDebugKeys` unless promoted): `[nvn] rec_hash` (A0), rstats
additions `vk calls/frame`, `syncs/frame`, back-end ms (A2), `[nvn] replay_chunk_seed`, `[nvn] replay_mt_check` (B).
Settings: `[nvn] replay_backend` (A), `[nvn] replay_chunks`, `[nvn] replay_threads` (B), all into `config/keys.tsv`.

## Status / Resume here
2026-12-14: design written from 0047's measurements, the code at dev@8478a6c and the trace of run 134812 (segment
sizes). No game run was needed. Next: review by the user; then P2/P3 as issues (P1 = 0049 and P4 = 0050 are in
progress), gate G0, and only then the issue for A0.
Open questions for the user: (1) accept "A before B, B only past gate G1"? (2) is a 120 fps target on 6-core CPUs the
goal, or 60 fps on 4-core ones? The second gets nothing from this series (0047: no thread to spare) and would end it
at G0.
2026-12-14 (user): (1) yes, A before B; (2) 120 fps on 6-core CPUs.
2026-12-16: **gate G0 run: GO** (section "Gate G0 result": 7 runs, 6 configurations; render thread within 0.55 ms of the
builder or ahead of it on `fff000`, `ff000`, `55`, one `fff` window; driver 35-38 % of the replay = 1.3-2.1 ms). A0 brief
filed as `docs/issues/NEW-rec-hash.md` (to be numbered on dev). Next: A0 (xc1de-feature), then A1/A2; the builder items
(0054/0055, 0063, the 0049/0050 default flips) stay in parallel, since unpinned the builder still leads by 1.6-2.8 ms.
Open for the user (not blocking A0): whether the P keys (`push_uniforms`, `ubo_only_rebind`, `ww_hot_cold`,
`vamm_run_reserve`) become defaults before A2's measurements (A2/G1 must use the same key set as G0).

2026-12-16: **A0 done** (issue 0076, branch feature/rec-hash): `[nvn] rec_hash` works; result: stream hashes do not match across two runs of one build even on a paused scene (call counts differ by ~4 %), so A1/A2 guard with in-run equality (front end vs back end of one process) and `vk calls/frame` (stable to 0.1 % in a steady scene). On-cost 0.25 us/draw.

2026-12-16: **A1 implemented** (issue 0078, branch feature/rec-inline): `Rec` in `Frame` (`nvn_rec.{h,cpp}`), `[nvn] replay_backend = inline |
loopback` (debug key); the draw path (passes, dynamic state, binds, draws, clears, queries, labels, game barriers) records through it, every other
site through `Frame::cmd()` (sync first; the compiler enforces it: `Frame` has no `cb` field any more). Loopback + `rec_hash`: API hash == played
hash on every submission of perf_rotate and the 0073 cutscene, 0 unsynced direct calls. The list of direct sites left is in the issue (A2 counts them
per frame, A3 converts the hot ones: `tex_transition`/`move_layout`, mirror capture, `do_dispatch`, `flush_pending_reports`, copies).
Format note for A2: a record's id is its player function pointer (header = player + size in words); payloads hold absolute pointers into their own
chunk (chunks never move until played), which also holds for a single-producer / single-consumer queue of such chunks.

2026-12-16: **A2 implemented** (issue 0081, branch feature/rec-thread): `[nvn] replay_backend = thread` (debug key): back-end thread `nvn-vk`
plays the records from an SPSC chunk queue (publish at pass ends and every `[nvn] rec_publish` = 32 records; `sync()` waits); prologue has its own
pool; abort / device-lost / `flush_deferred_destroys` sync first (lifetime audit in the issue). Guards: rec_hash front == played on all five
scripts (0 mismatches, 0 unsynced), no new VUID, device-lost report names a pass. `move_layout` now records through Rec (138 -> 23.5 syncs/frame;
the rest is listed per site on the `backend thread` rstats line). **Measured (perf_rotate, A B A B, same DLL): -0.08 us/draw = -0.15 ms front
unpinned**, back end busy 2.2 ms; far below the -1.0 ms expected. **On one CCD it is met: `fff000` -1.13 ms front (2.755 -> 2.137 us/draw,
back end 1.5 ms), `ff000` -1.14 ms** (final DLL, 23.5 syncs). Working hypothesis: encoding ~16k records costs about what the driver calls did, mostly cache-line
transfers between the CCDs (nvn-vk is placed by Windows): issue 0082 places nvn-vk in the render thread's L3 domain and re-measures. Decide A3
after 0082.
