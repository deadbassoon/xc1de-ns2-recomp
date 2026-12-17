# Upstream scan, 2026-12-17 (read-only)

Scope: issues (open and closed), commits and PRs in the related repos, mostly since 2026-11-01. Checked against our main
checkout (`dev` line, branch feature/vertex-form-b) with `rg`. Our files are named by path:line. RT = `third_party/fefw-recomp/runtime`.
User logs checked read-only: `F:\Games\XB\work\logs\play-1797524279/1797523829/1797487379/1797484167/1797483951/1797483826.log`
and `play-1797403508.log` (the 0073 session).

Short answer: none of the related repos has a fix for XC1 DE vertex explosions. Upstream #13 (ours) has no comments and no
fix. The closest prior art is XC2's morph-VB vs CPU-UBO shared-page bug (xc2 PR #72/#84), which we already have, plus one
XC3 note about how `present_ahead` breaks things (oakosb 537679e). Our counters show that this XC3 failure path is not
active for us. Ranked entries follow.

---

## A. Vertex explosions, stretched/black triangles, flicker (priority 1)

### A1. XC3: present_ahead + a mirror escape = the guest overwrites what the GPU reads (black flashes, camera jumps in cutscenes)
- Repo/link: oakosb/xc3-ns2-recomp `537679e` (2026-12-10), https://github.com/oakosb/xc3-ns2-recomp/commit/537679e
- What: `present_ahead` was pinned to 0 on XC3 because a 100 MiB dynamic SSBO range went over mirror_capture's chunk cap.
  The read then fell back to live guest memory ("escape"), and the guest CPU wrote frame N+1's data while nvn-render was
  still replaying frame N. Symptoms: "black flashes, tearing and camera jumps in cutscenes". The fix was to give the copies
  enough budget so the range fits. They re-enabled `present_ahead = auto`, which yields 1 only when mirror_capture is on.
- Relates to: 0073 form B, 0089.
- Do we have it: **partly / not applicable as-is.** We count escapes (`LIVE reads (escapes): no pool, >64 MiB, no mirror,
  no chunk, untracked, no frame, no upload`, RT/src/gfx/nvn/nvn_gpu_pool.cpp:1496-1502). In all 4 latest user play logs
  every escape counter is 0 in every 10 s line (20-43 lines per log). So this exact mechanism, a live read through a
  counted escape, is not happening for us. That supports 0073's reading that form B's stale bytes come from inside the copy
  (openings (1) and (2) in 0073 Root cause B), not from live reads.
- Confidence that it is relevant: medium for the class of bug (present_ahead plus stale data in cutscenes). Low that it is
  our cause, because our escapes are 0. Not checked: whether any read path does not go through `mirror_capture_bind`
  and so is not counted.

### A2. XC2: GPU-morphed face VBs share a 4 KiB page with CPU-written UBOs, so capture copies stale rest-pose bytes over GPU output
- Repo/links: weile10000/xc2-ns2-recomp PR #72 (closed, UrsineBear, analysis) and PR #84 (merged). Commits `fe3181c`,
  `ded374b`, `84066d6`, `41eb6f7` (VB-boundary write-back) and `f62cddc` (instanced VBs and CPU-written interiors
  excluded), 2026-11-26. https://github.com/weile10000/xc2-ns2-recomp/pull/72, .../pull/84
