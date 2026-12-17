---
id: 0101
title: Translator: Optimizer.RemoveNode drops the sources of an atomic/call with an unused result (NS1 xc3 patch 0002)
type: bug
status: wontfix
severity: S4
area: gfx
found_in: dev@76f238b
branch: feature/translator-removenode
plan: docs/plans/upstream-scan-2026-12-17.md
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
From the upstream scan of 2026-12-17 (docs/plans/upstream-scan-2026-12-17.md, section A6). The user asked (2026-12-17) for each to be confirmed
first and implemented only where it benefits XC1DE.

oakosb `bab9a7a` ports the Switch 1 xc3-recomp translator patch 0002: `Optimizer.RemoveNode` must not strip the sources of
a side-effecting call/atomic whose result is unused. Ours has no such guard (tools/shaders/harness/translator/
ampere-no-bindless-to-array.patch). We have xc2 #15's `CanPropagate` and an equivalent of 0006 (`spirv_init_outputs`).

Next action (confirm, then fix):
1. Confirm without re-translating the cache: does any XC1DE shader have an atomic or call with an unused result? (Scan
   the guest shader binaries / translator IR dump in a scratch copy; never write into F:\Games\XB\shader_cache.)
2. If any: port the guard; new translations only (the cache is append-only), decide with the user how affected entries are
   replaced. If none: wontfix with the scan.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence
Confirm leg, 2026-12-17 (no build, no game run; scripts ran on a scratch copy of `F:\Games\XB\shader_cache\spirv`, since deleted).

- [read in code] The trigger, in Ryubing `a82350bb77` (our pin, `tools/shaders/scripts/setup_ryujinx.ps1:10`),
  `Translation/Optimizations/Optimizer.cs`: the DCE loop always propagates and removes a `Copy` (l.97-104). `RemoveNode`
  (l.363-391) then walks into the producer of any source whose use list drops to 0, **including a side-effecting
  producer that stays in the block** (`HasSideEffects`, l.398-419: atomics, `Call`, `ImageAtomic`), and strips that
  producer's own sources from their use lists. Their producers then count as unused and the next pass deletes them.
  So the trigger is an ATOM/ATOMS/call whose result is copied to a register that is never read. RED and ATOMS with RZ
  have no consumer to remove, so they never trigger it. Outcome: the atomic/call keeps a source local that nothing
  assigns. `StructuredProgram` declares it as a Function variable, and the SPIR-V does an `OpLoad` from an `OpVariable
  Function` that is never `OpStore`d, feeding the atomic/call operand.
- [measured] The cache holds every shader of the game (11,828 `.spv`, all `ok` in `results.tsv`: 8,820 fragment, 2,975
  vertex, 31 compute, 2 geometry; the setup extracts every RomFS shader block, docs/QUICKSTART.md:33). Contents:
  - Atomics: 56 in all. 20 are in compute shaders (IAdd 10, UMin 5, UMax 5; `054f553e1d7ef456`, `1fd6000ed6f4ff6f`,
    `3e7d0667ea55d061`, `5c57fca9dae422c8`, `abe6718246912a06`, `c974e4c41217d291`), 35 are fragment `AtomicOr`
    and 1 is a vertex IAdd (`c7e9dcdd2d0e7302`).
  - `OpFunctionCall`: 2,128 in all (compute 661, fragment 1,464, vertex 3).
- [measured] Precondition (the result is not used): the result of every call and of every fragment and vertex atomic
  is consumed. 11 compute atomics have an unused result (UMin/UMax, plus one IAdd): the result is stored into a
  variable that is never loaded.
- [measured] Symptom (a source with no definition):
  - No Function variable in any of the 11,828 shaders is loaded without ever being stored. A backward slice from every
    atomic/call operand through loads, stores and arithmetic finds 0 tainted operands.
  - Spot check, `054f553e1d7ef456` (spirv-dis):
    - The `OpAtomicUMin`/`OpAtomicUMax` act on Workgroup memory at constant indices 1026/1025.
    - Their values are a subgroup shuffle + UMin/UMax select of %304/%380/%240/%316/%234, and each of those is stored
      once. This is a shared-memory reduction whose result the shader ignores (ATOMS with RZ), not the trigger.
- Upstream reference: oakosb/xc3-ns2-recomp `bab9a7a`, `ampere-no-bindless-to-array.patch` +17: wraps
  `nodes.Enqueue(src.AsgOp)` in `if (!HasSideEffects(src.AsgOp))`. Read with `gh`; nothing copied.

## Root cause
The translator bug is real in our translator ([read in code]: `RemoveNode` has no `HasSideEffects` guard;
`tools/shaders/harness/translator/ampere-no-bindless-to-array.patch` patches only the BindlessToArray hunk). **XC1DE
does not hit it** [measured]: no shader in the full 11,828-shader cache has an atomic or call that lost a source. The
11 atomics with unused results come from RED/ATOMS-with-RZ, which never enter `RemoveNode`'s queue.

## Fix
None needed for XC1DE: wontfix with the scan above.

If the guard is ported later (hygiene for the shared runtime), do it like this:
- Change: append the upstream hunk to `third_party/fefw-recomp/tools/shaders/harness/translator/ampere-no-bindless-to-array.patch`
  (after its line 18: `Optimizer.cs` `RemoveNode`, Ryubing l.384, enqueue the producer only when
  `!HasSideEffects(src.AsgOp)`). No csproj change: `Optimizer.cs` is already patched and compiled from the patched copy.
- Expected output: by this scan it changes no XC1DE translation. Check that with a re-translation of the 6 compute
  shaders listed above plus `c7e9dcdd2d0e7302` into a scratch folder, `cmp` against the cache: they must be identical.
- Cache: the cache is append-only (docs/INVARIANTS.md section 2). If any entry ever differed, re-translate only those
  hashes into a scratch folder, `spirv-val` them, then replace exactly those `<hash>.spv` files (and their
  `results.tsv` rows). Never rebuild or delete the folder. Here that set is empty, so nothing would be replaced.

## Regression check
Not applicable (no code change). The scan is a static SPIR-V check: no Function variable may be loaded without ever being
stored, and no atomic/call operand may slice back to one. It can be rerun after any translator change (scripts
described above, about 40 lines of Python over the `.spv` words).
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-17: filed from the upstream scan, triaged (confirm before implementing)
- 2026-12-17 10:17: status triaged -> in-progress; branch  -> feature/translator-removenode
- 2026-12-17: confirm leg (investigator): full-cache SPIR-V scan, 0 atomics/calls with a dropped source; 11 unused-result compute atomics are RED/ATOMS-RZ, not the trigger. Recommend wontfix.
- 2026-12-17 10:24: status in-progress -> wontfix
