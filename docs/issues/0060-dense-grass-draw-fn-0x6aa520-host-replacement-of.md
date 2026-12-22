---
id: 0060
title: Dense grass draw fn 0x6aa520: host replacement of its per-instance loop
type: feature
status: resolved
severity: S3
area: fps
found_in: dev@477f590
branch: feature/grass-draw-native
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
From 0057's investigation (feature/grass-pool, issue 0057 Evidence): fn 0x6aa520, the dense grass group's per-frame draw,
computes sinf/cosf/sqrt per visible instance on the frame builder (guest-83): ~1.0 ms/frame at the console radius 50, 2.3 ms at 75
(today's x1.5), 5.0 ms at 100 (run 20261214-121254), ~45 % of the game thread at radius 100. A host (native) version of the inner
loop would cut the frame builder at every grass setting and is what makes a ring past 1.5x (0057/0056) affordable.

## Repro
1.

## Expected / Actual
- Expected: the loop 3-5x faster natively, bit-exact (or within a stated float tolerance) with the lifted version.
- Actual: lifted code, ~1 ms at x1.

## Evidence
0057's issue file on feature/grass-pool (Evidence, the cost table). **Reconcile first**: issue 0054 (frame builder survey, merged)
found no lifted function above 1.6 % / 0.14 ms of guest-83 in perf_rotate (film-0027). Either fn 0x6aa520's cost depends on the
scene (grass on screen) or it is spread over callees/inlined helpers the survey counted apart; settle it with the sampler before
writing code.

### Step 1: reconciled with 0054 (xc1de-feature, 2026-12-14 night; existing profiles, no new run)
Inclusive samples of `f_71006aa520` on guest-83 per window, from the folded sampler profiles both issues used:

| profile | scene | window | fn 0x6aa520 incl. / all samples | ms per frame |
|---|---|---|---|---|
| 0054 `frame-builder-survey\a120.folded` (perf_rotate.tt, film-0027 slot 1: commercial district at night, x1) | town, little grass | t160 | 34 / 4970 (0.7 %) | 0.06 |
| 0037 `grass-ring-2\runs\20261214-121652` (walk_grass.tt, slot 2: grass field by day, x1, radius 50) | grass field | walk | 1221 / 10990 (11.1 %; 26 % of busy 4745) | 1.0 |
| 0037 `...-124757` (same, x8 d=1.5, radius 75) | grass field | walk | 2770 / 11170 (24.8 %; 41 % of busy 6777) | 2.1-2.3 |

Both are right: **the cost follows the grass in view**. 0054's survey scene has almost none (the function is 0.06 ms there, under its
1.6 % line); in a grass field the one function is a quarter of the frame builder at x1 and two fifths at x1.5. Nothing is spread over
callees: of the 2272 inclusive samples of run 121652 (all windows) 1880 are the function's own lifted code, 340 `host_import`
(sinf / cosf / sqrtf), 51 `f_7100675bb0`. So a replacement is worth it where grass is on screen and does nothing for perf_rotate.

Two facts the brief did not have [read in code]:
- fn 0x6aa520 is reached by direct calls only (`bl` at 0x6a0170 and a tail `b` at 0x6a04ac, both in fn 0x6a00c0, itself direct from
  0x69f75c): `fn_register` cannot wrap it. It needs **`entryhook 71006aa520` in `xc1de/sites/sites-main.txt` and a re-lift of main**
  (Set up, once), as 0037's chunk decompressors did. On an exe without the site the hook never fires and the lifted code runs.
- It is 2088 instructions: four loops (list x4 or list x5, each with the list unsplit or split over 32 buckets when bit 2 of
  u16 [x1+0x22] is set), seven inlined copies of the per-instance body. The whole function is replaced, not one loop.
Test exe for this branch: the install's lift with the one hook line added to `c_001a.cpp`, compiled and linked with setup's flags
(`F:\Games\XB\work\measure\grass-draw\build.py` -> `xc1de_boot.exe` there; run with `agent-run.ps1 -Exe`).

