# XC1 DE NS2 performance: plan

Branch `feature/xc1de-perf` (off `main`). Companion to [xc1de-120fps.md](xc1de-120fps.md), which owns the frame-rate hooks.

## Resume here (handoff 1, 2026-12-09)

- **Done: lifted game code at `-O2` for the build machine's own processor** (`tools/setup/xc1de_setup.py`: `zig_opt()`,
  `build_cpu()`, `-mcpu=znver4` on the user's Ryzen 9 7900X3D). Measured against the `-O1 -mcpu=x86_64+cx16+fma` exe, 120 fps
  target, `controls.ini` cap 116, 10 s windows from two gameplay sessions (not the identical route):

  | | `-O1` fma (108 windows) | `-O2` znver4 (53 windows) |
  |---|---|---|
  | mean fps, median window | 113.7 | 113.1 (cap-bound) |
  | 1% low, median / worst tenth | 71.2 / 57.9 | 78.5 / 67.2 |
  | worst frame, median / p90 | 21.9 / 36.7 ms | 15.4 / 26.0 ms |

  The `-O2` run also had the sampling profiler on. No visible regressions in play (two areas, a fight, cutscenes).
  The whole lift compiles in ~3 minutes on 22 jobs either way. Experimental exe kept in `F:\Games\XB\build\exp-o2-znver4\`
  (built by a copy of the link step with other flags); the `-O1` exe is backed up as
  `F:\Games\XB\backup-pre-loadtrace-20261209\xc1de_boot.O1.exe`.
- **Profiles** (`[prof] sample_hz = 1000`, folded stacks in `F:\Games\XB\work\prof\`; `samples.folded` was taken WITH
  `[prof] trace`, which distorts: `ft::now_ns` was 17 % of guest-83 and the trace disables `dispatch_call`'s HLE fast path, so use
  `samples-o2.folded`, trace off). Busy = samples not in `[wait]`:
  - `guest-83` (builds and records the frame; in heavy scenes `nvn.gprof` present wait is 0 ms, so it sets the frame rate):
    87 % lifted game code, 10 % runtime, 2 % system. The runtime's NVN layer is a few percent; `rec` (7-9 ms/frame at
    6-16 k commands) is the game's own code.
  - `main` (nnMain, game logic): 74 % game code; the SDK import path ~15 % (`import_resolve_named` 5.7, `dispatch_call` 4.7,
    `TlCounts<ImportCountTag>::add` 4.2), host timer reads ~3 % (`SDL_GetPerformanceCounter`/`GetTicks`).
  - `nvn-render`: ~49 % busy, mostly the NVIDIA driver; replay ~5.5 ms/frame: has headroom at 116 fps.
  - Lifted code shows only as `xc1de_boot.exe!+0x<page>`: the sampler has no symbols for the exe, so hot game functions are
    not named. A linker map for the exe (`-Wl,--Map`?) would let `[prof] sample_offsets` / the folded stacks name `f_<addr>`.
- **Rare 45-53 ms hitches**: render thread waits 30-45 ms in swapchain `acquire` (windowed mode with vsync; DWM composes).
  Suggested exclusive/borderless fullscreen to the user; not tested yet.
- `mirror_capture` at submit costs ~0.7-1.2 ms/frame on the game thread, nearly all of it the write-watch poll
  (`mem::ww::capture_poll`, `nvn_gpu_pool.cpp`). `[nvn] mirror_valid_s` counts presents assuming 60 fps
  (`valid_age_presents`: s x 60), so at 120 fps a page's validity window is half as long in seconds (harmless, maybe slightly
  more re-copies).

## Handoff 2 (2026-12-09 evening)

- Merged into `dev`: the -O2 Set up, the import fast path (game thread's import machinery 16.3 % -> 5.5 % of its busy samples,
  measured in Colony 9 / caves), `[prof] sample_window_s`, and the sampler naming lifted frames `f_<VA>` through
  `guest_function_of` (zig writes no exe map: `-Wl,/map`, `--Map`, `-Map` are all refused, and the exe has no symbol table).
- Town fps barely moved: there `guest-83` (frame building, `rec` 8-9 ms at 17-19 k commands) limits, and it is game code.
- Borderless window: the 30-45 ms swapchain-acquire frames of windowed mode are gone. The remaining 45-55 ms frames are the
  presenting thread waiting 44-46 ms in system calls on another game thread (`sys ... waits`), not alt-tab (one focus change
  in a 25-min session, no slow frame near it). 80-150 ms frames happen during area loads.
- A bespoke cutscene (session `play-1796880581.log`, ~1114-1290 s): 61-86 fps for minutes, lows 47-56; `guest_other` on the
  presenting thread 11-14 ms/frame (4 ms outside it): it waits on other game threads. Which one is not known yet: the profile
  had no time labels then. Next session has `sample_window_s = 10` and named lifted frames: slice `t1110..t1290`.

## Town profile with named frames (2026-12-09, `play-1796883317.log`, Colony 9 camera spins, windows t50..t90)

75-86 fps, 1% lows 51-60; `present` 0: the frame-building thread `guest-83` limits. Its busy time is 94 % game code
(NVN thunks, dispatch and SVCs together about 5 %).

- **Animation blend `f_7100019e20`** (main+0x19e20, under `f_7100019b80`; the pose blend of two bone arrays, quaternion
  constants pi and sine-polynomial terms in it): 48.5 % of `guest-83`'s busy samples as a leaf. It runs as jobs of the game's
  job system (`f_71009b4400` runs them): workers `guest-82/84/85/86` spend 60-80 % of their busy time in it, `main` 18 %.
  Of all blend samples `guest-83` has 28 %, `guest-86` 22 %, `guest-82` 20 %, `guest-84` 13 %, `main` 9 %, `guest-85` 8 %.
- **The workers are mostly idle**: `guest-84` waits 3x its busy time, `guest-85` 5x, while the critical thread runs over a
  quarter of the blend itself. Not placement: soft affinity, 22 processors, ideal processors per console core.
  Either the job split leaves the submitter the lion's share, or workers wake late. To measure: time from a job's kick to a
  worker starting it.
- **Write-watch poll at submit**: `mem::ww::capture_poll` on `guest-83`, 1.05-1.10 ms per frame (copy 0.05 ms) - about half
  of `guest-83`'s "wait" samples (it is a syscall). Spans are already coalesced; the cost is the kernel walk of the armed pages.
- `main` spends about 36 % of its busy time cycling `nn::os::LockMutex` / critical section Enter/Leave and the imports
  around them (a job-queue loop); not the limiter in town.

Options, largest expected gain first:
1. Native blend: a host implementation of main+0x19e20 (registered over the lifted one), checked against the lifted version
   on live data (run both, compare outputs, for a session) before it replaces it. If 3x faster: about a third off
   `guest-83`'s busy time in town.
2. Job wake latency, if the measurement shows workers starting late.
3. Write-watch poll off the critical path (only with a guarantee the game cannot write the pages between submit and poll).

### Wake latency measured (2026-12-09, `play-1796884936.log`, `[kernel] wait_stats = 10`, Colony 9, 70-75 fps)

Not the cause. Every thread's wake latency (wake_thread to running again) is 6-7 us mean, 80-220 us max; over 90 % under 10 us.
Workers 82/84/85/86 wake 210-340 times a second and sleep 50-87 % of the time (cv waits in `nn::os::WaitEvent` of their
job loop `f_71007c0310`); `guest-83` sleeps 46 %, `main` 16 % (its awake time is mostly the job-queue polling under
`f_71009b1ba0`: mutexes, SVCs, 11 % actual jobs). The game's job system works in batches (kick, everyone works, wait for the
slowest): idle workers are the shape of its batches, not late wake-ups. Option 2 is closed.

Over all six job-running threads, half of the busy time is the blend `f_7100019e20`. It is about 1200 lifted lines: per bone,
quaternion to matrix conversions, matrix products and a slerp (imports `sinf` id 46 x9, `acosf` id 49 x3; constants pi and
the sine polynomial). A native port is a real reverse-engineering job: read it from the ARM code, write it with SSE, and run
both side by side comparing outputs before it replaces the lifted one.

### The blend bench: the lift is compiled with stale helper headers (2026-12-09)

Bench (job-local, not in the repo yet): the lifted `f_7100019e20` against variants on random poses (1-97 bones, t at 0, 1 and
random; equal, opposite, nearly equal and under-the-floor quaternions), comparing every output byte and the whole register file,
then timing 80 bones. The function reads one constant from main's .rodata, main+0xa07490 = (0, 0, 0, 1); the bench maps it.

| variant | ns per bone | output |
|---|---|---|
| lifted, headers the install compiles with (`app/third_party/nxrecomp`, 2026-11-09) | 5300 | reference |
| same body, registers in a local `Ctx` (gen_local.py) | 4790 | identical (3000 cases) |
| **same lifted body, headers of `third_party/fefw-recomp/recomp/include`** | **735** | identical (3000 cases) |

Register traffic is not the cost; code size is. With the old headers one `fmul v.4s` is four scalar multiplies, each with a NaN
test and a cold call, and FRSQRTE runs a loop of up to 510 steps per lane: the function is 308 KB of x86. The fefw-recomp
headers run 4-lane SSE (falling back to the exact element code only on a NaN result) and FRSQRTE from a table: 85 KB, 7.2x faster.

The XC1 build compiles its lift against `third_party/nxrecomp` (the pinned older upstream checkout, plus `tools/lifter/patches`),
and the release package ships that include dir; the runtime is built from `fefw-recomp`. Header differences besides the
helpers: `ctx.h` drops the XC2 frame-counter hooks (the XC1 lift calls none), `cxx.h` makes STLR seq_cst and turns on the
inline flat-table indirect call under `NX_INLINE_INDIRECT` (Set up passes it already; the DLL exports `nx_fn_flat*`).

Next: build the whole exe with the new headers (`build/exp-simd`), A/B it in Colony 9; then carry it into Set up (a lifter
patch for `third_party/nxrecomp`'s include, or compile against fefw-recomp's, plus a header hash in the flags stamp so installs
rebuild).

### Measured in game (2026-12-09, `play-1796886840.log`, exe built with the new headers, Colony 9, t50..t160)

96-109 fps (was 70-86), 1% lows 60-77 (was 50-60), at 17-25 k commands a frame (was 13-19 k); no crash, nothing looked wrong.
`guest-83`'s time outside recording went 10-12 -> about 5 ms a frame; the blend is 2.6 % of its busy samples (was 48.5 %).
Made permanent in Set up (`helper_include`, header hash in both stamps; commit "Compile the lift with fefw-recomp's helper headers").

The limiter is now **`nvn-render`** (busy about 98 % of the stretch; `present` 3-4 ms on `guest-83`). In that session 22 % of its
busy samples were the save-picture garble trace (`trace_tex_size` was still set: a `std::map` of texture pairs per draw and a
mutex-guarded id lookup per bind); it is off now. The rest: `build_set` 5 %, `run_list` 4 %, `begin_draw` 3.9 %,
`tex_or_null` 3.2 %, `resolve_*` 2-3 %, the driver (nvoglv64) about 10 %. Next: profile `nvn-render` without the trace.

Without the trace, after Finish upgrade (`play-1796887475.log`, t50..t490, Colony 9): **113-116 fps mean in every window, 1% lows
75-104 (mostly 83-91)**, against the cap of 120; the user saw no animation faults. `nvn-render` busy 70 % (was 98 %), `guest-83`
46 %: both have headroom, so the frame rate is at the limiter most of the time. The render thread's top self: `build_set` 6.3 %,
`begin_draw` 5.0 %, `run_list` 4.8 %, `tex_or_null` 4.6 %, driver about 10 %. The remaining lows are single slow frames
(area loads, 110-170 ms), not a sustained limit.

### The dips at 113-116 fps (same session, 490 s, 10 frames over 25 ms)

| frames | cause | what to do |
|---|---|---|
| 2 at 5-6 s | start-up: 2555 pipelines from the cache file, pool imports | none |
| 4-5 of 80-170 ms over 4 s (361-364 s; also 31-36 s of `play-1796878174.log`) | **a pad connecting**: every device-change notice makes SDL re-enumerate DirectInput inside `SDL_PumpEvents` on the window thread, the game's `main` (`SDL_DINPUT_JoystickDetect` 329 ms of main's samples in t360); the render thread's `present` then backs up 80-130 ms | **`[input] directinput = false`** (new, default on; HIDAPI and XInput pads unaffected); set in the user's install |
| 1 of 110 ms (462 s) | render thread first-time work: 1 new pipeline built at the draw 35 ms (one of the session's 2 new keys, prebuilt from the file next time), 5 pool-chunk imports 32 ms, uploads 33 ms | new content only; pool chunks could be imported ahead like whole pools (`prefetch_pool`) |
| 2 of 50-60 ms (88, 474 s) | the game waits on its own threads (streaming, 3.2 MB of textures) | game side |

The 1% lows (83-91 fps, 11-12 ms frames; worst per window 13-24 ms, none over 2x the median) are ordinary frame-to-frame
variance, not stalls; the hitch logger does not break those frames down.

## Next

1. User: launcher "Finish upgrade" with the updated `app\engine\xc1de_setup.py` -> exe rebuilt at `-O2 znver4` through the
   real setup path (flags stamp in `build\obj-zig\flags.txt`); confirm the manifest check is clean afterwards.
2. ~~Try `-O3`~~ Measured in issue 0079 (2026-12-16): zig maps `-O3` to clang `-O2`, so `XC1DE_ZIG_OPT=O3` is a no-op; real `-O3`
   (`-Xclang -O3`) is no faster. Keep `-O2`. `-fomit-frame-pointer` (`XC1DE_ZIG_LEAN`) is -2..3 % lifted CPU, at the noise floor.
3. **Done (code, not yet measured in game)**: import fast path. `host_import` keeps the lifted function per import id with the
   dispatch epoch (`fn_epoch()`; `fn_register` over a function, `fn_clear`, module registration bump it) and calls it directly;
   the import counter counts only after something read it. Profile before: `import_resolve_named` 4.5 %, `TlCounts::add` 4.4 %,
   `dispatch_call` 4.1 %, `host_import` 3.3 % of `main`'s busy samples (`samples-o2.folded`). Test:
   `nxmodule.host_import_fast_path_follows_registrations`. Old note: cache the resolved host `GuestFn` per import id in `host_import` (skip `import_resolve_named` and
   `dispatch_call`'s range tests), count imports only when a gauge reader asks. Expected ~10 % of `main`'s busy time.
4. Name lifted functions in profiles (exe map), then look for game-code hot spots worth a host replacement.
5. Hitches: test fullscreen; then the remaining 1% lows with `[prof] stall_ms`.
6. Dev build path: `tools/build/build-release.ps1` still compiles the lift at `-O1` with the two portable `-mcpu` sets.
