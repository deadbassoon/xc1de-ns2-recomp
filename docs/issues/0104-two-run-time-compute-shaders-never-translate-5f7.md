---
id: 0104
title: Two run-time compute shaders never translate (5f722ce1044057c7, be38679c314933f6): program not linked every session
type: bug
status: new
severity: S3
area: gfx
found_in: dev@c8c6679
branch:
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
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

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
