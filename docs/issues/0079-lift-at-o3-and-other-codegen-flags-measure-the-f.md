---
id: 0079
title: Lift at -O3 (and other codegen flags): measure the frame builder and workers against -O2 (0014 item 2)
type: chore
status: in-progress
severity: S3
area: fps
found_in: dev@75edcb6
branch: feature/lift-o3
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
Split from 0014 ("Plan Next" item 2, `docs/plans/xc1de-perf.md` "Resume here" and line ~148). The lifted game code is compiled at
`-O2 -mcpu=<build machine>` (`tools/setup/xc1de_setup.py` `zig_opt()`, `build_cpu()`; `XC1DE_ZIG_OPT` overrides). `-O3` was never
measured. The frame builder chain bounds the frame in normal unpinned play (0051 Gate G0: builder leads the render thread by
+1.6..2.8 ms) and is ~77 % lifted code (0054); the workers' pass C (0077, `docs/re/frame-jobs.md`) is lifted code too.
Investigate (xc1de-investigator, measurement only, no change to the setup's default):
1. Build a test exe with `-O3` (same cpu) into `F:\Games\XB\work\measure\o3\` the way 0060/0064 built test exes
   (`F:\Games\XB\work\measure\grass-pool\build.py`: compile the lifted c_*.cpp + relink; ~3 min on 22 jobs), run with
   `agent-run -Exe`. Same for any other cheap flag worth one try (e.g. `-fno-semantic-interposition`, `-mllvm -inline-threshold`):
   at most two variants beyond O3. Record exe size per variant.
2. Measure against the installed `-O2` exe with the same DLL (dev build), interleaved A B A B, `tests/tt/perf_rotate.tt`
   `-Save film-0027`, `xc1de.fps=120`, `-DebugMode -Set debug.enabled=1,xc1de.main_probe=600`, sampler `prof.sample_hz=500`:
   builder (guest-83) busy ms/frame, main's render gap and `wait@9b4ad8`, worker busy ms, top lifted functions' self ms.
   Also once on the `gaur-plain` fixture.
3. Verdict: keep O2, or propose switching `zig_opt()` (that change would be a feature issue + the user's re-lift).
Note: native_blend (0075) may land meanwhile; measure with it off (default) so the comparison is about codegen only.
## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence

### What the compiler really got (xc1de-investigator, 2026-12-16) [measured]
- **`zig c++ -O3` compiles at `-O2`.** `zig c++ -### ... -O3` and `... -O2` both hand clang cc1 `-O2` (zig 0.17.1 maps -O1..-O3 to its own
  release mode, whose clang level is -O2). So 0047's "-O3, no gain" exe (`work\measure\o3\xc1de_boot.exe`, 2026-12-14, "same size within
  512 bytes") was an -O2 exe: **-O3 had never been measured.** Real -O3 needs `-Xclang -O3` (cc1 then gets `-O2 ... -O3`; the last wins).
  `XC1DE_ZIG_OPT=O3` in `xc1de_setup.py` would likewise do nothing.
- **zig keeps frame pointers at -O2**: cc1 gets `-mframe-pointer=all` (every lifted function pushes rbp and loses rbp as a register).
  `-fomit-frame-pointer` turns it into `-mframe-pointer=none` and is honoured. The checkout already has it as `XC1DE_ZIG_LEAN=1`
  (`-g0 -fomit-frame-pointer`, `tools/setup/xc1de_setup.py` `lean_lift_flags()`, `tools/build/build-release.ps1:242`, docs/BUILD.md:86),
  off by default and never measured. Host stacks are walked with `RtlVirtualUnwind` (`RT/src/diag/stackwalk.cpp:34`, sampler
  `sampler.cpp:162`), which reads .pdata/.xdata, not rbp: omitting frame pointers keeps crash dumps and the sampler working [read in code].
- Test exes: `F:\Games\XB\work\measure\o3\build.py <variant> <extra flags>` recompiles all 101 objects of `build\obj-zig\objects.rsp`
  from `build\lift` (the 2026-12-15 re-lift) with `build\obj-zig\flags.txt` + the extra flags and links them like setup. Its baseline
  compile of `main/c_0001` gives the installed object's `.text` byte for byte (only `.debug$T` differs: paths), so the variants differ
  from the install only by the extra flags. Old Dec-14 exe in that folder is stale (old lift): not used.