- What: with `mirror_capture` on and `mirror_gfx_storage_writeback = 0`, a graphics-stage SSBO (morph output, used as a
  VB) lives only in the device copy. A CPU write to a neighbouring UBO on the same 4 KiB page dirties the whole page, and
  the capture copies the stale host page (rest pose) over the GPU-written vertices. The game morphs at 30 Hz at 60 fps, and
  on non-morph frames it only copies cur->prev, so the stale tail persists ("eyebrows split into an animated layer and a
  frozen rest pose"). It is random per launch because allocator placement varies.
  - #84 explains why a memcmp/shadow skip cannot work: the CPU can legitimately re-write the same value to reset a
    GPU-mutated buffer (the Torna movie gate).
  - f62cddc explains why instanced CPU+GPU particle buffers must be excluded: their boundary write-back "reintroduc[es]
    present_ahead = 1 particle flicker".
- Relates to: 0073 form B, opening (1) ("a capture of a page the CPU wrote also copies the pool's stale bytes over
  GPU-written vertices"). Also 0089.
- Do we have it: **yes** (inherited). `mirror_gfx_subpage` (RT/src/gfx/nvn/nvn_gpu_pool.cpp:1639), `kReadVertexInst`
  (RT/src/gfx/nvn/nvn_replay.cpp:5719), `cpu_wr_at` (nvn_gpu_pool.cpp:2089). 0073 already names the gaps that remain: only
  head/tail sub-pages of ranges already seen as a VB in the same submission, and nothing for a new mesh's first frames.
  xc2 has made no later change to this code (`git log -G 'cap_note_gfx_vb_subpage|vb_by_mb|cpu_wr_at|g_sub_gfx_partials'`:
  only c609c6d, a perf change, and c798fae, the escape fix, both in our base).
- Useful for us: PR #72's method. An F9 trace found the VB range and the UBOs on the same page with addresses and
  shader hashes, which is the evidence 0073's proposed `trace_vb_clobber` probe would give.
- Confidence: high that it is the same class as form B opening (1). Nothing new to port.

### A3. Write-back clobbers what the CPU already wrote for the next frame when present_ahead is on (XC3 findings)
- Repo/link: oakosb/xc3-ns2-recomp `6f12d82` (FINDINGS.md "Smoke/particle flicker", 2026-12-12) and
  `docs/renderer-audit-2026-12-12.md` §3.1. Related commits: `2850858` (2026-12-13) and `638c5b0` (2026-12-15).
- What: on XC3, `mirror_gfx_storage_writeback = 1` "fixes the smoke but makes other effects flicker (write-back clobbers
  pages the CPU updated for the next frame); with `present_ahead = 0` the extra flicker goes". It is the reverse direction
  of A2: GPU results copied back to host at the end of the submission overwrite bytes the game wrote ahead.
  - oakosb first made XFB obey the writeback switch (`2850858`), then reverted that to always write=true (`638c5b0`, "so
    neighbouring CPU writes on shared 4 KiB pages do not overwrite live GPU particles with stale host seed data").
  - The audit adds a caution: `mirror_capture = 0` also forces `present_ahead = 0`, so an A/B that flips only
    mirror_capture changes two variables.
- Relates to: 0073 form B (present_ahead-only).
- Do we have it: XFB write=true **yes** (RT/src/gfx/nvn/nvn_replay.cpp:5615, :8275). XC1DE hardly uses XFB: the latest user
  log has 2 XFB draws on one 256 B buffer, so XFB itself is not our path. The general point stands for our
  `cap_note_gfx_vb_subpage` boundary write-backs: they write host bytes back at submission end while the game may be a frame
  ahead.
- Confidence: medium as a mechanism to rule in or out in form B (write-back vs CPU-ahead write ordering). The audit's
  advice is to change one variable per run.

### A4. Zero-size binds and 0-index draws resolve to "the rest of the pool"
- Repo/links: weile10000/xc2-ns2-recomp `c15c1a8` (2026-12-11, Revelans) and `5eaf2f6` (2026-12-12), part of PR #221.
  Cybermoon14/xc3-ns2-recomp `a30afe6` clamps size-0 uniform binds to 64 KiB independently.
- What: a size-0 vertex/storage bind, or a size-0 uniform bind (bound as 64 KiB), passed size 0 to `resolve_read`, which
  means "to the end of the pool". It caused a >64 MiB mirror escape every frame on mods with empty sub-meshes (~600 per 10 s
  went to 0). The fix: size-0 VB/SSBO keep the dummy buffer, UBO resolves 64 KiB, a 0-index draw reads nothing, and
  `index_range_bytes()` gets a test.
- Relates to: 0073 (escape/live-read class), 0049/0063 (replay cost).
- Do we have it: **no.** RT/src/gfx/nvn/nvn_replay.cpp:3350 (`resolve_read(bind.addr, bind.size, kReadUniform)`), :5719
  (VB, `vb.addr ? ... : dummy`, no size check), :6513 (index range not guarded for count 0). `plan_bind` turns size 0 into
  the available rest (RT/src/gfx/nvn/nvn_bind_plan.h:61-80).
- Effect for us: user logs show `>64 MiB` escapes = 0, so XC1DE does not produce the escape case. A size-0 bind below the
  cap would still copy and track up to the rest of the pool (first-use copies, out_draw_read). This is cheap to port.
- Confidence: low for explosions, low-medium for perf/robustness.

### A5. The same game on a different renderer: XC1 DE vertex explosions after map changes, death reloads, Nopon Grand Prix
- Repo/link: Duck912/xcde-ns2-recomp issue #4 (open, 2026-11-29), https://github.com/Duck912/xcde-ns2-recomp/issues/4
- What: XC:DE NS2 on NVN-HLE (a different NVN backend, not our runtime). "Vertex explosions or weird graphical glitch happens
  almost every time you change map". A second reporter sees them on death, sometimes on area transitions (Colony 9 to
  Tephra Cave, Nopon Sage teleport) and on every Nopon Grand Prix race. Quitting the Grand Prix clears it; other cases need a
  full restart. Issue #1 there: texture corruption after load/death until restart. No fix and no maintainer analysis.
- Relates to: 0073, 0089 (repro ideas).
- Do we have it: n/a (no fix exists).
- Confidence: medium that it is useful as a repro source: transitions and reloads as triggers, a second backend showing the
  same game behaviour. Not evidence of a cause.

### A6. Translator: mutable loads folded across stores in a morph VS (xc2 #15), plus two more NS1-project translator fixes
- Repo/links: xc2 issue #15, commit `01df5fd` (2026-11-24). oakosb audit §1 and `bab9a7a` (2026-12-13), which ports the
  Switch 1 xc3-recomp translator patches 0002 and 0006.
- What:
  - 01df5fd: Ryujinx's AstOptimizer propagated a single-use SSBO load past a store, so a morph VS read a clobbered
    previous position (face flicker in close-ups).
  - 0002: `Optimizer.RemoveNode` must not strip the sources of a side-effecting call/atomic whose result is unused.
  - 0006: initialise every written output attribute to (0,0,0,1) in standalone translation.
- Relates to: 0073 (black/stretched character geometry). Translator class of bug.
- Do we have it:
  - 01df5fd: **yes** (`CanPropagate` in RT/../tools/shaders/harness/translator/spirv-call-args.patch:24-89;
    MODIFICATIONS.md:251). Our harness files are otherwise identical to xc2 HEAD (only comment text differs).
  - 0006: **yes, equivalent at runtime** (`spirv_init_outputs`, RT/src/gfx/nvn/nvn_pipeline.cpp:343-408, `[nvn] init_outputs`
    default on).
  - 0002: **no** (`translator/ampere-no-bindless-to-array.patch` has no HasSideEffects guard in RemoveNode).
- Confidence: low-medium for 0002 (it only matters for atomics/calls with unused results). Porting it means re-translating
  shaders, and the shader cache is append-only (INVARIANTS).
- Result 0002 (issue 0101, 2026-12-17): not hit by XC1DE. A full-cache SPIR-V scan (11,828 shaders) finds no atomic/call
  operand left without a definition; wontfix.

### A7. Mirror lifetime and stale capture state (Cybermoon14)
- Repo/link: Cybermoon14/xc3-ns2-recomp `85f6c55` (2026-12-12, applied as a patch script `tools/patch_p3_performance.py`)
- What:
  - Capture `lost` pages are kept as {Mirror*, cap_id at capture time, page}.
  - `mirror_destroy` erases `g_cap_wr`/`g_cap_wb` entries for that mirror ("A stale exclusion must not apply to a new
    mirror at the same address").
  - Deferred destroys keep the reserved-serial watermark and never run inside `record()`.
- Relates to: 0073 form B, opening (2) (scene-change bursts of new small pools).
- Do we have it: **partly.**
  - Reserved watermark: yes (RT/src/gfx/nvn/nvn_gpu.cpp:745-747).
  - Lost pages: our check is `mirror_alive(l.first, l.first->cap_id)` (RT/src/gfx/nvn/nvn_gpu_pool.cpp:2094), which reads
    the id through the pointer it is validating. A reused address passes, and a freed one is read. `CapRun` already stores
    `id`; `lost` does not (nvn_gpu_pool.cpp:1960-1966).
  - `mirror_destroy` (nvn_gpu_pool.cpp:2645-2674) does not purge `g_cap_wr`/`g_cap_wb`. Since destroys are deferred past
    the reserved serial and `capord::excluded` keeps only `serial > done` (RT/src/gfx/nvn/nvn_capture_order.h:37-41), I do
    not see a live path to a wrong exclusion. Treat this as hardening.
- Confidence: low.

### A8. Conditional rendering treats an unknown report as "render"; the console treats it as 0
- Repo/link: oakosb `docs/renderer-audit-2026-12-12.md` §3.2-3.3 (XC3).
- What: `conditional_render_enabled` returns true when a counter word is unknown. On the console, a report from an unfinished
  submission counts as 0. XC3 gates clears and draws with it, which gives drawn/not-drawn flicker on alternate frames. §3.3:
  samples-passed is written CPU-side as a placeholder, so consumers in the same submission read a stale count (the NS1
  project's `61e8e00` writes it on the GPU).
- Relates to: 0073's "random black texture flickers" (only if XC1DE uses conditional render), 0022.
- Do we have it: same code as theirs (RT/src/gfx/nvn/nvn_replay.cpp:7247-7253, returns true on unknown). Whether XC1DE uses
  `SetRenderEnable`/conditional render is not known. There is no log line for it in the user's latest log.
- Confidence: low (an XC3 finding, unverified for XC1DE).

---

## B. Performance at 120 fps (priority 2)

### B1. Up to 4 texture/sampler pool snapshots instead of one
- Repo/link: MorpheusCode117/xc3-ns2-recomp `dd560e1` (2026-12-11), taken from oakosb `8d09d1d`.
- What: XC3 switches texture pool about twice a frame, and the single `TpoolSnap`/`SpoolSnap` slot recopied about 21,500
  entries each time. With 4 LRU slots: full resyncs 14,893 -> 2, pool sync 14.2% -> 0.3% of the render thread, replay
  14.75 -> 13.85 ms per frame.
- Relates to: 0049, 0047, 0051.
- Do we have it: **no** (single slot, RT/src/gfx/nvn/nvn_replay.cpp:1786-1800). Whether XC1DE alternates pools is unknown;
  counting `TpoolSnap::sync` full resyncs per frame would tell.
- Confidence: medium.

### B2. Keep mirror-chunk and VMA allocations out of the frame
- Repo/link: MorpheusCode117/xc3-ns2-recomp `f6c26fd` (PR #22, 2026-12-11)
- What:
  - `[gfx] vma_block_mb` 64 (from 256).
  - Pool-copy chunks become dedicated allocations.
  - `[nvn] mirror_reserve` = 2 pre-made chunks on a background thread.
  - Cutscene worst frame 121-216 ms -> 29-36 ms. The stack ended in `mirror_chunk -> vmaCreateBuffer -> vkAllocateMemory`
    (the frame shows as `pool_mirror_chunks_mb +44`).
  - Also: the stream-out pipeline key drops the fragment shader.
- Relates to: 0038 (Tephra stalls), cutscene hitches, 0055.
- Do we have it: **partly.** We have adaptive VMA block size (RT/src/gfx/vk_device.cpp:1049). We have no `mirror_reserve`
  and no dedicated mirror chunks. The XFB key change has little value for XC1DE (2 XFB draws per log).
- Confidence: medium (check our hitch log for frames with mirror chunk growth).

### B3. mirror_valid_s and write-watch gap tuning (Cybermoon14)
- Repo/link: Cybermoon14/xc3-ns2-recomp `a30afe6`, `c972e69` (2026-12-10)
- What: `mirror_valid_s = 20` caused 3-78 MiB of first-use re-copies per 10 s, so they raised it to 120.
  `ww_gap_words = 256` (64 MiB gaps) made NtGetWriteWatch scan uncommitted holes 2.8x slower, so they lowered it to 4
  (1 MiB).
- Relates to: 0050, 0054.
- Do we have it: `mirror_valid_s` default 60 (RT/src/gfx/nvn/nvn_gpu_pool.cpp:1207-1217). Our span coalescing already uses
  gaps <= 1 word / 256 KiB (RT/src/mem/write_watch.cpp:533-540). A check against the user's `first-use copies` per 10 s
  would show whether 60 s churns.
- Confidence: low-medium.

### B4. Unmerged upstream xc1de commits (`git log main..origin/main`)
- `d566fdf` (eyeshield117, 2026-12-15): ships `config/pipeline_keys.seed` so a new install prewarms the opening and first
  areas. Not in dev. Helps only cold installs. Low.
- `56773aa` (ours, PR #16: locked rung inside 16:9) and `5b7e938` (PR #17: prompt style for a Bluetooth Switch pad): not
  in dev. Neither is gfx-relevant to 0073.
- Also in xc3 (MorpheusCode117) and not in ours: `3363b3e` `[nvn] pipe_skip`, `dd2b43b` `[nvn] live_translate` (missing
  shaders translated during play; upstream xc1de #5 "Reyn has no face" is that class), `5da8a2a` (small effect textures
  stay 1x when the scene is scaled).

---

## C. Shadows (priority 3)

### C1. XC2 live CSM resolution, split distance, per-cascade bias, character shadow RT resize
- Repo/link: weile10000/xc2-ns2-recomp `92f85e0` (2026-12-02), `45acee2` (2026-12-06, tighter character shadow frustum),
  `1821420` (CSM to D32).
- What: inline hooks on XC2's `DrPixlShadowCacheMan::update` (cascade res/splits/bias) and `DrPixlShadowObjDir::update`
  (character shadow RT live resize, DIRSHW_FARMAX). In replay, it adds slope/constant depth bias scaled by
  `1024 / extent` for square D16 depth-only passes when CSM is scaled.
- Relates to: 0046, 0061, 0087.
- Do we have it: **no** (different approach: our shadow_scale texture scaling; no resolution-adapted depth bias in
  nvn_replay.cpp). The addresses are XC2's, so only the design carries over: scale the bias with the map size when the
  maps are enlarged.
- Confidence: medium as a reference for 0087 (aliasing and vanishing shadows).

### C2. NVIDIA depth-bias representation (xc2 #44 comment)
- What: `vkCmdSetDepthBias` without `VK_EXT_depth_bias_control` is scaled differently on NVIDIA, which gives shadow acne.
- Do we have it: **yes** (RT/src/gfx/vk_device.cpp:920 `depth_bias_control_force_unorm`, `vkCmdSetDepthBias2EXT` path in
  nvn_rec.cpp:565).

---

## D. Other rendering/crash items that may apply to XC1 DE

- xc2 #206: garbled pre-rendered films on NVIDIA with `hwdec_backend = vulkan`. These are corrupt frames, not a crash, so
  the hwdec guard does not catch them. Workaround: `[media] hwdec_backend = cuda`. Ours leads with Vulkan Video on NVIDIA
  (RT/src/media/video_ffmpeg.cpp:40-60). Relevant to film issues (0027), not to real-time cutscenes. Medium for films.
- xc2 #54/#64: NVIDIA stencil-plane sampler retype (black stripes/shadows). We have it (`tools/shader/patch_ds_samplers.py`,
  used by tools/run/fill-cache.ps1 and setup).
- fefw #177: an ASTC texture with a BC5 cache entry is cleared to zero when rewritten with content that has no entry. Same
  code in ours (RT/src/gfx/nvn/nvn_texdata.cpp:628, nvn_gpu_texture.cpp:2241-2246). **Ruled out for current reports:** 0
  `the image is cleared` and 0 `cache entry is gone` in the 6 latest user logs and in play-1797403508.log.
- fefw `fbeaf2d`: pool descriptor sets overwritten across split submissions. Not applicable: our `pool_set` never reuses a
  copy bound in the current serial (RT/src/gfx/nvn/nvn_pipeline.cpp:1983-2000).
- oakosb `a0d9bef`: capture_poll dropped >16 MiB write bursts. This is Linux uffd only. Our Win32 `cp_query` loops on a
  full buffer (RT/src/mem/write_watch.cpp:948-971). Not applicable.
- xc2 `a758fae`/`c67bda1`: NVIDIA present ordering (frames_in_flight 1, then 2 with a present timeline). We keep 1 on NVIDIA
  (log: "frames in flight: 1 (NVIDIA default: 1 ...)"). No action.

---

## Checked, nothing relevant found (do not redo)

- MorpheusCode117/xc1de-ns2-recomp: issues #1-#20, all comments. #13 (vertex explosions) has 0 comments and no linked
  commit. #1/#15 DLSS input size, #5 missing shaders, #6 replay CPU cost, #2 save-load visuals with no analysis. PRs #16-#19.
- weile10000/xc2-ns2-recomp: all 198 issues by title. Read: #10, #15, #44, #54, #62, #64, #89, #113 (XC2-specific
  exposure ring, `615cd98`), #115 (indoor stencil/light mask, not geometry), #125, #129, #158, #206, #237 (open, no
  analysis). Commits since 2026-10-15 grepped for mirror/snapshot/pool/uniform/vertex/stale/fence/sync/ahead/skin/morph/
  flicker/write-watch/race. After v0.3.6 (`8f73e60`, our base) the only runtime nvn changes are A4, trace/snapshot export
  (`68b0e53`, `7581f1c`, `7962648`), `62104d5` (log gate), `314b4dd` (nav overlay VP) and PBR/extras work. Merged PRs
  #65-#233 scanned by title, #72/#84/#221 read.
- MorpheusCode117/xc3-ns2-recomp: 41 issues by title. #44, #49, #50, #51, #62 read: shader/pipeline or AMD-specific,
  no mirror analysis. All 21 runtime commits listed.
- metrist38/fefw-recomp: 99 issues by title, commits since 2026-11-15 grepped. Its runtime took a different route (compute
  shadows / pool_mirror, no mirror_capture). Read: `fbeaf2d`, `3a196f7`, `9b5b980`, `8e9de59`, `5cb7b55`, `dc6aab6`,
  `51a7c9e`, `9e0951e`, `21d14c6`, #149, #150, #177.
- drakolordx7/nxrecomp: last commit 2026-11-16 (frozen, history rewritten), 1 issue. Commits since 2026-10-15 grepped for
  barrier/atomic/exclusive/ordering/float. Only `a943a8d` (HID seqlock) and `a5fcc08` (WaitForAddress atomic), both
  unrelated.
- oakosb/xc3-ns2-recomp: 5 issues (install/launch), commits since 2026-12-10. Docs read: FINDINGS.md (smoke section),
  renderer-audit-2026-12-12.md (§0, §1, §3, §6). `docs/upstream-port-audit-2026-12-16.md` was downloaded but only skimmed:
  a triage of fefw commits, mostly texture/audio/clock.
- Cybermoon14/xc3-ns2-recomp: 20 issues by title, commits since 2026-11-01. Read: `85f6c55`, `d69fb6a`, `eb77365`,
  `d416a99`, `35fee68`, `a30afe6`, `c972e69`. Their runtime changes are patch scripts over a vendored runtime.
- Duck912/xcde-ns2-recomp: 5 issues (#4 = A5), commits to 2026-11-29. A different renderer (NVN-HLE).
