---
id: 0075
title: Native pose blend: a host SIMD version of main+0x19e20 (0047 item 9, 4-core track)
type: feature
status: in-progress
severity: S3
area: fps
found_in: dev@75edcb6
branch: feature/pose-blend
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
0047 ranked item 9: the pose blend `f_7100019e20` (main+0x19e20, called under `f_7100019b80`; two bone arrays blended per bone:
quaternion -> matrix, matrix products, slerp; imports `sinf` id 46 x9, `acosf` id 49 x3; reads main+0xa07490 = (0,0,0,1)) is still
~1.4 ms of worker time a frame at 120 fps after the helper-header fix of 2026-12-09 (5.3 -> 0.74 us a bone; history in
`docs/plans/xc1de-perf.md` "The blend bench", `docs/plans/upstream-realign.md` B2). No chain gain on 6+ free cores, but on the
4-core track (stand-in `sched.host_cpus=ff000`, 0054) the workers are short and this is the largest single lifted function.
A native SSE/AVX2 version registered over the lifted one (as 0060 did for the grass draw `0x6aa520`, `xc1de/src/features/`)
could take it to ~0.1-0.2 us a bone.
Steps:
1. Investigate (RE, no code on dev paths): re-measure its share now (sampler `prof.sample_hz=500` on `perf_rotate.tt` and on the
   `gaur-plain` fixture, unpinned and `ff000`); read the ARM code / lift and write down the exact semantics (inputs, outputs,
   struct layouts, the edge cases: equal / opposite / nearly equal quaternions, t = 0 / 1, NaN, the floor) in a `docs/re/` page
   (animation) + `xc1de/re/symbols.tsv` names. Decide whether bit-exact output is achievable (sinf/acosf come from imports: the
   native version must call the same host functions or prove its tolerance is invisible).
2. Implement behind `[xc1de] native_blend` (default 0) with a no-game bench/equivalence unit test (random poses incl. the edge
   cases, every output byte compared against the lifted function, as the 2026-12-09 bench did) and a debug key that runs both in
   game and counts mismatches (`[xc1de] native_blend_check`).
