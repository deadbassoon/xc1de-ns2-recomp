---
id: 0038
title: Tephra Cave: 50-75 ms frame stalls several times per 10 s (1% low 24-35 fps)
type: bug
status: reopened
severity: S2
area: fps
found_in: dev@ec43153
branch: feature/tephra-stalls
plan:
reports: []
soak: 2 sessions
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
User, 2026-12-13, dev @ ec43153, grass_distance 4: Tephra Cave (ma0201) felt like dips to ~100 fps. The session log shows
more: from ~280 s after entering the cave, almost every 10 s hitch window has 1% low 24-35 fps and a worst frame of 42-76 ms
(mean 107-112 fps), i.e. a few long frames every window, not a lower steady rate. Colony 9 in the same session: 1% low 91-111.

## Repro
1. (Original report) Load into Tephra Cave (warp), grass x4, stand / walk for a few minutes; watch the hitch lines.
2. (Actual repro, investigator) Any scene, even the title screen: have an OBS Window Capture (method WGC) of the game window
   running (GSM starts one). `agent-run.ps1 -Seconds 110` reproduces it while GSM/OBS is up: ~200-300 frames over 2x the
   median in the 15-105 s windows, 1% low ~25-37, worst 65-100 ms.

## Expected / Actual
- Expected: 1% low ~100 at 120 fps with a capture running (the capture costs some GPU, not 70 ms stalls).
- Actual: 55-75 ms stalls several times a second; the game's queue waits on the presentation engine.

## Evidence
- Log: F:\Games\XB\work\logs\play-1797231683.log. Area loads: ma0000 12 s, ma0101 33 s, ma0201 265 s.
- Per-frame breakdown in slow windows (451, 471, 582, 823 s): replay 0.6-1.3, present 7.8-8.6, gpuWait 0, upload 0, pipe 0,
  guestSvc 1.5-1.8, guestWait 1.4-1.7 ms. In Colony 9 guestSvc is ~0.3-0.5. No shader/pipe activity in the stalls.
