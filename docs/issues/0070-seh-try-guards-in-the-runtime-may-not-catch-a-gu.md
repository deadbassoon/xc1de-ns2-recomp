---
id: 0070
title: SEH __try guards in the runtime may not catch: a guarded read of unmapped memory crashed the game (0066); check cheats safe_read, tt_game guarded_copy, stackwalk, nvn_tex_edit, nvn_texprep
type: bug
status: verifying
severity: S3
area: runtime
found_in: dev@34e3e61
branch: feature/seh-guards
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
Found by 0066 (feature/memory-partitions, History of review round 3): a `__try { memcpy } __except (EXCEPTION_EXECUTE_HANDLER)` around a
read of unmapped memory did not catch. Run `F:\Games\XB\work\sandbox\memory-partitions\runs\20261215-210539`: `HOST EXCEPTION
0xC0000005` inside the guarded copy, process killed, 0 frames. 0066 switched to `ReadProcessMemory(GetCurrentProcess())` instead.
Either the DLL's toolchain does not honour `__try` (a GNU-style target ignores it), or the runtime's vectored exception handler /
crash filter treats the access violation as fatal before SEH runs. The runtime uses the same pattern elsewhere, so those guards may
be inert too: `RT/src/core/cheats.cpp:130 safe_read`, `RT/src/testtools/tt_game.cpp:40 and :178 guarded_copy`,
`RT/src/diag/stackwalk.cpp:28`, `RT/src/gfx/nvn/nvn_tex_edit.cpp:75/:83`, `RT/src/gfx/nvn/nvn_texprep.cpp:87`.

## Repro
1. Any `__try { std::memcpy(...) } __except (EXCEPTION_EXECUTE_HANDLER)` (or a direct load/store in the `__try` body) compiled with
   the runtime's flags and given an unmapped address: the access violation goes to the unhandled-exception filter. No game run
   needed: the scratch test below reproduces it in a second.

## Expected / Actual
- Expected: the `__except` runs, the guarded read/write returns false, the process lives.
- Actual: for a fault in the `__try` body itself the guard is not there at all (no `__C_specific_handler` in the function); the
  crash filter reports `HOST EXCEPTION 0xC0000005` and the process ends (0066 run `20261215-210539`).

## Evidence
Investigation 2026-12-15 (xc1de-investigator, no game run).

- Toolchain [read in code]: `tools/dev/build-dll.ps1:50` configures `clang-cl` (clang 22.1.8, target `x86_64-pc-windows-msvc`,
  so `__try` is parsed and lowered as MSVC SEH, not ignored as on a -gnu target). The runtime's sources get the CMake default
  `/EHsc /O2 /Ob2` (checked in `build/rt/build.ninja`, e.g. the flags of `nvn_tex_edit.cpp.obj`); no `/EHa`. ThinLTO only with
  `XC1DE_RUNTIME_THINLTO=ON` (`xc1de/release/CMakeLists.txt:98`, `tools/build/build-release.ps1:86`; off in build-dll).
- VEHs ruled out [read in code]: none of them ends the process or swallows a foreign access violation; all return
  `EXCEPTION_CONTINUE_SEARCH` for it: `RT/src/diag/crash.cpp:358 crash_vectored` (only EXCEPTION_STACK_OVERFLOW),
  `RT/src/mem/memory.cpp:265 heap_fault` (only uncommitted pages of the guest heap range), `RT/src/mem/write_watch.cpp:361
  on_fault` (only tracked/guarded regions), `RT/src/gfx/nvn/nvn_gpu.cpp:255 render_throw_report` (only C++ 0xE06D7363). The
  crash report comes from the top-level filter (`crash.cpp:335 crash_filter`), which is reached only when no frame handler took it.
