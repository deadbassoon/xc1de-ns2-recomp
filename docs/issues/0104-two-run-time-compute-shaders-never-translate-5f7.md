---
id: 0104
title: Two run-time compute shaders never translate (5f722ce1044057c7, be38679c314933f6): program not linked every session
type: bug
status: resolved
severity: S3
area: gfx
found_in: dev@c8c6679
branch: feature/sured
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
Found 2026-12-17 while confirming 0099 (whether xc3's `[nvn] live_translate` is worth porting). Every play session since at least
2026-12-12 (46 logs in F:\Games\XB\work\logs) logs, once each:
`nvn: nvnProgramSetShaders: no translated shader for block be38679c314933f6; program not linked` and the same for `5f722ce1044057c7`.
Every sandbox run's `missing\` folder holds both (compute, 0x300 code bytes, 0xd8 control; `manifest.tsv`), so the game builds them at
run time (tools/shader/cache/README.md, "What is left over"). The after-exit fill (F:\Games\XB\work\logs\fill-cache.log, 2026-12-17
16:37) planned 207 blocks, all copies of 5f722ce1044057c7 (one per dump, never deduplicated), and the translator rejected all 207
("their hashes are not ones the game requests"; "ERROR: not one shader came out of the translator"); be38679c314933f6 is not in it.
Effect: the compute program is never linked, so its dispatches are skipped in every session. What they compute is unknown (a
visible effect may be missing). live_translate would not help: the translator rejects them, they are not merely absent.

Next action (investigate):
1. Translate both with the harness by hand (`tools/shader/cache/build_cache.py --blocks <sandbox>\missing --cache <scratch>
   --harness ...`, never into F:\Games\XB\shader_cache\spirv until it works) and read why it rejects them; check the hash rule
   (`code_sha1_16` vs the id the game asks for: a block assembled at run time may hash differently from its file slice).
2. Find the dispatches: which program uses them and when (`[nvn]` trace of the compute dispatches with that program) and what
   their output feeds; compare a frame with the Switch 2 footage if it is a visible effect.
3. Tooling: fill-cache should deduplicate the dumps (207 copies of one block) and say once per block that it was rejected.

## Repro
1. Any boot (a 60 s `agent-run.ps1` is enough): the log has `nvnProgramSetShaders: no translated shader for block
   be38679c314933f6; program not linked` and the same for `5f722ce1044057c7`; the box's `missing\` folder receives both.
2. `py -3 tools\shader\cache\build_cache.py --blocks <missing> --cache <scratch> --harness <spirv_harness>`: both rejected
   (`.UNKNOWN_59f: not handled`).

## Expected / Actual
- Expected: both blocks translate, the programs link.
- Actual: the decoder had no entry for opcode 0x59f, so the translator refused both blocks; the programs never linked.

## Evidence
- Both blocks are 48 instructions ending in `0x59f` (SURED) into a 2D image (handles 0xa / 0xc); see History 2026-12-17.
- After the fix (2026-12-18, harness published from feature/sured): both translate and pass `spirv-val --target-env vulkan1.3`.
  GLSL (spirv-cross): `texelFetch` of texture 8 (be38679c also texture 10), the texel's bin among 11 thresholds in cb3, then
  `imageAtomicAdd(img, ivec2(min(bin, 11), 0), 1)`: a 12-bin histogram into an r32i image. The harness's note
  "Unsupported format for texture N: R8G8B8A8Unorm" is the one 35 cached shaders already carry (format unknown at translation).
- Sandbox, dev @ 9cb00c3 with a scratch copy of the cache plus the two shaders (`[nvn] shader_cache` =
  F:\Games\XB\work\sured_cache\spirv): run 20261218-085327, 0 errors, no "no translated shader" line, nothing dumped.
- Who dispatches them: not found. Run 20261218-085905 traced frames 300, 1500, 3000, 5000, 7000, 10000, 12000 and 14000 (title,
  load, Gaur Plain field with perf_rotate): one dispatch per frame, always cs 0794aaf86ae7fd58, never these two (nor a dispatch
  without a shader). The game builds the programs at boot but did not run them in this play; no play log mentions a skipped
  dispatch either. So no visible change is expected from this fix in ordinary play; what it feeds stays open (low value).
- The torn fragment block 38b2e5ca094c662f stays rejected (`.UNKNOWN_600`, one zeroed byte: History 2026-12-17); not a translator gap.

## Root cause
`tools/shaders/ampere/decoder/SassDecoder.Tex.cs`: no `Op12(0x59f, ...)`, so SURED decoded as `UNKNOWN_59f` and the frontend
(`tools/shaders/ampere/frontend/AmpereEmit.cs`) refused the block. SURED is SUATOM (0x593) + 0xc with the same field layout, as in
Mesa NAK (bound SUATOM 0x394 / SURED 0x3a0): an atomic with no result register and no predicate result.

## Fix
feature/sured:
- Decoder `Op12(0x59f, Sured)`: SUATOM's fields, no destination. Emitter `case "SURED"` through `EmitSuatomAmpere(..., reduction:
  true)`: RZ as the result register, no predicate check, no write of Dst.
- Tooling (Next action 3): `build_cache.py` keeps the first manifest row of a hash (`plan ... repeated_rows=N`) and uses manifest
  mode when there are repeats, so the folder's own repeated manifest is not handed to the harness (the 2026-12-17 fill planned 212
  blocks for 4); the runtime's `[nvn] dump_missing` (`nvn_shaders.cpp` `dump_missing_block`) no longer appends a row a previous
  session already wrote.
- `build_cache.py` and `pack.py` no longer leave `results.tsv.bak-before-build` / `<pack>.bak-before-full` in the cache: both write
  a temporary file and rename it over the old one (docs/INVARIANTS.md, no backups in the install).
- Install note: the fix reaches the user's cache by appending the two `.spv` files and their rows to F:\Games\XB\shader_cache\spirv
  (append-only) with the fixed harness, and the install's `app\tools\spirv_harness` should be the fixed one so the after-exit
  fill handles SURED in future blocks.

- Review (/code-review, 4 findings, all fixed): SURED's operation is 3 bits (87..89) and a set bit 90 is refused; an op outside
  NAK's table (0 add .. 8 exchange) is refused instead of becoming an add (SUATOM too); SURED's 81..83 (0 in the game's blocks),
  if a fault predicate, is written false instead of left stale; dump_missing reads the manifest's ids once instead of per block
  (dump_all sends ~11.8k blocks); the fill's rename is retried ~5 s and, for an append, falls back to appending in place, so
  a held results.tsv (scan, running game) cannot leave .spv files without rows (tested: file held open, 6.1 s, +2 rows, no .tmp).

## Regression check
- Translation: `build_cache.py --blocks F:\Games\XB\work\missing --cache <scratch with a copy of results.tsv> --harness <fixed>`:
  before, 0 of the two compute blocks (fill-cache.log 2026-12-17: all rejected); after, `plan blocks=4 repeated_rows=208`, mode
  manifest, translated 4, installed 3, results rows +2 (11829 -> 11831), header unchanged, no `.bak` in the folder.
- Manifest: two 60 s branch runs in one box (sured 20261218-090544, -090646, both PASS, 0 errors): one row per block after each.
  Before (dev box, no fix): 32 rows of each block. After the review fixes: run 20261218-091518 PASS, still 2 rows; translation
  again 3 of 4, all pass spirv-val; unit tests 171/171; check.ps1 ok.
- Not automated as a unit test: the inputs are game shader code, which is not committed.

## Diagnostics added
None (the frame trace and `[nvn] shader_cache` already existed; the comma lists went in as `NXRT_NVN_TRACE_*` variables,
which `agent-run.ps1 -Set` cannot carry).

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1. Boot and load a save: the newest log in F:\Games\XB\work\logs has no `no translated shader for block be38679c314933f6` or
   `5f722ce1044057c7` line, and the session runs as before.

## History
- 2026-12-17 21:32: new
- 2026-12-17 21:33: found_in dev@c8c6679 -> dev@c8c6679
- 2026-12-17 night (main session, reading only while the user plays): **cause found for the two compute blocks.**
  - The fill's harness summary (F:\Games\XB\shader_cache\shader-cache-work\build_cache\out\summary.txt): status `unsupported`,
    `.UNKNOWN_59f: not handled` (both compute blocks) and `.UNKNOWN_600` (a third block, fragment 38b2e5ca094c662f, 1 stage).
  - Both compute blocks are 48 instructions: S2R, TXQ, TLD, some math, then one `0x59f` and EXIT. 0x59f is SURED, the handle form
    of a surface reduction: SUATOM (our 0x593) + 0xc, as NAK's bound SUATOM 0x394 / SURED 0x3a0. Fields with SUATOM's layout:
    Ra = R0 (coordinates), Rb = R2 (value), handle 0xa / 0xc, dim 2D, op (87..90) 0 = ADD, size (73..76) 0 = U32: an atomic add
    into a 2D image after a texture load, the shape of a histogram (luminance / exposure is a guess until the reader is found).
    Bits 81..83 (SUATOM's predicate result, 7 = none, refused otherwise) read 0 in SURED; unused for a reduction.
  - Fix on feature/sured: decoder `Op12(0x59f, Sured)` (SassDecoder.Tex.cs), emitter `case "SURED"` through EmitSuatomAmpere with
    no result (AmpereEmit.cs). Not built yet (the user is playing): next, build the harness, translate both blocks into a scratch
    cache, spirv-val, then the shader-cache append and a sandbox run to see the dispatch run and what reads the image.
  - The fragment block's `0x600` (@0x800) is a FADD R1, R27, c[6][0xb0] whose low byte reads 0x00 instead of 0x21 (same fields and
    high word as the FADD at @0x7a0): one zeroed byte, most likely a torn dump of code the game was still writing (dumped once,
    2026-12-09, F:\Games\XB\work\missing). Not a translator gap; it would resolve itself if the game asks for the intact hash.
- 2026-12-18 morning: harness built (.NET 10 SDK installed); both translate; nothing dispatches them in 8 traced frames;
  fill dedupe, no .bak, review fixes; fix-ready.
- 2026-12-18 09:49: status fix-ready -> verifying
- 2026-12-18 15:00 (main session): verify step checked in the user's play log play-1797632952 (dev @ eb9897d, 22 min, several area loads): 0 `no translated shader` lines (neither block). Log check passes; resolving is the user's.
- 2026-12-18 15:06: status verifying -> resolved