Out of bounds: the job system, other animation functions. Precedent for a host replacement: 0060 (`grass_draw` feature, its
rules test `xc1de/tests/grass_draw_rules_test.cpp`).
## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence
Step 1 (xc1de-investigator, 2026-12-15/16). Everything read is in `docs/re/animation.md` (layouts, exact float semantics, caller)
and `xc1de/re/symbols.tsv` (6 names). How it was read (nothing committed; regenerate locally): decompress `F:\Games\XB\exefs\main`
with `tools/mods/exefs_patch.py`'s `lz4_decompress` (NSO segment table at 0x10, flags at 0xc), wrap with `llvm-objcopy -I binary
-O elf64-littleaarch64`, `llvm-objdump -d --start-address=0x19e20 --stop-address=0x1b0d0` (1190 instructions). The lift of the same
function is `F:\Games\XB\build\lift\main\c_0000.cpp:28207-29404`; its x86 object `build\obj-zig\main\c_0000.o` (symbol `f_7100019e20`).

- **What it is** [read]: `anim::Pose::Blend`, slot 1 of the pose vtable `main+0xb82670`, reached only through `blr` at `main+0x19c30` in
  `anim::Blender::BlendSlots` (`main+0x19b80`); no direct call anywhere in the lift (`rg "f_7100019e20(c)"` finds only the definition), so
  `nxrt::fn_register` over it works **without a re-lift** (fn_register updates the inline flat table and bumps the epoch,
  `RT/src/core/dispatch.cpp:189-199`; precedent `xc1de/src/features/ui_lerp.cpp:137`).
- **Per bone** [read]: three TRS transforms + a uniform scale k per pose (local record 0xa0: T/R/S at +0x00/+0x10/+0x20, +0x30/+0x40/+0x50,
  +0x60/+0x70/+0x80, k +0x90), lerp of T/S/k (`fma(t, b, (1-t)*a)`), slerp of the three quaternions (normalise with FRSQRTE + 2 FRSQRTS,
  floor `|q|^2 < 1e-5` -> 0, shortest arc, `acosf`, linear below theta 1e-6, else `sinf` x3), then three 4x4 matrices
  `M2 * diag(k,k,k,1) * M1 * M0` (`Mi = T*R*S`) into the output bone record (0xe0): +0x20 blended, +0x60 B alone, +0xa0 A alone.
  Up to 9 `sinf` + 3 `acosf` (the SDK's: sdk+0x7bb2b0 / sdk+0x7b4910, via import stubs main+0x9d1360 / 0x9d1390). x3 is not read.
- **Where the lifted time goes** [read in code + measured]: the x86 of the lift (85 KB) makes, per bone, 6 unconditional calls of
  `v_f1v_ref` (FRSQRTE, 4 lanes each, table) plus NaN-fallback calls (`fp_nan_result32` 238 sites, `v_f3e_ref` 201, `v_f3v_ref` 172).
  In the 0060-era profile (`work\sandbox\grass-pool-hooks\runs\20261215-130035`, 250 Hz, Gaur Plain, settings: dev defaults +
  `prof.sample_hz=250`) the blend's inclusive samples are 75 % its own body, 17 % one unnamed helper page `xc1de_boot.exe!+0x171000`
  (most likely `v_f1v_ref`, the FRSQRTE lanes), 7 % `sinf`/`acosf` through `host_import`.
- **Bit-exact is achievable** [read in code]: every operation is an IEEE single add/sub/mul/div, a fused multiply-add (`fmadd`, `fmla`,
  FMA3 is the same single rounding), FRSQRTE (the fefw `rsqrte_f` table, `recomp/include/nxrecomp/fpexact.h:107`), FRSQRTS
  (`fp_rsqrts32`, fused, `fpexact.h:285`), compares/selects, and the guest's own `sinf`/`acosf` (call them, do not replace). The lift's
  helpers compute with plain host ops and only differ on NaN results (`fpexact.h:242-244`: `r == r ? r : fp_nan_result32`), and
  there is no FZ emulation, so for NaN-free work host SSE/FMA under the same MXCSR gives the same bits. The one place where a NaN
  occurs in normal data and vanishes: a quaternion with `|q|^2 = 0` gives FRSQRTE(0) = inf, `0 * inf` = NaN, which the floor mask
  (`bic`) turns into +0 - the native version only has to produce the masked +0. NaN/inf inputs: fall back to the lifted function.
- **Share now** [measured], DLL `build\rt` = dev@75edcb6 clean, installed exe, `tests/tt/perf_rotate.tt`, `-DebugMode`, settings
  off default: `xc1de.fps=120 (-Set)`, `prof.sample_hz=500 (-Set)`, `prof.sample_window_s=10 (-Set)` (not in the ff000 run), the
  reference ini's (`am.resolution 3840x2160`, `dlss.upscaler dlss`, ...) and launch.env's. Place checked: `mpfmap/ma0301` (Gaur Plain)
  loaded at t101, PERF_MEASURE t154-175. "ms/s" = blend samples / all samples of that thread x 1000, summed over threads.

  | run | window | fps | blend, all threads | blend % of all busy | per thread (ms/s) | split self / FRSQRTE page / sinf+acosf |
  |---|---|---|---|---|---|---|
  | gaur-plain unpinned `runs\20261216-000026` | t160 (turn) | 112 | 126 ms/s = **1.12 ms a frame** | 5.8 % | 86: 31, main: 27, 85: 26, 82: 15, 83: 14, 84: 13 | 75 / 16 / 9 % |
  | same | t110-t130 (standing) | 111 | 130 ms/s = 1.17 ms a frame | 6.2 % | main 30, 86 29, ... | |
  | film-0027 (Colony 9, night) unpinned `runs\20261216-001146` | t160 (turn) | 111 | 184 ms/s = **1.65 ms a frame** | 7.5 % | 84: 68, 86: 55, 82: 22, 85: 17, main: 15, 83: 8 | 76 / 17 / 6 % |
  | film-0027 `sched.host_cpus=ff000` `runs\20261216-002812` | t170-t180 (turn; PERF_MEASURE t162-193) | 74-86 | 129 ms/s = 1.6 ms a frame | 5.1 % | 86: 39, 84: 36, 82: 23, 85: 17, main: 8, 83: 5 | 77 / 15 / 6 % |
  | gaur-plain `sched.host_cpus=ff000` `runs\20261215-235426` | whole run (no windows; ~45 % title + load) | 106-111 | 68 ms/s whole-run | 3.8 % | 86: 15, 85: 15, 82: 12, main: 11, 84: 8, 83: 7 | 74 / 15 / 10 % |

  The blend runs as jobs on all six job threads; on the frame builder `guest-83` and `main` (the two that bound the frame) it is
  3.6-4.1 % of their busy time, on the workers 20-73 %. Colony 9 (`ma0101` loaded t102/t106) has the most: 1.6 ms of CPU a frame. Runs are
  `F:\Games\XB\work\sandbox\pose-blend\runs\*` (the ff000 Gaur run lost its agent-run parent - my chain script was stopped while it
  waited - so it has no summary.json; its log and profile are complete up to PERF_END). The issue's "~1.4 ms a frame" holds.

## Root cause
Not a bug: the cost is the lift's form. `f_7100019e20` is straight-line float code (per bone ~400 float instructions: 6 quaternion
normalisations, 3 slerps, 9 TRS builds, 9 full 4x4 products) that the lift runs through the Ctx register file with a NaN test per
operation, 6 out-of-line 4-lane FRSQRTE table calls a bone, and the guest's `sinf`/`acosf` through `host_import`. Semantics and layouts:
`docs/re/animation.md` (the reference for step 2).

## Fix
Step 2 for `xc1de-feature` (a bit-exact host version; tolerance is not needed, so no "invisible tolerance" argument is required).

1. **Module** `xc1de/src/features/pose_blend.{h,cpp}` (namespace `xc1de_pose_blend`, channel `xc1de.anim`), `install(main_base)` called
   from `xc1de/src/boot.cpp` next to `xc1de_grass_draw::install` (boot.cpp:491); source added to `xc1de/release/CMakeLists.txt:72` list.
   Keys: `[xc1de] native_blend` (default 0; player-facing, so NOT in kDebugKeys) and `[xc1de] native_blend_check` (debug key in
   `kDebugKeys`, RT/src/diag/config.cpp:102); both described in `config/key-docs.tsv`, then `py -3 tools/ci/config_table.py`.
2. **Arming** (all must hold, else log once and leave the lifted function): FNV-1a of main+0x19e20..0x1b0c4 equals the hash of this
   build (as grass_draw.cpp:562-567 does; compute it once from the install and hard-code it); `rd64(main+0xb82678) == main+0x19e20`
   (the vtable slot); the 16 bytes at main+0xa07490 are (0,0,0,1); `cpu_has_fma()`; `g_orig = fn_lookup(main+0x19e20)`,
   `g_sinf = fn_lookup(main+0x9d1360)`, `g_acosf = fn_lookup(main+0x9d1390)` non-null. Then `nxrt::fn_register(main+0x19e20, entry)`
   (no sites-main.txt line, no re-lift: indirect calls only).
3. **Entry** `entry(Ctx *c)`: A = x0, O = x1, B = x2, t = s0 (`c->v[0].f[0]`). `n = (rd64(O+0x10) - rd64(O+8)) / 0xe0`; 0 -> return.
   Gate: scan the fields read (A/B records 0x00..0x93 of n bones, t) for non-finite (exponent 0xff, vectorised) -> `g_orig(c)` for the
   whole call. Else the core; afterwards, if any written float is NaN (overflow to inf then `0*inf`), run `g_orig(c)` (it rewrites the
   same bytes). Preserve x19-x29, sp and d8-d15 of `c` (the core does not touch `c` except for the trig calls); the caller
   (`main+0x19c34`) reads only x19/x20.
4. **Core** `blend_core(const uint8_t *A, const uint8_t *B, uint8_t *out, size_t n, float t, Trig &trig)` (pure, testable): per bone
   transcribe the AArch64 sequence op for op (listing: see Evidence; the lift's `c_0000.cpp:28207-29404` is the same in C), keeping
   - the operation order and fusion exactly: scalar `fmadd`/vector `fmla` -> `_mm_fmadd_ps`/`__builtin_fmaf`; `fmul`+`fadd` stay
     separate (e.g. the linear quaternion branch and `R(q)`); the `+ 0` adds and `0 * x` fmla terms of the 4x4 products stay (they decide
     signed zeros); `1 - t` once in single precision; the dot/length sums as `(x*x' + z*z') + (y*y' + w*w')` (`ext` + `faddp`);
   - FRSQRTE: one scalar `rsqrte_f(s)` (include `<nxrecomp/fpexact.h>` for the same table; the 4 lanes are equal), FRSQRTS via
     `fp_rsqrts32` (fused, its own inf*0 case), mask `s < 1e-5f` to all-zero bits (+0);
   - branch structure of the slerp exactly (doc page): `c = d < 0 ? -d : d`, `theta = (c < 1) ? acosf(c) : 0` (NaN -> 0), linear when
     `fabsf(theta) < 0x1.0c6f7ap-20f` (1e-6), else `inv = 1.0f / sinf(theta)`, `wa = sinf(u*theta) * inv`, `wb = sinf(theta*t) * inv`
     (argument products in that operand order), `q = fma(na, wa, nb*wb)`;
   - outputs: +0x20 blended, +0x60 B, +0xa0 A, each 4 columns of 16 bytes; nothing else written.
   `Trig` in game: set `c->v[0]` = {x,0,0,0}, call `g_sinf(c)` / `g_acosf(c)`, read `c->v[0].f[0]` (exactly what the lift does; the guest
   `sinf` uses the guest stack below `c->x[31]`, as it does now). Reentrant: no globals written (the blend runs on 5-6 job threads at once).
5. **Check** `[xc1de] native_blend_check` (debug), as `grass_draw_ab` (grass_draw.cpp:387-505): per call, copy O's n*0xe0 record bytes,
   run `g_orig`, keep its result, restore the copy, run the native path, `memcmp`; count calls, bones, differing calls (log the first
   difference: bone, offset, both words), and lifted vs native ns; one `pose blend check:` line a second. Pass = 0 differing calls over
   a session with Colony 9 crowds + a battle + a cutscene.

**Expected gain** [guess, from the split above]: the body (75 %) and the FRSQRTE helper (16 %) become ~30-60 ns a bone of SSE/FMA
(lifted 735 ns a bone in the bench; the work is ~400 float ops, mostly 4-wide); the guest `sinf`/`acosf` (6-10 %) stay. About 5x on the
function: Colony 9 1.65 -> ~0.35 ms of CPU a frame, Gaur Plain 1.12 -> ~0.25. On 6+ free cores frame time barely moves (it is
mostly on idle workers; on `main` + `guest-83` it saves ~0.15-0.3 ms a frame); on the 4-core track (ff000) it frees ~4 % of all busy
CPU. Later, only if wanted: a bit-exact native port of the SDK `sinf`/`acosf` (double-precision kernels, deterministic) for the last
~8 %; not part of this issue.
Open decision for the user (not blocking step 2): whether `native_blend` becomes default 1 after `native_blend_check` shows 0
differences in a session.

## Regression check
- **No-game equivalence test** `xc1de/tests/pose_blend_equiv_test.cpp` (target `xc1de_pose_blend_equiv_test`, ctest `xc1de_pose_blend_equiv`,
  EXCLUDE_FROM_ALL: `cmake --build build\rt --target xc1de_pose_blend_equiv_test` then `build\rt\xc1de_pose_blend_equiv_test.exe [cases]`).
  `xc1de/tests/extract_lifted_fn.py` copies `f_7100019e20` out of the local lift (`$XC1DE_LIFT_DIR` or `F:/Games/XB/build/lift/main`) into the
  build folder at build time (never committed); without a lift the test prints `SKIPPED` and exits 0. Both sides get the same reference
  `sinf` / `acosf`; main+0xa07490 is mapped as (0,0,0,1). Cases: 1-97 bones, t in {0, 1, 0.5, steps, random, -0.1, 1.1}, quaternion pairs
  random / scaled 0.5-2 / equal / opposite / 1 ulp and 1e-4 apart / under the floor / exactly 0 / signed zeros, T, S, k random with 0, -0,
  1e6, 1e-30 (every 5th case), junk NaN / inf in the unread lanes; every byte of the n*0xe0 output compared (+0x00..+0x1f must stay), A
  and B unchanged; non-finite inputs must be refused; the table FRSQRTE against `rsqrte_f` on every exponent. The entry logic (host
  version, or the lifted function on a non-finite input, a zero k or a NaN out) is the shared `blend_entry`.
  - Before the fix: the test does not exist (the target and `pose_blend_core.h` are new); my first versions of the core, built
    against the first reading of the semantics (`M2*D*M1*M0`, `D = diag(k,k,k,1)`), failed with 4000 of 4000 cases differing, then (D, order
    fixed) 116-250 of 400 on signed zeros: those runs are what showed the 0075 step-1 page wrong (corrected in `docs/re/animation.md`).
  - After: `xc1de_pose_blend_equiv_test.exe 40000`: 40000 cases, 1,958,902 bones, 29,733 calls on the host version, 10,267 handed to the
    lifted function (a zero k), **0 differ**; `... 4000`: 0 differ. Speed in the test (80 bones, t 0.37, host libm trig): lifted
    (-O1, clang-cl) ~1.0-1.1 us a bone, host 0.19 us (0.14 us with free trig).
- In game: `native_blend_check` (below).

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-15 23:46: new
- 2026-12-15 23:46: status new -> triaged
- 2026-12-15 23:46: status triaged -> in-progress; branch  -> feature/pose-blend
- 2026-12-16 00:50: step 1 done (xc1de-investigator): semantics read into docs/re/animation.md + 6 symbols; share measured (4 runs);
  bit-exact native version is possible; Fix/Regression check written for xc1de-feature (step 2)