## Root cause
Not a defect: lifted code cost (0057). Per call (one a frame) the lifted function takes 0.77-1.06 ms for 5100-6900 instances at the
console's ring and 1.95-2.55 ms for 11200-15300 at x1.5 (measured by the A/B key below): ~150 ns an instance, because every float
operation goes through the guest register file with the console's NaN rules and sinf / cosf are the guest's own lifted functions.
A correction to the brief and to step 1's table: of the function's four loops only one runs in Colony 9's grass. Every call has a
split stream region (bit 2 of u16 [L+0x22]) and **all instances are in list 2 (x5), none in list 1 (x4)**: list 2 is not "the fading
cells" but every visible cell, and its loop carries the fade state machine (per instance: fade in while the distance to the camera is
inside the cell's radius, out otherwise; fully faded-in instances of an opaque cell go to the front of their bucket, fading ones to
the back with their alpha in the tag).

## Fix
`xc1de/src/features/grass_draw.{h,cpp}` (new feature module; nothing in gfx_ns2.cpp / fx_arena.cpp touched), installed from `boot.cpp`.
- An entry hook on main+0x6aa520 replaces the call **whole** when the region is split and list 1 holds no instance: the head (writer
  aligned, the 0x80-byte header, 16 buckets laid out, L's four arrays compacted), list 2's loop with the fade state machine, and the
  flag at the end. Any other call (unsplit, instances in list 1, an empty group) runs the lifted function untouched.
- Same operations in the same order, fused (`fma`) exactly where the game's code has fmadd / fmla / fmls, file compiled with
  `fp contract(off)`. sin / cos come from a 256-entry table filled on the first call by the guest's own sinf / cosf (the angle is a hash
  with 256 values), so no tolerance is needed: **bit for bit** for inputs without NaNs (NaN payloads are not reproduced; the grass
  data has none). It writes no byte the lifted code does not write.
- Two passes (review round 1): pass 1 writes nothing and computes every instance's fade step and record (`features/grass_draw_rules.h`
  `classify`), counted per bucket; if a bucket would get more records than the caller's A + B, or any record at all with A = B = 0
  (`fits`), or the global object / axis pointer is null or unmapped, the call is left to the lifted function. Pass 2 stores and writes.
  The lifted function has neither check (it loads the bucket pointers from its stack at 0x6abd40 / 0x6abdec whether or not
  0x6aa6ac / 0x6aa6e8 stored them, and never compares the cursors); fn 0x675bb0 is a plain getter (adrp; add; ldr x0, [x8]; ret).
- Armed only if the function's code hashes to the known build (FNV-1a over its 0x2084 bytes), its imports are lifted functions and
  the processor has FMA. `[xc1de] native_grass_draw` (default 1) turns it off.
