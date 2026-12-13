# 120 fps for XC1 DE – Switch 2 Edition: plan

## Resume here (handoff 3, 2026-12-09 evening)

- **Load crash: solved.** Branch `feature/xc1de-120fps-load` (45f302d, 1f4e2d8, a611054; worktree
  `.claude/worktrees/xc1de-120fps-load`), merged into `dev` (4060153). Installed 18:10 in `F:\Games\XB\` and `app\runtime\`
  (built from the feature branch, so without dev's `[nvn]` defaults commit; the user's nxrt.ini sets those values by hand).
  Previous DLL/map/nxrt.ini: `F:\Games\XB\backup-pre-loadtrace-20261209\`.
- **Static trace**: the object (vtable `0xbba3d8`: +0 dtor `0x68dfc0`, +8 delete `0x68e240`, +0x10 init thunk `0x68e270` ->
  `0x68e280`, +0x18 update `0x68fd40`, +0x40 re-parse `0x68f5c0`, never called) gets its buffer as a constructor argument
  (`0x68def0`; factory `0x68dabc` passes `[resource+0xc8]`, resource = `[[ctx]+0x70]+0xba0`; other ctor callers `0x67e43c`,
  `0x6c4698`, `0x741448`). Init parses the buffer at once and sets `+0x178` (`0x68f00c`), so the buffer existed at init.
  Buffers live in the alias region (`0x2000000000`+, the game's VAMM pages).
- **Dynamic trace, same save at 60 and 120** (`[xc1de] fps_load_trace = 1`, works at 60 as observation only): the game ALWAYS
  frees the resource before deleting the object, on guest-83. Free path: `0x6771a0` (8-layer resource pass) -> `0x679700` ->
  `0x6c45f8` -> `0x6c2dfc` -> operator delete -> `0x9671d0` ... -> `VammManager::FreeMemoryPages` -> UnmapPhysicalMemory. At
  60 fps the delete follows 0.7 ms later with 0 updates in between; at 120 it follows ~34 ms later (about one 30 Hz tick)
  with 2-3 updates on freed memory. Skipping those updates matches 60 fps, so **the guard's skip is the fix**. The same
  happens at fast travel (213 MiB pool `0x23a5230000`, two more objects); one load had the pages already mapped again,
  which the released-flag check catches. The handoff-2 note "stayed skipped all session" was wrong: that build did not
  log deletes.
- **Load meter is not the dynamic resolution's input** (or not the only one): `[xc1de] fps_meter = 60` changed nothing visible.
  The game drives the NVN2 DLSS API with dynamic input sizes (`nvn.dlss: ... dynamic 1280x720 .. 2560x1440`).
- **Paused-cutscene noise: older rendering bug, at 60 too.** Background shimmers/pulses, distant areas noisy, random
  polygons flicker. Upscaler swap live through `[dlss] hot_file = F:/Games/XB/dlss_hot.txt` (`upscaler = dlss|taau|bilinear`,
  read every 250 ms; the hot_file key itself is read at start): `bilinear` noisiest, so it is in the game's frames. Filed in
  `TODO-XC1DE.md` (Known issues).
- **Test matrix so far (120 fps)**: lip sync and timing fine in prefab-animation cutscenes; fast travel fine between the first
  two areas; one character's torso texture garbled briefly in a cutscene once (not seen again).
- **User config left behind**: `nxrt.ini [xc1de] fps = 60` (from the A/B; set back to 120), `fps_meter = 60` (harmless,
  no effect), `[dlss] hot_file` line (harmless).
- **Next**: rest of the test matrix (wall-clock speed against the day/night clock, bespoke real-time cutscenes, battles /
  chain attacks, cloth and hair); render-thread pacing at 120 (gameplay 72-100 fps, render thread limited); 30 Hz UI.
- **Build from any tree**: `work/fps120/build-dll-full.cmd <build dir> [source root]` (source defaults to the main checkout). A
  worktree needs `third_party/fefw-recomp/tools/textures/third_party` copied in first (gitignored; 748 MB), or configure
  fails with "no ASTC transcoder".
- **This plan is tracked** in `docs/plans/xc1de-120fps.md` on the feature branch (it was `work/fps120/PLAN.md`, gitignored,
  which only the main checkout had). The analysis scripts and `main_ns2*.bin` stay in `work/fps120/`.

## Resume here (handoff 2, 2026-12-09)

- **Implemented (uncommitted)**: `arm_frame_rate_ns2()` + `host_vsync_period_ns2()` in `xc1de/src/xc1de_boot.cpp` (just above
  `arm_frame_rate`), called where the XC2-address gate is off. A watcher thread waits for rtld's relocation (device vtable slot
  `main+0xbcae08+0xc8` == `main+0x98ba00`: the build signature) and the boot (interval leaves -1), then hooks the period
  (1/fps), writes the nominal fps, and sets present/vsync Hz. Config: `[xc1de] fps` (>60 arms; setup's 60 and 0 do nothing),
  `fps_nominal` (default 1; 0 = A/B with nominal left at 60), `cutscene_fps` (films only, default 0 = no drop).
- **Launch config**: `launch.env` has `NXRT_XC1DE_FPS=60` and env beats `nxrt.ini`, but the **launcher's Play** overrides
  both env vars from `[xc1de] fps` (`launcher/src-tauri/src/play.rs` `fps_env_for_dir`, 31..240 pass through). Only a direct
  `xc1de_boot.exe` start is stuck at 60.
- **Launcher (uncommitted)**: settings page gets `[xc1de] cutscene_fps` ("Pre-rendered films": same / 60) and an fps hint that
  no longer claims XC2's "cutscenes stay 60"; `runtime/docs/CONFIG.md` has XC1 DE NS2 rows for `fps`, `fps_nominal`,
  `cutscene_fps`. Build: `npm ci`, `npm run tauri build -- --no-bundle` → `src-tauri/target/release/xc1de-launcher.exe`.
- **Build deps (installed 2026-12-09 at the user's request)**: vcpkg at `C:\vcpkg` (libvorbis, libvpx x64-windows-static),
  FFmpeg BtbN master gpl-shared at `C:\Users\elija\source\lan\ffmpeg\` (avcodec-63 / avutil-61, same majors as the install),
  `tools/textures/third_party` (astc-encoder 5.7.0, bc7enc_rdo b943862, ispc 1.32.0, hash checked). Note: under Windows
  PowerShell 5.1, `fetch_third_party.ps1` stops after the first `git clone` (git's stderr + `ErrorActionPreference=Stop`).
  Build the DLL with `-DXC1DE_BUILD_STAMP=unknown` (the installed exe pairs with `unknown`). Keep the installed `xc1de_rt.lib`
  (exports unchanged; `build\link-stamp.json` watches its size and mtime). Install target: `F:\Games\XB\app\runtime\`
  (+ `.map`); the launcher copies a newer one next to the exe at Play.
- **Installed 2026-12-09 14:4x**: full DLL (FFmpeg, libvpx, vorbis, ASTC transcoder with C++ bc7e, not ISPC) → `F:\Games\XB\`
  and `app\runtime\` (+ `.map`), new launcher → `F:\Games\XB\xc1de-launcher.exe`. Originals in
  `F:\Games\XB\backup-pre-120fps-20261209\`. Full build script: `work/fps120/build-dll-full.cmd <build dir>`. Launcher built
  with a pinned Rust 1.100.1 (`RUSTUP_TOOLCHAIN=1.100.1`; the default toolchain stays 1.69, too old for lockfile v4).
  vcpkg's libvpx takes ~80 min here: msys fork() costs ~2 s on this machine (Git Bash too), likely security software.
- **First 120 fps test (2026-12-09)**: hook armed, 110-120 fps, only limiter + load meter callers. **Crash during save load**
  (loading screen, ~33 s), deterministic: same unmapped address `0x23a25f2160` in `main+0x6902c0` with `fps_nominal` 1 and 0;
  new DLL at 60 fine. Object vtable `main+0xbba3d8`: slot +0x40 `0x68f5c0` parses a loaded file (`[obj+0x158]` = buffer,
  `[obj+0x178]` = buffer + header offset = 0x24-byte box nodes), slot +0x18 `0x68fd40` update → `0x6900a0` → `0x6902c0` walks
  the nodes. `fps_nominal = 0` made menu animations run 2×: **nominal = target is correct, keep the default.**
- **Diagnostic build installed 14:54**: load guard wraps both slots (logs parse results, skips + logs an update whose nodes are
  unmapped, logs when valid again), plus bisect switches `fps_meter = 60`, `fps_vsync_hz = N`, `fps_load_guard = 0`.
  Next: read `load guard:` lines. "NOT MAPPED at parse time" = data parsed before the read finished; mapped at parse and bad
  later = freed early (frame-counted lifetime, XC2's E). If skipping is enough to load, try `fps_meter = 60` and
  `fps_vsync_hz = 60` to see which 120-only change triggers it.
- **Load guard result**: the save loads. The bad object (`0x2040a6f600`) never had its parse (slot +0x40) called; its buffer
  pointer `[obj+0x158]` = `0x23a25f2000` is itself unmapped, and it stayed skipped all session. Its update tests a position
  against boxes, so it may be an area trigger (lighting / music / weather zone): watch for missing zone changes. Real fix
  still open: find who sets +0x158 on this object (`0x68df8c` is the other writer) and why only at 120.
- **Pacing (2026-12-09)**: gameplay 72-100 fps at 120, 1% low ~40, gpuWait 0, guestWait ~1 ms; the render thread is the
  limit (replay 6-7 ms + present 2-6 ms, present stalls 46-57 ms). Pre-existing bug: the XC1DE-NS2 `[nvn]` defaults
  (`mirror_capture`/`present_ahead`/`snapshot_instances` auto, `mirror_gfx_storage_writeback` 0, `early_fragment_tests`
  early, per CONFIG.md) are only set inside the XC2-gated `arm_frame_rate`, so XC1 DE runs with capture off and per-draw
  snapshots on. Put in the user's nxrt.ini for a test; if better, apply them in code outside the gate. DLSS-G is
  unavailable (HAGS off) though `[dlss] frame_gen = dlss` is set.
- User display: 120 Hz G-Sync. `controls.ini [display]`: `window_mode = windowed`, `vsync = 1`, `fps_limit` was 120 → set to
  116 (VRR cap formula; backup `controls.ini.bak-pre-vrrcap`). Suggested exclusive/borderless fullscreen (windowed G-Sync needs
  the NVIDIA "windowed and full screen" option; otherwise DWM composites).
- **UI at 30 Hz is by design**: the UI system (`0x790000-0x7a6000`: `U_MENU`, `ML:icon`, `System:Ruby`) runs from the 30 Hz
  tick-gated dispatcher `0x46b70` and swaps double-buffered draw lists on the tick (`0x79e420..0x79e4dc`). Smoother UI would
  mean running it per frame: direct calls, so a re-lift with entry sites, and the tick-step systems it mixes in must be checked.
- Next (old): (1) done; (2) run at 120 (game log: `F:\Games\XB\work\logs\play-*.log`): log lines `vsync_period(...) caller` (any UNKNOWN caller =
  investigate), `guestWait` ~8 ms, test matrix (step 6), A/B `fps_nominal`; (3) D/E only if the tests show trouble.

## Resume here (handoff 1, 2026-12-09, done)

- Game install: `F:\Games\XB` (player package 0.0.2; `exefs\main` is the binary analysed). The user's display config there
  (4K native, `auto_mip_bias = 0`, `lod_bias = 0`, HDR off) is unrelated to this work; `launch.env` is stock (fps 60).
- Next actions (done, see findings log): (1) classify `main+0x9790d0` and find the game-step callers of the period (B)
  outside the device global; (2) look for the real-time cutscene flag (D) and frame-counted teardown (E); (3) check the build
  prerequisites before any dynamic confirmation (step 3).
- Reference implementation to port: `xc1de/src/xc1de_boot.cpp:1204-1540` (`host_vsync_period_301`, `arm_frame_rate`,
  teardown cadence). The gate is `xc1de_main_sites_enabled()` at `:336`; hook sites go in `xc1de/sites/sites-main.txt`.
- User owns XC1 DE and XC2 Switch 1 NSPs (`H:\Roms\switch\`) as fallback references; decrypting them needs their keys.

## Where things stand

- The repo is a fork of `weile10000/xc2-ns2-recomp` (README "Credits"). Every `main+0x...` address in
  `xc1de/src/xc1de_boot.cpp` was found in **Xenoblade Chronicles 2 – NS2 Edition, retail 3.0.1** (`ml::DevGraphNx::renderSyncSys`
  at `main+0xb8eaa0`, the vsync-period virtual at `main+0xba1320`, ...). XC1 DE NS2's `main` (build `BB7B2F62…`) is a different
  binary, so all of them are gated off by `xc1de_main_sites_enabled()` (`XC1DE_ARM_XC1DE_MAIN_SITES`) and
  `xc1de/sites/sites-main.txt` is empty.
- XC1 DE NS2 `main`: `.text` 0x0–0x9d2cc0, `.rodata` 0x9d3000–0xb80848, `.data` 0xb81000–0xbf8678. Stripped, no RTTI type names.
  (XC2's 0xba1320 is past the end of XC1 DE's `.text`: nothing carries over by address.)
- Runtime side already in place: `NXRT_NVN_PRESENT_INTERVAL_HZ` drives the emulated vi vsync event and the vi refresh-rate
  query (`services/vi_nv.cpp:164`), `nxrt::set_present_interval_hz`, `set_display_vsync_hz`, the frame limiter's
  `recent_mean_ms`, mouse-camera normalisation by frame time. Measured on 2026-12-09: with the vsync event at 120 Hz the game
  still waits ~15.2 ms per frame (`guestWait`), so it paces itself (own limiter), not only on the vsync event.

## What XC2's implementation needs, and the XC1 DE equivalent to find

| # | XC2 NS2 3.0.1 | Purpose | XC1 DE NS2 |
|---|---|---|---|
| A | `renderSyncSys` `main+0xb8eaa0` | frame boundary: pacing / Reflex markers, mouse frame clock | **find** |
| B | vsync-period virtual `main+0xba1320` (vtable slot +0xc8) | the game's step = interval × period; hooked to feed the limiter 1/fps and the game step a 5-frame average | **find** |
| C | vsync interval global `main+0xe95460`; callers at `0xb8eb4c/0xb8ebd0` (limiter) vs others (game step) | split limiter vs game step | **find** |
| D | real-time cutscene flag `main+0xedf1a0` bit 0 | drop to 60 fps in cutscenes | **find** |
| E | resource-bank teardown `0x821b40 / 0x822570 / 0x822600` | frame-counted cleanup unmapping live pools above 60 fps | **find, or prove XC1 DE has no such counter** |
| F | (QTE ring smoothing, party switch, exposure ring fix) | XC2-specific | out of scope |

## Steps

1. **Static analysis toolkit** (`work/fps120/`): NSO loader (`load.py`), ADRP/LDR/ADD cross-references (`xref.py`), import
   (PLT) map and BL callers (`imports.py`), disassembly (`disasm.py`), functions calling given imports (`funcs_with.py`),
   MOVZ/MOVK constants (`movconst.py`), relocated vtables (`vtables.py`). Run with the game's bundled Python
   (`F:\Games\XB\app\tools\python\python.exe -I`, it has capstone and lz4). `main_ns2.bin` is regenerated by
   `load.py F:\Games\XB\exefs\main main_ns2.bin`. *(done)*
2. **Find A–C in XC1 DE NS2** *(B, limiter and C found, see the findings log; game-step callers still to classify)* by the pacing path: callers of `nn::os::GetSystemTick` + `nn::os::SleepThread` /
   `TimedWait*` near the present (`nvnQueuePresentTexture` via the NVN proc table) → the game's limiter → the period /
   interval it uses → the function the game step reads. Cross-check against the XC2 description in `xc1de_boot.cpp:1204-1251`.
3. **Confirm dynamically** with a local runtime build: log-only entry hooks on the candidates (`sites-main.txt` entries +
   `XC1DE_ARM_XC1DE_MAIN_SITES`-style gate, but a new XC1 DE–specific gate so XC2 addresses never arm). Check call rates
   (1 per frame), arguments, and that the period value is 1/60.
4. **Implement** `arm_frame_rate_ns2()` with the XC1 DE addresses, reusing XC2's structure (limiter step vs game step,
   `fps_follow` averaging, `cutscene_fps`). Default off (`[xc1de] fps = 0`), so nothing changes for anyone not opting in.
5. **D and E**: cutscene flag via strings/`SeqRealTimeEvent*`/movie handlers; teardown via frame counters compared against
   small constants (2 / 4) in resource-bank code. If E cannot be found, ship 120 fps as experimental with that risk stated.
6. **Test matrix**: wall-clock game speed (day/night clock, a timed walk), cutscene lip sync, fast travel ×20, cutscene exits,
   battle QTE / chain attacks, physics (cloth, hair), Expert-mode menus; 60 fps regression with `fps = 0`.
7. **Upstream**: PR to `MorpheusCode117/xc1de-ns2-recomp` with the addresses, the evidence for each, and the test notes.

## Build prerequisites (step 3 onwards)

The runtime DLL is MSVC-built (mangled names in `xc1de_rt.map`); the lift uses the bundled zig. Check the repo's build docs
(`tools/build/build.ps1`) for Visual Studio Build Tools / Vulkan SDK requirements before step 3.

## References

- The user's own Switch 1 dumps: XC1 DE v1.0.0 and XC2 v1.0.0 NSPs. Useful only if the NS2 binary alone is not enough:
  XC1 DE NS1 is the same game's code (closest relative for function matching), XC2 NS1 links back to the XC2 NS2 notes.
  Both need the user's console keys to decrypt; not needed yet.

## Findings log

- 2026-12-09 (static, XC1 DE NS2 `main`, addresses are module offsets; scripts in this folder):
  - **B found: vsync-period virtual = `main+0x98ba00`** (`mov w8,#0x3c888889; fmov s0,w8; ret`), slot +0xc8 of the
    vtable at `.data` `0xbcae08` (49 entries). Same slot as XC2 (`+0xc8`).
  - **A/limiter found: `main+0x979680`**, the XC2 `renderSyncSys` limiter loop: device = `*[*0xbe3d80]`, interval =
    `*[*0xbe63f0]` (int), wait while `elapsed < period × interval × 0.997` (`0.997f` built at `0x9796fc`); interval 0 ⇒
    `2 × period` (`fadd s0,s0,s0` at `0x9797b0`). Period call return addresses (lr): **`0x97972c`, `0x9797b0`**. These are
    the "limiter" callers to feed 1/fps (XC2: `0xb8eb4c`, `0xb8ebd0`).
  - **C, interval global: pointer at `.data` `0xbe63f0`** (XC2: `main+0xe95460`). Readers: `0x9734c0`, `0x9737e0`,
    `0x9790d0`, `0x979680`.
  - `main+0x9790d0` reads device + interval, calls the period (lr `0x979120`, `0x979138`) and compares `period × interval`
    against an elapsed time from `0x75f550`: candidate for the frame-step / frame-budget path; to classify.
  - 1/30 (`0x3D088889`) is built inline with MOVZ/MOVK in ~150 places (`movconst.py`), clustered at `0x551b5c–0x58f110` and
    elsewhere. These are fixed 30 Hz per-tick assumptions in game systems. **Risk for >60 fps**: if they are per-frame
    increments not scaled by the step, those systems run fast. Classify before shipping (step 5/6).
  - Device global: 24 functions read `0xbe3d80`; only `0x9790d0` and `0x979680` call slot +0xc8 through it. Other game-step
    readers of the period may reach the device through another pointer: 321 `ldr x,[x,#0xc8]; blr` sites overall.