- Variants (each 101 files in 138 s at 16 jobs, idle priority) and exe size [measured]:

  | variant | extra flags | exe bytes | vs install |
  |---|---|---|---|
  | A (install) | none (`-O2 -mcpu=znver4`, cc1 `-O2 -mframe-pointer=all`) | 123,838,976 | - |
  | B `O3\` | `-Xclang -O3` | 124,419,584 | +0.47 % |
  | C `fp\` | `-fomit-frame-pointer` | 121,916,928 | -1.55 % |
- Side finding [read in code]: the installed engine (`F:\Games\XB\app\engine\xc1de_setup.py`, 2026-12-09) has `zig_opt()` /
  `XC1DE_ZIG_OPT` / `build_cpu()` from commit e2a10ba, which is **not in dev**: dev's `tools/setup/xc1de_setup.py:555` still says
  `-O1` (and `build-release.ps1:240` too). Harmless today because zig turns -O1 into cc1 -O2 as well (checked with `-###`), but the
  issue text's `zig_opt()` reference is to the install, not to dev.

### In game, film-0027 (Colony 9 at night), interleaved A1 B1 C1 A2 B2 C2 [measured]
Conditions: DLL dev@224a9e5 clean (copy pinned in `work\measure\o3\rt`, same for all runs), `tests\ini\reference.ini`, `tests/tt/perf_rotate.tt`
`-Save film-0027 -Seconds 200 -DebugMode`; settings off default: `xc1de.fps=120`, `debug.enabled=1`, `xc1de.main_probe=600`,
`prof.sample_hz=500`, `prof.sample_window_s=5`, `prof.sample_out=work\measure\o3\<tag>.folded` (all -Set). Runs in
`work\sandbox\lift-o3\runs\`: A1 023543, B1 024128, C1 024815, A2 032838, B2 035145, C2 035508; all PASS, all at `ma0101` with the
`loaded` shot, presents ~110-114/s (120 Hz display). No compiler ran during a run (checked before each); other agents' games ran
between them. Numbers: sampler windows 155-175 s (inside PERF_MEASURE..PERF_END), ms per frame = share of samples x frame time;
`work\measure\o3\analyze.py` (one run) and `compare.py` (across runs).

| ms/frame | A1 | A2 | B1 (O3) | B2 (O3) | C1 (fp) | C2 (fp) |
|---|---|---|---|---|---|---|
| lifted code, all guest threads + main (incl. main's spins) | 14.17 | 13.86 | 14.45 | 14.02 | 14.08 | 13.78 |
| lifted code, threads other than main (work) | 9.46 | 9.25 | 9.68 | 9.18 | 9.37 | 8.96 |
| guest-83 (builder) busy | 4.26 | 3.86 | 3.93 | 4.86 | 3.80 | 3.74 |
| guest-83 busy without the pose blend `f_7100019e20` | 3.87 | 3.79 | 3.87 | 4.08 | 3.76 | 3.71 |
| job workers 82/84/85/86 busy | 3.11 | 3.47 | 3.59 | 2.52 | 3.80 | 3.18 |
| main `other` (probe) / `wait@9b4ad8` | 2.04 / 0.52 | 1.91 / 0.51 | 1.98 / 0.51 | 2.05 / 0.81 | 1.93 / 0.51 | 2.29 / 0.14 |
| render thread replay (hitch line) | 4.1 | 4.1 | 4.1 | 4.1 | 4.1 | 4.1 |
| pose blend `f_7100019e20` self, all threads | 1.17 | 1.11 | 1.17 | 1.17 | 1.10 | 1.22 |
| `f_710073e7c0` (guest-83's top own function) self | 0.147 | 0.147 | 0.133 | 0.140 | 0.128 | 0.129 |

- **Real -O3: no gain.** Lifted work 9.43 ms mean vs 9.36 (A); every row inside A1-A2's own spread or worse; +0.47 % code.
- **-fomit-frame-pointer: at most -2 to -3 %, at the noise floor.** Lifted work 9.17 vs 9.36 ms (-0.2 ms/frame summed over all
  threads), guest-83 without the pose blend 3.73 vs 3.83 ms (-0.1 ms); the same sign in both rounds, but the A-A spread is 0.2-0.3 ms.
  `f_710073e7c0` -12 % in both C runs (0.128 vs 0.147). On the frame (bounded by the builder chain at ~8.8 ms) that is ~0.1 ms.
- Where guest-83's time goes moves between runs with the job system's dealing (the pose blend landed on guest-83 for 0.39 / 0.78 ms
  in A1 / B2 and for <0.08 ms elsewhere): per-thread busy numbers need that subtracted before comparing builds.
- **Side effect of omitting frame pointers on profiling** [measured + read in code]: in C the sampler's unnamed `xc1de_boot.exe!+0x..`
  leaves grow from 0.64 to 1.56 ms/frame (`compare.py`). Leaf functions without a frame get no `.pdata` entry; `sampler.cpp:162` names
  a lifted frame by the `.pdata` start (`RtlLookupFunctionEntry`), so those leaves lose their `f_` name (crash/freeze walks still work:
  `stackwalk.cpp:35` treats a pdata-less first frame as a leaf). If `-fomit-frame-pointer` is ever adopted, the sampler should fall back
  to the nearest lifted function start for exe addresses without `.pdata`.

### Gaur Plain once (fixture gaur-plain, A3 040225 vs C3 040839) [measured]
Same conditions, `-Save gaur-plain`; both loaded `mpfmap/ma0301` (Gaur Plain) with the `loaded` shot, PASS, ~111-113 presents/s.

| ms/frame | A3 | C3 (fp) |
|---|---|---|
| lifted code, all guest threads + main | 12.52 | 12.23 |
| lifted code, threads other than main | 7.89 | 7.63 |
| guest-83 busy / without the pose blend | 3.51 / 3.33 | 3.35 / 3.23 |
| job workers 82/84/85/86 busy | 2.49 | 2.27 |
| render thread replay | 3.2 | 3.2 |

Pairwise, C minus A in lifted work off main: -0.09 (round 1), -0.29 (round 2), -0.26 (Gaur Plain) ms/frame; B minus A: +0.22, -0.07.

## Root cause
Verdict (measurement chore, no defect):
- **-O3: keep -O2.** The first real -O3 build (`-Xclang -O3`) is no faster than -O2 on any number (lifted work 9.43 vs 9.36 ms/frame,
  builder equal) and 0.5 % larger. 0047's earlier "-O3, no gain" had measured an -O2 exe (zig maps `-O3` to cc1 `-O2`), so this is
  the first evidence about -O3 itself, and it agrees. `zig_opt()` / `XC1DE_ZIG_OPT=O3` (install engine) is a no-op as written.
- **-fomit-frame-pointer: a small, consistent gain** of 2-3 % of the lifted work (-0.1 to -0.3 ms/frame of CPU summed over threads,
  ~-0.1 ms on the builder guest-83) in 3 of 3 pairs, but each pair is inside the A-A spread (0.2-0.3 ms): real-looking, too small to
  move the frame (bounded by the builder chain at the 120 cap) or to justify a re-lift on its own. -1.55 % code size.
- The lifted code's compiler level is exhausted for big wins (same as 0047 said, now with real -O3): the builder's time is flat lifted
  code plus job polling, and codegen flags move it by a few percent at most.

## Fix
No change to the setup's default now. Proposed, for the user to decide (open decision, see History):
1. Fold `-fomit-frame-pointer` into the **next re-lift that happens anyway** (not a re-lift of its own): make `XC1DE_ZIG_LEAN`-style
   `-fomit-frame-pointer` the default compile flag (keep `-g0` out unless the size matters), in a feature issue together with
   2. below. Expected: ~2-3 % less CPU in lifted code, ~0.1 ms on guest-83; measured as above.
2. In the same feature: `sampler.cpp:162` names an exe address without `.pdata` by the nearest lifted function start
   (`guest_function_of(addr, ...)` on the address itself), so frameless leaf functions keep their `f_` names in profiles.
3. Housekeeping (any time): bring dev's setup in line with what the install runs (e2a10ba `zig_opt()`/`build_cpu()` is not in dev; dev
   still says `-O1`), and if `XC1DE_ZIG_OPT=O3` stays, make it pass `-Xclang -O3` or drop the O3 choice, since plain `-O3` does nothing
   under zig. Also correct 0047 ("-O3 no gain" measured -O2) and `docs/plans/xc1de-perf.md:148`.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->
For fix 1: `tests/tt/perf_rotate.tt` on film-0027 and gaur-plain, install exe vs the new one, same DLL, sampler as in Evidence;
`work\measure\o3\compare.py` "lifted code, threads other than main" should drop 2-3 % and "exe unnamed" should stay near 0.6 ms
once fix 2 is in. For the zig flag mapping: `zig c++ -### <flags> -c x.cpp` must show the intended cc1 `-O`/`-mframe-pointer`.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->
None in the code. Scratch scripts (not committed): `F:\Games\XB\work\measure\o3\build.py` (variant exes), `runs.sh`
(interleaved agent-runs), `analyze.py` / `compare.py` (sampler + probe numbers). Test exes: `work\measure\o3\O3\`, `work\measure\o3\fp\`.

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-16 02:26: new
- 2026-12-16 02:26: status new -> triaged
- 2026-12-16 02:26: status triaged -> in-progress; branch  -> feature/lift-o3
- 2026-12-16 04:20: xc1de-investigator: zig maps -O3 to cc1 -O2 (0047's -O3 was -O2) and keeps frame pointers; built real -O3 and
  -fomit-frame-pointer exes, 8 perf_rotate runs (film-0027 x2 rounds A/B/C, gaur-plain A/C). Verdict: keep -O2; omit-fp -2-3 % lifted
  CPU (noise-floor). Open decision for the user: adopt -fomit-frame-pointer (+ sampler naming fallback) at the next re-lift, or drop it.
- 2026-12-17: Issue review: merged; verdict keep -O2. Only the -fomit-frame-pointer / XC1DE_ZIG_LEAN decision is open (user): candidate to resolve after it.