- Unit test [measured]: scratch `seh_test.cpp` + `b.cpp` (in `C:\Users\user\AppData\Local\Temp\claude\s\184924363084\scratchpad\seh`, not committed), built three ways with
  the runtime's flags: `/EHsc /O2 /Ob2 -MT` (= build-dll), the same `+ /clang:-flto=thin -fuse-ld=lld` (= release ThinLTO), and
  `/EHa`. Each variant reads (or copies from) a `MEM_RESERVE` page inside `__try` in a `noinline` function, once without and once
  with pass-through VEHs registered first and last (like the runtime's); outputs consumed so nothing is optimised away.

  | # | shape inside `__try` | runtime site of this shape | /EHsc | /EHsc+ThinLTO | /EHa |
  |---|---|---|---|---|---|
  | 1 | `memcpy(d, s, n)`, n at run time (becomes `call memcpy`) | tt_game :41, :179; 0066's first guard | **crash** | **crash** | caught |
  | 2 | `memcpy(&v, s, 8)` (a plain load) | 0066 (inlined), cheats-style read | **crash** | **crash** | caught |
  | 3 | call through a function pointer that faults | nvn_tex_edit :76 `h.match` | caught | caught | caught |
  | 4 | call to a same-TU static function (not force-inlined) | - | caught | caught | caught |
  | 5 | direct dereference in a loop | stackwalk :35 | **crash** | **crash** | caught |
  | 6 | `RtlCopyMemory` (a macro for memcpy) | - | **crash** | **crash** | caught |
  | 7 | call into ntdll that faults (`RtlCompareMemory`) | stackwalk :32/:43 `RtlLookupFunctionEntry`/`RtlVirtualUnwind` | caught | caught | caught |
  | 8 | call to a function in another TU | nvn_tex_edit :84, nvn_texprep :88, :99, :102 | caught | caught | caught |
  | 9 | call to a `__forceinline` function | - | **crash** | **crash** | caught |

  VEH present or not: identical results. `/FA` assembly of #1 and #2 under /EHsc: no `.seh_handler __C_specific_handler` at all,
  the `__try`/`__except` is dropped (memcpy is the `llvm.memcpy` intrinsic, never an `invoke`); #4 keeps the call between
  `EH_LABEL`s (not inlined into the SEH invoke).
- The rule is already written in the runtime's own tests [read in code]: `RT/tests/test_crash.cpp:94` ("without /EHa, clang-cl
  does not catch a fault in the __try body itself") and `RT/tests/test_memory.cpp:34` / `:51 touch()` (access in a `noinline`
  callee `access_byte`), `RT/tests/test_svc_memory.cpp:72`. The product code did not follow it in two places.
- 0066's crash fits #1/#2 [measured analog]: fault at `guarded_copy+0x20` (inside the function itself, not in a CRT memcpy),
  `reading address 0x8` (`F:\Games\XB\work\sandbox\memory-partitions\runs\20261215-210539\xc1de_boot_crash.txt`).

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->
Toolchain, not the VEH. clang-cl without `/EHa` (`-fasync-exceptions`) implements only synchronous SEH: a `__try` covers faults
that happen inside a real call made from its body (an `invoke`), not faults of instructions in the body itself. `memcpy`
is a compiler intrinsic, so `__try { memcpy(...) }` has no handler at all, whether the copy is inlined or becomes `call memcpy`
[measured, table above]. Every guard whose risky access is a call (function pointer, other TU, ntdll) works.

