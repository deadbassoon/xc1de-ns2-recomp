---
id: 0138
title: Scene buffer as float16: the rest of the sky's bands, in SDR and HDR
type: feature
status: new
severity: S4
area: gfx
found_in: dev@7dcdf92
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
After 0136 faint bands remain in smooth skies: steps of about one to two codes of 255. They come from the linear scene buffer (t279, and t280 bound with it), which is R11G11B10F like the tone-map target was. Row 3 of the table in 0136.

## Repro
1.

## Expected / Actual
- Expected: no visible steps, SDR and HDR.
- Actual (dev 360ca93): blue step 1.39 to 1.41 codes in SDR, 1.69 to 1.76 in HDR (goal 1.6, missed in HDR).

## Evidence
- 0136, Evidence 4 and 5: computed offline, with the scene buffer in float16 as well the error falls from about 1.0 to 0.2 codes.
- Cost, not measured: 66 MB at 4K, every blended scene draw at twice the size.
- Risks: new pipeline variants (first-use stutter); alpha must read as 1 (`tex_promoted_packed`, `packed_alpha_one` from 0136); every user of the buffer's NVN format.

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix
1. Behind a key, off by default; measure GPU time with `perf_rotate.tt` at 4K, nothing else building or running.
2. Default on only if the cost is small; the user decides otherwise.

## Regression check
`sky_banding_0136_check.py` with the limit 0.7 for SDR and HDR (0136, Regression check).
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-24 21:09: new