- nvn.pool "pool sweep" lines do not line up with the slow windows (windows at 500, 560, 620 s had 0 sweeps).
- grass x4 raises 5 grid radii, 12 fade distances and the material fade ends in ma0201: whether grass is involved is unknown.
- Investigator, 2026-12-14 (session log play-1797231683.log re-read):
  - [measured] Every long frame in the cave is a GPU wait, not CPU work: e.g. t=2267.0 s, 76.8 ms: render thread present 69.1
    = acquire 68.8 ms; game: "GPU sync waits (all threads) 69.9"; "nothing tracked (compiles, uploads, write faults) changed".
    All ~25 hitch lines checked between 2265 and 2537 s look the same (acquire 36-70 ms, sync waits ~= acquire). acquire =
    `Renderer::begin_frame` waiting for the swapchain slot's last frame (nvn_present.cpp:169, `[nvn] acquire_wait` on), and
    the sync-wait gauge is `wait_serial` -> vkWaitSemaphores on the submission timeline (nvn_gpu.cpp:1310). So the GPU
    itself takes 40-70 ms more on single frames.
  - [measured] VRAM is not short: nvn.pool vram 6.8 / 24.3 GiB through the session.
  - [measured] Stalls start with the cave (window 271 s: 5 over 2x median) and persist to the end (~2537 s): 1% low swings
    between ~24 and ~90 per window; Colony 9 windows before 260 s: 0-2 over.
  - [read in code] The user's ini (F:\Games\XB\nxrt.ini) also has `[gfx] shadow_scale = 4` and `[xc1de] draw_distance = 4`
    besides grass_distance 4: three GPU-load multipliers, all suspects.
  - Fixture: F:\Games\XB\work\fixtures\tephra-0038 (copy of F:\Games\XB\save at 23:43; the newest slot bfsgame00 is in
    Tephra Cave by its thumbnail).
  - [measured] The stalls are not tied to the cave or to grass. Title-phase windows (15-100 s of a run, before any area is
    loaded) of every agent run tonight: 20:03-22:20 (incl. dev/runs/20261213-222009, the same ec43153 DLL as the install)
    0-25 frames over 2x median per 80 s, 1% low ~80-110; from 23:51 on (grass-x8/runs/20261213-235115 x4, -235417 x8,
    tephra-stalls/runs/20261213-235808 ec43153) 238-266 over, 1% low ~25, worst 70-100 ms, same signature (present
    "end/queue present" 67-95 ms or acquire 50-60 ms, nothing tracked changed). Issue 0039's Colony 9 runs (grass-x8, x4
    and x8) show it everywhere; 0037's runs of the same script before 22:20 (grass-ring/runs/20261213-220719 x1,
    -221019 x4) do not: x1 1% low 64-110 / 0-3 over, x4 69-112 / 0-3 over: grass x4 is not the cause.
  - [measured] Onset: GameSentenceMiner started at 23:06:11 and its own OBS (obs64, started 23:06:15) switched at
    23:06:21 to scene "Xenoblade Chronicles: Definitive Edition (Switch 2 Edition)", a Window Capture source of the game
    window (method WGC, class SDL_app) at base 3840x2160, 30 fps, with a Replay Buffer encoding all session (OBS log
    %APPDATA%\GameSentenceMiner\obs-studio\config\obs-studio\logs\2026-12-13 23-06-16.txt). The user's session started
    23:01:23 (play-1797231683), so 23:06:21 = t 298 s; its stall-free Colony 9 windows end at 301 s and stalls build
    from 311 s on. OBS re-attaches to every new game window with that title, agent runs included (23:58:14, 3 s after
    this investigation's run started; "window disappeared" when a run ends).
  - [measured] Run tephra-stalls/runs/20261213-235808 (dev @ ec43153 = the install's DLL, reference ini; settings off their
    defaults: `xc1de.fps 120 (-Set)`, `xc1de.grass_distance 4 (-Set)`, `xc1de.transparency_res full (-Set)`,
    `gfx.shadow_scale 4 (-Set)`, `prof.trace tephra.ftrace (-Set)`, `prof.gpu_passes 1 (-Set)`, `debug.enabled 1
    (-DebugMode)`; OBS capture attached). It loaded Colony 9 (ma0101), not the cave: the fixture copy had lost the save
    files' mtimes (fixed since with touch -r). Frame trace (`[prof] trace` + `gpu_passes`), title phase 20-100 s, 17 frames
    > 40 ms against normal frames (< 10 ms), mean ms per frame stall / normal: present 41.1 / 6.2, of it present.end 32.7 /
    1.6 (= `Renderer::end_frame`: vkQueueSubmit2 + vkQueuePresentKHR, vk_renderer.cpp:953/979) and present.acquire
    8.1 / 0.1; the GPU's own work is unchanged: gpu.exec 5.9 / 4.9, every gp: pass within 0.6 ms of normal. So the GPU
    does not do more work: the present call blocks (and when it does not, the next acquire waits on the fence instead),
    i.e. the compositor takes our presented images late while the window is captured.
  - [read in code] Swapchain in every run: 1920x1080, 3 images, B8G8R8A8_UNORM sRGB-nonlinear, FIFO, full-screen
    exclusive disallowed (`[gfx] disallow_fse` defaults true on NVIDIA, vk_renderer.cpp:525-534), images = minImageCount
    + 1 (vk_renderer.cpp:504).
  - [measured] Present-path A/B under the live OBS capture, title phase 15-105 s, dev @ ec43153, reference ini, settings
    off their defaults `xc1de.fps 120 (-Set)`, `xc1de.grass_distance 1 (-Set)` + the variant (-Set), one run each
    (tephra-stalls/runs/20261214-0005..0014): frames over 2x median / mean 1% low / worst:
    mailbox (4 images) 308 / 30 / 72 ms; immediate 240 / 37 / 68; swapchain_images=5 (fifo) 244 / 26 / 99;
    disallow_fse=1 (= the NVIDIA default) 214 / 26 / 75; fifo 212 / 31 / 99. Clean pre-OBS run of the same DLL
    (dev/runs/20261213-222009): 3 over, 1% low 107. No swapchain setting helps. With immediate / mailbox the stall moves
    entirely into acquire (the slot fence, vk_renderer.cpp:735) with equal "GPU sync waits (all threads)": the game's
    GPU work completes ~55-65 ms late although its own execution time is normal (trace above).

- User test 2026-12-14 (NVIDIA App, Program Settings, xc1de_boot.exe: "Vulkan/OpenGL present method" = "Prefer layered on
  DXGI Swapchain"; OBS source left as it was, assumed attached as usual): the user saw no dips. [measured] session log
  `F:\Games\XB\work\logs\play-1797269070.log` (dev@55194a0, 120 fps, ~18 min, ma0000 then ma0201 from 36 s): 109 ten-second
  windows, 265 frames over 2x the median in all (before: 212-308 per ~90 s); 1% low under 50 fps only in the start-up window
  (shader compiles), otherwise 52.8-107 (54 windows under 80, worst 18-23 ms, mostly 1-9 frames over); steady windows 116 fps,
  1% low ~105. Left over: 9 frames of 75-84 ms present back pressure in 18 min (e.g. t=1088 s, "nothing tracked changed"),
  the same signature as the stalls but rare.

## Root cause
Not the cave and not grass: an external window capture. [measured] The stalls start when GameSentenceMiner's OBS begins a
Windows.Graphics.Capture (WGC) Window Capture of the game window (23:06:21, base 3840x2160 at 30 fps, replay buffer on) and
appear in every run while it is attached, already on the title screen; same DLL before it: none. They are present /
presentation-engine waits, not GPU work of ours (gpu.exec and every pass unchanged in stall frames).

Mechanism, narrowed [read in code + measured]: the runtime has one VkQueue (vk_device.cpp:1021) for the NVN submissions
(nvn_gpu.cpp:404, :1027, :1073) and the present pass (vk_renderer.cpp:954); the present pass waits on the swapchain
image's acquire semaphore (vk_renderer.cpp:864), which the presentation engine (DWM) signals when it lets go of the image.
While the capture holds DWM up, that wait blocks the queue, so every later game submission waits behind it (game threads in
`wait_serial`, nvn_gpu.cpp:1310) and the render thread blocks in vkQueuePresentKHR (fifo) or on the slot fence
(begin_frame, vk_renderer.cpp:735; immediate/mailbox). More images (5) or another present mode do not help [measured], so
the presentation engine holds back all images for ~55-75 ms at a time, not one image. [guess] The ~66 ms size is two OBS
frames at 30 fps; why DWM waits that long (NVIDIA's native Vulkan windowed present vs a DXGI flip-model swapchain, WGC
copy sync) is outside the runtime's view.

Update 2026-12-14 (xc1de-feature, runtime fix tried and measured) [measured]: the single-queue mechanism above is **refuted**.
With `[gfx] present_decouple = 1` no queue of ours waits for the presentation engine at all (the present thread acquires with
a fence and waits for it on the CPU; frames are drawn into staging images on queue 0 and copied/presented on queue 1), yet
the stalls are unchanged: the render thread still waits 45-57 ms on the slot fence of its own queue-0 submission
(`acquire` in the hitch lines = the begin_frame fence wait, vk_renderer.cpp), game threads in GPU sync waits for the same
time, and present.end is 0.1 ms. So while the WGC capture runs, the GPU finishes our queue-0 work ~55 ms late although
nothing on the queue waits for the compositor and the work itself is of normal size (investigator's trace: gpu.exec
unchanged). The same holds with it off in tonight's run: the stall shows as the slot fence (acquire 53.5 ms), present.end
~1 ms. [guess] Our GPU context is not scheduled for ~2 OBS frames at a time (OS GPU scheduler with DWM / OBS GPU work at
higher priority, or the driver's windowed-present path serialising the whole device). The runtime's present path cannot fix
it; the next levers are outside the queue design (the user's part of the Fix, NVIDIA present method, HAGS).

## Fix
Two parts; the user's part needs no build.
1. User (needs-info, see Verify steps): in GSM's OBS scene "Xenoblade Chronicles: Definitive Edition (Switch 2 Edition)"
   replace the Window Capture (WGC) source with a Game Capture source (OBS's Vulkan hook copies the image inside our own
   queue, no DWM wait), or try NVIDIA Control Panel > Manage 3D settings > Program settings (xc1de_boot.exe) > "Vulkan/OpenGL
   present method" = "Prefer layered on DXGI Swapchain" [guess: flip-model presentation, which WGC captures without holding
   the window up]. Report the hitch lines with each.
2. Runtime (xc1de-feature, first a debug key as the probe, `[gfx] present_decouple` in kDebugKeys): keep the presentation
   engine from blocking the game's queue. (a) Submit the present pass and vkQueuePresentKHR on a second queue of the same
   family (vk_device.cpp:995 queueCount + 1, :1021; vk_renderer.cpp:954, :979): the cross-queue order is already carried by
   the timeline wait `prefix->wait` (vk_renderer.cpp:870). (b) In Renderer::begin_frame (vk_renderer.cpp:731-741) do not
   block on a slot whose present is still held: `vkGetFenceStatus` first and, when not ready, skip presenting this frame
   (count it, `presents_skipped` in the hitch line) so the game keeps its rate and the newest frame goes out when DWM lets
   go. (a) alone moves the wait to the render thread; it needs (b). [guess] This fixes the game-side stall (simulation,
   1% low, audio pacing); if DWM itself freezes the screen for those 60 ms, what is on screen still pauses, so measure both.
   Risks: queue-family ownership of the window texture (same family, so none), FG / Streamline queues (vk_device.cpp:990).

## Regression check
Runtime part (`[gfx] present_decouple`), off vs on under the live GSM/OBS WGC capture, one run each, this branch's DLL,
`tests/tt/perf_rotate.tt -Seconds 200`, fixture tephra-0038 (it loaded Colony 9, ma0101), reference ini. Settings off their
defaults besides the reference ini and agent-run's own: none (off) / `gfx.present_decouple 1 (-Set)` (on). Title = the
10-100 s windows; in-game = load + 15 s to PERF_END (includes the warm-up turn's shader stutter).

| run | variant | title: over 2x median / mean 1% low / worst | in-game: over 2x / 1% low / worst | slow frames: acquire / present.end mean |
|---|---|---|---|---|
| tephra-stalls/runs/20261214-003718 | off (deae8d6) | 191 / 33.4 / 74.7 ms | 99 / 32.4 / 75.2 ms | 53.5 / 1.2 ms (max 4.2) |
| tephra-stalls/runs/20261214-002933 | on, acquire semaphore waited on queue 1 (718dce6) | 152 / 33.7 / 87.1 ms | 82 / 35.2 / 73.5 ms | 54.1 / 0.1 ms |
| tephra-stalls/runs/20261214-003348 | on, acquire fence waited on the CPU (deae8d6) | 193 / 31.5 / 72.0 ms | 125 / 58.8 / 71.8 ms | 56.0 / 0.1 ms |

Verdict: no improvement. present.end falls from ~1 ms to 0.1 ms because the present call left the render thread, but the
wait stays on the queue-0 fence; the hitch numbers are the same within this condition's run-to-run spread. A clean-condition
check (no capture) was not possible tonight: the user's OBS attaches to every game window. All three runs PASS (errors 0,
warnings 283-292, 5 missing-shader files each).

Earlier proposal (kept, now issue 0040): a tiny WGC capture helper in tools/dev (Windows.Graphics.Capture on the game window at 30 fps, frame pool
copy like OBS), started by agent-run on request (`-Capture`), so the stall reproduces without the user's OBS. Check: title
phase 15-105 s, frames over 2x the median. Before (OBS attached, ec43153): 212-308 per ~90 s, 1% low 26-37. Clean: 3,
1% low 107. Pass: under 30 with the helper attached. Until the helper exists the check needs GSM/OBS running (manual).

Earlier brief (superseded): investigate (xc1de-investigator). First: is it grass (A/B grass_distance 1 vs 4 in the cave, same spot, same length) or
something else (guest services: which svc calls take the time in the long frames; game threads; audio; streaming). Fixture:
copy the user's save folder (F:\Games\XB\save, read only; never save_backups) to F:\Games\XB\work\fixtures\tephra-0038\save
and find the slot in Tephra Cave (or reach it from an existing fixture). Measure with a perf_rotate-style script in the cave,
long enough to see several stalls (at least 3 minutes measured). Tools: hitch lines, [kernel] wait_stats, the sampling profiler
([prof] sample_hz/sample_window_s/sample_out), frame trace. Propose a fix with file:line.


## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->
- `[gfx] present_decouple` (documented key, default off; vk_device.cpp second queue, vk_renderer.cpp staging images +
  present thread), its 10 s `gfx: present thread: ...` log line and the NXFT zones `present.thread.*`: answered "does taking
  the present off the game's queue fix the capture stall" = no. Recommendation: do not merge; drop with the branch.

## Verify steps
1. With GSM/OBS running as usual, change the XC1 DE scene's source to Game Capture (or the NVIDIA present-method setting),
   play 2 minutes anywhere, open the session log: the `hitch:` lines should show 1% low ~100 again, not 24-35.
2. Say whether the screen itself visibly stuttered with the WGC Window Capture on (not just the numbers): it decides whether
   the runtime part (Fix 2) is worth building.

## History
- 2026-12-13 23:48: new
- 2026-12-13 23:48: status triaged -> in-progress; branch  -> feature/tephra-stalls
- 2026-12-14 00:30: investigated (xc1de-investigator): stalls = GSM/OBS WGC window capture holding up presentation, not the cave or grass; present modes / image counts do not help; fix proposed (user OBS source + runtime present decoupling), needs-info from the user
- 2026-12-14 00:45: runtime fix (xc1de-feature): `[gfx] present_decouple` built (present thread on queue 1 of family 0,
  staging images on queue 0; then a fence acquire with a CPU wait, so no queue waits for the compositor). Measured off vs on
  under the OBS capture: no improvement; the game's own queue-0 work still completes ~55 ms late. Single-queue mechanism
  refuted (Root cause update). Not fix-ready. Next: the user's part (Game Capture source, or NVIDIA "Vulkan/OpenGL present
  method" = "Prefer layered on DXGI Swapchain"); if neither helps, an investigation of GPU scheduling (GPU timestamps of
  submit vs start, HAGS on/off). Issue 0040 filed for the WGC capture helper.
- 2026-12-14 (main session): present_decouple code reverted on this branch (measured, no improvement; the branch keeps the findings only). Its Diagnostics entries are gone with the code. The WGC capture helper issue is renumbered 0043 (0040 was taken on dev). Status: waiting for the user's OBS test (Game Capture source, or NVIDIA "Vulkan/OpenGL present method" = "Prefer layered on DXGI Swapchain"); if neither helps, next is a GPU-scheduling investigation (GPU timestamps at submit vs start, HAGS on/off) under the capture.
- 2026-12-14 00:42: status in-progress -> triaged
- 2026-12-14 (main session): the user set the NVIDIA present method to "Prefer layered on DXGI Swapchain" for xc1de_boot.exe;
  no dips seen, and the session log agrees (Evidence). Fix part 1 works; part 2 (runtime) not needed. Verifying: soak 2 more
  sessions with GSM/OBS capturing; resolve if the 1% low stays near the clean numbers. Possible follow-up: document the setting
  for players who capture the window (README / launcher hint), and whether the 9 residual ~80 ms present stalls matter.
- 2026-12-14 09:43: status triaged -> verifying; soak  -> 2 sessions
- 2026-12-15 22:30 (main session): **recurred** in the user's play at dev 75edcb6 (after the 0060/0064 re-lift). With GSM/OBS open,
  `work\logs\play-1797400043.log` (~25 min): median 1% low 61, 114 of 153 windows with a frame over 40 ms, 74 stalls with
  `acquire` (= the slot-fence wait) 38-75 ms, ~3/min. With GSM/OBS closed, `play-1797401997.log` (~7 min): median 1% low 101,
  7 of 42 windows, 4 such stalls (~0.6/min), two of them 102 / 107 ms. Same signature as this issue's Root cause (GPU finishes
  our queue-0 work late; runtime-side fixes refuted 2026-12-14: more images, present modes, present_decouple). Open questions for
  the user: is NVIDIA "Vulkan/OpenGL present method = Prefer layered on DXGI Swapchain" still set for xc1de_boot.exe (the soak
  had passed with it), and is GSM's OBS source still a WGC Window Capture (Fix part 1: Game Capture)? Soak not passed: reopened.
- 2026-12-15 22:33: status verifying -> reopened
- 2026-12-15 22:45 (main session): user switched GSM's OBS source to **Game Capture** (Fix part 1's other half): still unstable,
  differently. `work\logs\play-1797403508.log` (~4 min): mean 112 fps, median 1% low 46, 24 of 25 windows with a frame over 40 ms,
  328 frames over 2x the median (~13 per 10 s, worst 40-90 ms), but only 2 logged `acquire` stalls (49, 78 ms): most of the long
  frames are under the per-frame hitch logger's threshold, so their cause is not logged. Render thread per frame: present 5.2 ms
  (4.2 with WGC, ~2 in the sandbox). Game Capture (OBS's Vulkan hook copying inside our queue) trades the WGC compositor stalls for
  frequent 20-50 ms frames. Not yet known: whether the NVIDIA present method is still "Prefer layered on DXGI Swapchain".
  Untried runtime lever (not in the refuted list): a high-priority queue (VK_EXT_global_priority / NVIDIA queue priority) so the
  OS GPU scheduler does not park our context behind DWM / OBS work; plus GPU timestamps to show when our queue-0 work actually
  runs, and a HAGS on/off A/B.