Per site [read in code + measured shape]:
| site | access in the `__try` | works? |
|---|---|---|
| `RT/src/testtools/tt_game.cpp:40-45` `write_mem` | `memcpy` store (#1) | **no**: a store to a page that `read_mem` (ReadProcessMemory, :34) could read but that is read-only ends the process |
| `RT/src/testtools/tt_game.cpp:178-180` `guarded_copy` (@poke) | `memcpy` store (#1) | **no** |
| `RT/src/diag/stackwalk.cpp:28-46` `capture_stack` | `RtlLookupFunctionEntry`/`RtlVirtualUnwind` (#7); `*(DWORD64*)c.Rsp` at :35 (#5) | yes for its purpose (the Wine fault in ntdll!RtlVirtualUnwind); the load at :35 is not guarded, only pre-checked by `stack_readable` (:34, VirtualQuery) |
| `RT/src/gfx/nvn/nvn_tex_edit.cpp:74-80` `match_guarded` | `h.match(...)` via pointer (#3) | yes |
| `RT/src/gfx/nvn/nvn_tex_edit.cpp:82-88` `prepare_guarded` | `prepare_texture` (`nvn_texdata.cpp:557`, other TU, #8) | yes |
| `RT/src/gfx/nvn/nvn_texprep.cpp:86-93` `prepare_guarded` | `prepare_texture` (#8) | yes |
| `RT/src/gfx/nvn/nvn_texprep.cpp:96-106` `hash_guarded` | `hash_bytes` (`nvn_texdata.cpp:392`), `texture_hash_virtual` (`nvn_texture_registry.cpp:268`) (#8) | yes |
| `RT/src/core/cheats.cpp:130-147` `safe_read` | **no `__try` here** (the summary was wrong): `is_mapped` / VirtualQuery check, then a plain `memcpy` at :144 | n/a: check-then-read, races only with an unmap between the check and :144 |
| `xc1de/src/features/mem_partitions.cpp:42` (0066) | already ReadProcessMemory | n/a; its comments :9 and :40 overstate ("__try is not honoured in this DLL's build") |

Out of scope: `recomp/oracle/ka/ka_host.cpp:91`, `recomp/oracle/difftest/host.cpp:132` (oracle tools, not the DLL; difftest calls
`t->fn`, shape #3).

## Fix
Proposal (for xc1de-feature; no flag change, follows the pattern of `RT/tests/test_memory.cpp:34-55`):
1. New `nxrt::mem::guarded_copy(void* dst, const void* src, size_t n) -> bool` (declared in `RT/include/nxrt/memory.h` or a new
   `nxrt/guarded.h`, defined in a new `RT/src/mem/guarded.cpp`): the copy lives in a `__declspec(noinline)` callee
   (`copy_raw(dst, src, n)` calling memcpy), and the exported function wraps only that call in
   `__try { copy_raw(...); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }`. No C++ objects in it.
   Unlike ReadProcessMemory it still goes through the VEHs, so lazy heap pages commit (`memory.cpp:265`) and write-watch
   guarded/read-only pages are handled (`write_watch.cpp:361`) before the `__except` would see anything; and it costs a memcpy,
   not a syscall (tt_game :40 comment: WriteProcessMemory is tens of ms for a guest heap address).
2. `RT/src/testtools/tt_game.cpp:40-45`: `return nxrt::mem::guarded_copy(reinterpret_cast<void*>(addr), in, n);`.
3. `RT/src/testtools/tt_game.cpp:178-180`: body becomes `(void)nxrt::mem::guarded_copy(...)` (or drop the local and call it).
4. `RT/src/diag/stackwalk.cpp:35`: optional, read the return address with `guarded_copy(&c.Rip, (void*)c.Rsp, 8)` and break on
   false; the rest of the `__try` stays (it is effective).
5. `RT/src/core/cheats.cpp:144`: optional hardening, `if (!nxrt::mem::guarded_copy(&tmp, (void*)addr, width)) return false;`
   (keeps the is_mapped / VirtualQuery check in front).
6. `RT/src/gfx/nvn/nvn_tex_edit.cpp:74-88`, `RT/src/gfx/nvn/nvn_texprep.cpp:86-106`: no change; add a one-line comment at each
   that the fault must stay inside the called function (shape #3/#8), so no one inlines a load into the `__try`.
7. `xc1de/src/features/mem_partitions.cpp:9` and `:40`: correct the comments (a `__try` with an intrinsic memcpy has no handler;
   a fault inside a called function is caught). Keeping ReadProcessMemory there is fine (it is outside the game's hot path).
8. Optional, `tools/ci/check.ps1`: reject `__try` within 2 lines before `memcpy`/`memmove` or a `*reinterpret_cast<` in
   `third_party/fefw-recomp/runtime/src` and `xc1de/src`.
9. `RT/MODIFICATIONS.md` entry.

Rejected alternative: `/EHa` for the runtime (catches all shapes, #1-#9 [measured]) changes code generation in every runtime TU
with C++ EH (destructors on hardware faults, fewer optimisations around try regions) for the sake of two dev-tool sites; not
measured for performance, and the lifted code is compiled separately anyway. Per-TU `/EHa` on `guarded.cpp` alone would also work
and is an acceptable variant of step 1.

Original brief: investigate first (xc1de-investigator): which of the two causes (toolchain flags of build-dll, e.g. clang targeting -gnu vs -msvc;
or the VEH in RT/src/mem/memory.cpp heap_fault / the crash reporter not returning EXCEPTION_CONTINUE_SEARCH for foreign AVs). A unit
test that reads an unmapped page inside `__try` settles it in seconds. Then either make the guards work (one shared
`nxrt::mem::guarded_read/copy` helper, with the test) or replace them with ReadProcessMemory / VirtualQuery-based reads, as 0066 did.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->
Proposed: runtime unit test `RT/tests/test_guarded.cpp` (or cases in `test_memory.cpp`), built with the runtime's real flags:
`guarded_copy` from a `MEM_RESERVE` page returns false; to a `PAGE_READONLY` page returns false; a normal copy returns true and
copies; the bytes count edge (n = 0) returns true. Before the fix the same test written against the old shape
(`__try { memcpy }`) ends the test process with 0xC0000005 (scratch variant #1, measured above); after it, all pass. No game run
is needed; tt_game's @poke can be smoke-checked with any existing tt script that pokes.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-15 21:08: new
- 2026-12-15 21:08: status new -> triaged
- 2026-12-15 23:41: status triaged -> in-progress; branch  -> feature/seh-guards
- 2026-12-15 23:59: investigated (xc1de-investigator, no game run): toolchain, not VEH. clang-cl /EHsc has synchronous SEH only:
  a fault in the `__try` body (memcpy intrinsic, direct load) is not caught; a fault inside a called function is. Measured with a
  9-variant scratch test (/EHsc, ThinLTO, /EHa, with and without VEHs). Inert guards: tt_game.cpp:40 and :179 only; stackwalk,
  nvn_tex_edit, nvn_texprep work; cheats safe_read has no `__try`. Fix proposed: `nxrt::mem::guarded_copy` (noinline callee in
  `__try`) + unit test. Next: xc1de-feature.
- 2026-12-16 00:05: implemented (xc1de-feature); build ok, check.ps1 ok, smoke PASS; status -> fix-ready
- 2026-12-15 23:57: status in-progress -> fix-ready
- 2026-12-17 15:07: status fix-ready -> verifying