- **Needs `entryhook 71006aa520` in `xc1de/sites/sites-main.txt` (added) and a re-lift of main**: the function is reached by direct
  calls only. On an exe without the site (today's install) the hook never fires, the log has no `grass draw: first call` line, and
  the game runs as before. The user gets the gain after Set up re-lifts main (as for 0037's chunk hooks).

Measured (A/B key, both versions timed on the same input, per call = per frame; 4K reference ini, 116 fps, walk_grass.tt):
| | instances a call | lifted | host | |
|---|---|---|---|---|
| x1 (run `20261214-230201`) | 5100-6900 | 0.77-1.06 ms | 0.054-0.074 ms | 14x |
| x1.5 (run `20261214-225449`) | 11200-15300 | 1.95-2.55 ms | 0.13-0.18 ms | 14x |
The frame rate does not show it at the 120 cap on this machine (116.0 fps with and without, runs `-231524` / `-232842`: the render
thread and the cap limit there); it is frame-builder time, which matters on 4 cores (0054) and for a ring past 1.5x (0057: radius 100
was 5 ms of this function, now ~0.35 ms by the same ratio [derived, not run]).

Open / not done:
- At x1.5 about 0.6 calls a frame are not the replaced case (5216 of 14418 calls in run `-225449`; 0 at x1) and run lifted. Which case
  (an empty group, unsplit, or instances in list 1) and what they cost was not measured; if it is a real group, the list-1 / unsplit
  loops are the same record code and could follow.
- Gaur Plain and other maps: not run (no fixture). The A/B key is the tool.

## Regression check
`tests/tt/grass_draw_0060_check.py <run dir>` on a run of `walk_grass.tt` (fixture film-0027) with `-DebugMode -Set
xc1de.fps=120,xc1de.grass_draw_ab=1[,xc1de.grass_distance=1.5] -Exe F:\Games\XB\work\measure\grass-draw\xc1de_boot.exe`: PASS = hook
fired, >= 5000 calls and >= 10 M instances compared, front and back records both seen, 0 calls differ. All runs: reference ini,
sandbox `F:\Games\XB\work\sandbox\grass-draw-native\runs\<stamp>`, agent-run PASS, `mpfmap/ma0101` loaded, 116 fps.
- After, x1 (`-Set xc1de.fps=120, xc1de.grass_draw_ab=1`, debug.enabled=1), `20261214-230201`: **PASS**: 9204 calls, 52.0 M
  instances, 34.6 M front + 1.81 M back records, 0 calls differ.
- After, x1.5 (the same + `xc1de.grass_distance=1.5`), `20261214-225449`: **PASS**: 9202 calls compared, 114 M instances, 88.7 M
  front + 2.81 M back records, 0 calls differ.
- Before: `20261214-222757` (the first version, which replaced only list 1: it compared 8395 calls with 0 instances of its own, the
  finding above): **FAIL** (nothing of the kind compared); `20261214-232842` (`native_grass_draw=0`, no A/B): **FAIL** (nothing compared).
- The compare covers everything the function writes: L (0x30 bytes) and its four arrays, the writer, the call's stream region, and
  every list-2 cell with its instances (the fade values).
- Shot pair `end.png` of `-231524` (host) and `-232842` (off): mean abs difference 11.9 / 29 % of pixels over 16, inside the difference
  of two identical runs (13.3 / 33 %: wind and clouds differ from run to run), grass looks the same; the byte compare is the proof.
- Smoke (install's exe, no hook site, 60 s, reference ini, no -Set): `20261215-024302` PASS, 0 errors, 116.0 fps; the module arms and the
  hook never fires (lifted code, as today).

- **Review round 1 (2026-12-15), after the fixes**, DLL at 04d8e85, same commands: x1.5 `20261215-030204` **PASS** (9201 calls, 114 M
  instances, 88.7 M front + 2.81 M back, 0 differ; lifted 2.0-2.4 ms, host 0.16-0.19 ms a call); x1 `20261215-031254` **PASS** (9206
  calls, 52.2 M instances, 34.7 M front + 1.81 M back, 0 differ; lifted 0.80-1.0 ms, host 0.068-0.083 ms). The plan pass costs the host
  version ~15 %: 12x instead of 14x. No call was refused by the bound and none ran lifted only in either run (the 5216 "other" calls
  of run `-225449` did not recur: not explained).
- Unit test `xc1de/tests/grass_draw_rules_test.cpp` (target `xc1de_grass_draw_rules_test`, ctest `xc1de_grass_draw_rules`): the fade
  step (in, out, snap, crossing 0, NaNs) and the bucket bound (a bucket that was not laid out, one record too many, no wrap). Passed
  (build\rt, with `xc1de_fx_arena_rules`: 2 of 2). It has no "before": the bound did not exist before this round.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->
- `[xc1de] grass_draw_ab` (debug key, promoted: `kDebugKeys`, `config/key-docs.tsv`, MODIFICATIONS.md): the per-call A/B compare and
  timing, `grass draw ab:` once a second. Kept: it is the regression check and the tool for other maps.
- `[xc1de] native_grass_draw` (setting, default 1).
- Outside the repo: `F:\Games\XB\work\measure\grass-draw\` (`build.py`, the test exe with the hook site, 124 MB): delete once the
  install's exe is re-lifted with the site.

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1. Re-lift main once (Set up, so the exe gets `entryhook 71006aa520`), install, start the game.
2. Load a save in Colony 9's grass (e.g. the outskirts towards the shore), walk and turn for a minute: the grass looks and fades in
   at the ring's edge exactly as before, nothing flickers or goes missing.
3. In `nxrt.log`: one line `grass draw: first call of main+0x6aa520 through its entry hook`. (Without it the exe has no hook site
   and nothing changed.)
4. Optional, F10 HUD in the grass field with grass x1.5: the frame builder's time is ~2 ms lower than with
   `[xc1de] native_grass_draw = 0`.

## History
- 2026-12-14 22:10: new
- 2026-12-14 (main session): filed from 0057's findings; next: fix (xc1de-feature on Fable, tonight's grant), reconcile with 0054 first.
- 2026-12-14 22:10: status new -> triaged
- 2026-12-14 22:10: status triaged -> in-progress; branch  -> feature/grass-draw-native
- 2026-12-14 (xc1de-feature): step 1 reconciled (cost follows grass in view; 0.06 ms in 0054's town scene, 1-2.3 ms in the field).
  The function needs a new entry hook site (direct calls only). First version replaced list 1 only: the A/B run showed list 1 is
  empty and list 2 carries everything; rewritten to replace the split list-2 case whole. A/B: 0 differences at x1 and x1.5, 14x.
- 2026-12-15 02:55: status in-progress -> fix-ready
- 2026-12-15 (review round 1, main session): 3 important findings in `grass_draw.cpp`, status back to in-progress:
  1. the list-2 loop writes through `front[b]` / `back[b]` of the instance's hashed bucket without checking the head laid that bucket
     out (A = B = 0: null pointers, slot 0's counters) when an instance's class differs from the caller's counts;
  2. no bound on the records per bucket (front cursor against back cursor / A + B): extra records overwrite the next bucket or stream;
  3. `[main+0xc0fd10]` and the axis pointer are dereferenced without a null check (the game reads the first through fn 0x675bb0).
  Fix each, keep the A/B compare passing, add a unit test of the classify / bound logic if possible.
- 2026-12-15 02:59: status fix-ready -> in-progress
- 2026-12-15 (xc1de-feature, review round 1 fixed at 04d8e85): (1) + (2) a plan pass before any write: each instance classified, the
  records counted per bucket and checked against the caller's A + B (`rules::fits`; a bucket not laid out has A + B = 0), lifted on any
  mismatch; the lifted code itself is unchecked on both (addresses in Fix). (3) null and `is_mapped` checks on [main+0xc0fd10] and the
  axis pointer, lifted otherwise; 0x675bb0 is a plain getter. Unit test of classify / fits added; A/B rerun at x1 and x1.5: 0 differ.
- 2026-12-15 04:10: status in-progress -> fix-ready
- 2026-12-17 15:07: status fix-ready -> verifying
- 2026-12-21 16:28: status verifying -> resolved
- 2026-12-21 (main session): verified by the user on the installed build 3a56b98 (re-lifted 2026-12-18 22:09), sessions play-1797660752 (1.6 h) and play-1797705721 (4.3 h): no error lines, no crash or freeze, 115 fps median at 120; the user saw nothing wrong in the visual steps. `grass draw: first call of main+0x6aa520 through its entry hook` in both sessions; grass as before. Resolved. `F:\Games\XB\work\measure\grass-draw\` (133 MB) is no longer needed now that the install's exe has the site.
- 2026-12-21 (main session): `F:\Games\XB\work\measure\grass-draw\` deleted at the user's go.
