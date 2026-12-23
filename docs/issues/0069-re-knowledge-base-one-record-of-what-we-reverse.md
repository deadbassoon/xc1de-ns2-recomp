---
id: 0069
title: RE knowledge base: one record of what we reverse engineered (docs/re pages + a symbols table that names lifted functions in logs and dumps)
type: chore
status: resolved
severity: S3
area: tooling
found_in: dev@19a74e9
branch: feature/re-knowledge-base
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
User, 2026-12-15: keep a record of what we reverse engineer, to aid later work and avoid repeat research. Today the knowledge is
scattered: issue Evidence sections (0026, 0027, 0032, 0035, 0037, 0057, 0060, 0064 and 0066 each hold 13-51 addresses), feature-file
header comments (fx_arena.cpp, gfx_ns2.cpp, framerate.cpp, grass_draw.cpp, ...) and `xc1de/sites/*.txt`. The names sidecar
(`tools/build/guest-symbols.ps1` -> `xc1de_boot.names`) carries only the dynsym names, so most of main shows as `f_71006aa520` in
thread dumps, profiles and logs. Finding a known function means grepping closed issues, and agents re-derive facts (0064's leg 1
re-read X's layout that 0057 had already recorded).

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence

## Root cause
Not a defect: knowledge scattered over closed issues, feature comments and `sites/*.txt`, and a names sidecar with only dynsym names. Design note: the knowledge base below.
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
Proposed (main session; addresses, names and descriptions only, no game bytes: INVARIANTS.md allows them, as for the sites files):
1. `docs/re/`: one page per subsystem (app/component model and job queue, memory/heaps (0066), renderer/fx arena/instance stream
   (0037, 0064), grass and foliage (0032, 0037, 0057, 0060, 0064), framerate/limiter (0053 and earlier), film/media (0027), shaders
   and NVN state, input, saves, ...). Each fact has an address, a name, what it does, struct offsets, a confidence (read in code /
   measured / guess) and the issue that established it. Layout and conventions in `docs/re/README.md`.
2. `xc1de/re/symbols.tsv` (address, name, kind fn/global/vtable, one-line note, issue): merged into the names sidecar by
   `guest-symbols.ps1` (ours beside dynsym, ours win when both exist), so thread dumps, the profiler and crash reports name our
   functions. A check in `tools/ci/check.ps1`: sorted, unique, well-formed, each address inside main's range.
3. Backfill: harvest the existing issue Evidence sections and feature comments into (1) and (2) (mechanical; an agent per
   subsystem or one agent with a list), deduplicating and marking conflicts.
4. Keep it current: docs/ISSUES.md's definition of done and the investigator/feature agent instructions gain "a confirmed
   address or layout goes into docs/re + symbols.tsv in the same branch". Briefs point at docs/re pages before the lift.

## Regression check
`tools/ci/check.ps1` section 7 (symbols.tsv well-formed, sorted, unique, inside main; every docs/re page linked from its README).
Before: the section did not exist (a malformed or unsorted symbols.tsv passed unnoticed); after: ok on the committed table, and a line
appended out of order fails (`FAIL: symbols.tsv:118: 0x7100000010 is not above the line before`, checked by hand, then reverted).
Merge test (no game run): `tools\build\guest-symbols.ps1 -LiftDir F:\Games\XB\build\lift -OutFile <scratch>` -> 31321 names, 108 ours;
`f_71006aa520` shows as `grass::DrawDenseGroup`, `0x7100675bb0` as `render::GetRenderer`. Output was written to the scratch dir, not the install.
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
None (no probe, no key). `guest-symbols.ps1` gained an optional `-SymbolsFile` (default `xc1de/re/symbols.tsv`).
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
1. Read `docs/re/README.md` and one page (e.g. `grass.md`): is it what you would look up before asking an agent to re-derive something?
2. After the next `build-release.ps1` / `build.ps1` (rebuilds `xc1de_boot.names`), a thread dump or crash report names `grass::DrawDenseGroup`, `render::XCtor` etc. instead of `f_71006aa520`.

## History
- 2026-12-15 leg 1 (xc1de-feature): infrastructure (README, symbols.tsv 108 lines, guest-symbols.ps1 merge, check.ps1 section 7, ISSUES.md DoD 8, agent files, CLAUDE.md section, one-line pointers in 7 feature files) and pages app-components, renderer-fx-arena, grass, memory-heaps (0066 part-1 copy, marked survey in progress), framerate (limiter, ui lerp, dynres), film-media, misc (pointers).
  Left for a next leg: harvest 0054 (frame builder survey), 0047, 0022 / 0031 / 0068 (DLSS, ladder lock), 0046 / 0061 / 0059 (shadows, samplers, descriptors) into a shaders page; input / prompts / saves / 0011 / 0048 addresses (misc.md only points); sdk / rtld / subsdk names in symbols.tsv (module column exists, check accepts main only); the heap manager's two pointers (`[0xc28798]` vs `[[0xbe6af0]]`) to be reconciled by 0066; refresh `memory-heaps.md` when 0066 lands; a check that a page's `main+0x` addresses exist in the lift (not done). Comment-only changes in feature files, not rebuilt.
- 2026-12-15 20:00: new
- 2026-12-15 20:01: status new -> triaged
- 2026-12-15 20:37: status triaged -> in-progress; branch  -> feature/re-knowledge-base
- 2026-12-15 20:44: status in-progress -> fix-ready
- 2026-12-15 leg 2 (xc1de-feature): symbols.tsv fn rows corrected (0x9a8c30, 0x9b4fc0) and guest-symbols.ps1 warns for non-entry fn rows; merged dev (0066 on dev); memory-heaps.md refreshed from 0066's final Evidence (heap table, per-scene peaks, probe, 0071 / 0070 pointers; the two manager pointers kept side by side); 23 heap/sdk/gfx symbols added (131 rows, lift check clean).
- 2026-12-15 21:16: status fix-ready -> verifying
- 2026-12-23: resolved by the main session (rule 7): the pages and the symbol table are in use and checked by check.ps1; 0115 added a page and nine names.
- 2026-12-23 12:31: status verifying -> resolved