- 2026-12-09 (session 2, static; new scripts `bl.py` callers, `ptr.py` data pointers, `fieldref.py` field offset users):
  - **`0x9790d0` = frame-budget load meter**, device vtable slot +0x108 (no direct callers): `(elapsed_ns/1000 × 1e-6) /
    (period × interval) × 100 + 3`, i.e. a percent of the frame budget. Not the game step. At 120 fps the budget halves, so
    its value roughly doubles (if anything scales resolution from it, it gets more aggressive).
  - **The game step is wall-clock, unlike XC2.** Main loop frame function `0x9c7ec0` (called from `0x9b69e4`): `dt = 0x9b1020()`
    = `[*0xbfb4a8 + 0x2f9c]`, clamped `fminnm(dt, 1/30)`, passed to `0x9735e0`, the **fixed 30 Hz tick accumulator** (accumulator
    `0xc1d31c`, minus dt; when ≤ 0.0005 set tick flag `0xc1d31b`, previous `0xc1d31a`, and add 1/30). Tick getter `0x972fd0`
    (24 callers, e.g. the per-frame subsystem dispatcher `0x46b70`). `dt` is written by `0x970780` from `0x9b5118` (frame end) =
    timer `*0xc23df0` vtable `0xbcad30` slot +0x98 = `(GetSystemTick() − start) → ns / 1e9`, start stamp at obj+0x2fb0 taken by
    `0x9b4b60` (frame start). So the many inline 1/30 constants are most likely the fixed-tick systems (frame-rate independent).
  - **Interval / nominal fps**: boot `0x71c0` (at `0x72cc–0x72f0`): config field [x19+0x118] == 1 → interval 2 / 30 fps, else
    interval 1 / 60 fps; `0x973540(interval)` stores interval at `0xbf8658` (image: -1) and the previous one at `0xbf865c`;
    `0x973570(fps)` stores the **nominal fps at `0xbf8660`** (image: 30), and when it changes it sets flags `0xc1d319` / `0xc1d31b`
    and resets the accumulator to 1/30. Getter `0x973560`, ~70 callers, nearly all `== 30` / `>= 60` / `> 30` branches; numeric
    uses: `0x7995c0` stores fps and 1/fps at obj+0x6c/+0x70 (called each frame via `0x46b70 → 0x25dd0`, tick-gated dispatcher),
    `0x79fdd8` multiplies by fps/30. (Per-call listing: `fpsuse.txt`.)
  - Limiter period callers: `0x97972c`, `0x9797b0` (limiter), `0x979120`, `0x979138` (load meter). That's all through the device
    global; others would show in the hook's caller log.
  - **E**: no function in XC1 DE touches XC2's bank layout (u16 +0x1056/+0x1058 with flags +0x10bc). Left to the dynamic tests.
  - **D**: not looked for further. With a wall-clock step, cutscenes may play correctly at 120 without a drop; test first.

- 2026-12-09: `.data` 0xbc0cc0 + n×0x48 is a table {240, 1/240}, {120, 1/120}, {60, 1/60} with pointers into `.rodata` blobs;
  referenced only from 0x84xxxx–0x854xxx, which looks like a library rather than the game loop. Not the step. (The 1/60
  the game steps by is built inline with MOVZ/MOVK instead: see below.)
