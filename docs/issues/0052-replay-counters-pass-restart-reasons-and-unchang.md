---
id: 0052
title: Replay counters: pass-restart reasons and unchanged-input set-cache hits (0047 diagnostics, before items 4 and 7)
type: chore
status: resolved
severity: S3
area: fps
found_in: dev@55194a0
branch: feature/replay-counters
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
0047 "Diagnostics wanted" 1 and 3 (read `docs/issues/0047-performance-survey-ranked-speed-ups-for-weaker-h.md`): under `[nvn] replay_stats`, count render passes per frame with the
reason each one ends/restarts (target change, read-only depth, feedback loop, clear, barrier, ...), and set-cache hits whose inputs
did not change. These decide 0047 items 4 (pass restarts, up to -0.5 ms) and 7 (skip unchanged set rebuilds, ~-0.3 ms).
Part of the 4-core track (user, 2026-12-14: focus on 4-core CPUs, which also helps 120 fps; Steam Deck later, the user has one). Measure on the 4-core stand-in (4 pinned cores, also the non-V-cache CCD) as well as unpinned; 0047 "Survey findings, leg 2" has the method and scratch scripts.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence

## Root cause
Not a defect: diagnostics.

## Fix
xc1de-feature: counters only (no behaviour change), cheap enough to leave on with replay_stats; one rstats line per period.
Then a run (perf_rotate, film-0027, 120 fps) and the numbers in the issue, with a recommendation for items 4 and 7.

## Regression check
Unit test `RT/tests/gfx/test_nvn_replay_stats.cpp` (group gfx_nvn_replay_stats, 2 cases: passed; built by hand with clang-cl /MT against the main checkout's nxrt.lib). The rstats lines are in the run log of `F:\Games\XB\work\sandbox\replay-counters\runs\20261214-162516` (PASS, errors 0).
A unit test of the counting where possible; the rstats line present in a run log; perf unchanged with replay_stats off.

## Diagnostics added
No new key: four more `nvn.rstats` lines under the existing `[nvn] replay_stats` (debug key): `passes/frame` (starts by the first thing that differed from the open pass, draws-per-pass histogram), `pass ends #1-6` (the six callers, fn:line, that ended the most passes; `to a new pass` = ensure_pass/prepare_textures), `set builds/frame` (cache hit/miss split by whether the key equals the layout's last build). Code: `RT/src/gfx/nvn/nvn_replay_stats.h`, hooks in `nvn_replay.cpp` (`end_pass` takes `__builtin_FUNCTION/LINE`; every count is behind `rs_on()`, i.e. the 1-in-16 sampled frames). They stay (promoted, same key).
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
None for the user (diagnostics only, debug mode): with `[debug] enabled = 1` and `[nvn] replay_stats = 600` the log has `passes/frame`, `pass ends` and `set builds/frame` lines.

## History
- 2026-12-14 14:38: new
- 2026-12-14 (main session): filed (4-core track); after 0049 and 0050 (same files: nvn_replay.cpp).
- 2026-12-14 14:38: status new -> triaged
- 2026-12-14 16:05: status triaged -> in-progress; branch  -> feature/replay-counters
- 2026-12-14 16:40 (xc1de-feature): counters done, committed (ad37ff4). Run A (unpinned, perf_rotate, film-0027, 120 fps; settings off default besides the reference ini: debug.enabled=1, nvn.replay_stats=600, sched.render_place=3, all -Set) PASS, runs\20261214-162516, 114.7 mean fps in the worst window. Measured turns, ~1800 draws/frame, sampled 1/16 frames: replay 4.2-5.3 ms/frame; **passes/frame 32.5** (23.2 started with no pass open, 9.3 by a target change, depth read-only 0.1, the rest 0); draws per pass: 0:2.6, 1:23.2, 2-3:3.8, 4-15:2.4, 16+:0.6 (so ~70% of passes hold ONE draw). Enders: run_list:8410 11.6/frame (5.2 draws each), ensure_pass target change 9.4 (2.7 each), run_list:8290 5.5 (1 draw), run_list:8386 3.8 (1 draw), earlyz_mask_rebuild:4869 0.8, prepare_textures:2625 0.6. Set builds 164/frame: hit with the layout's last inputs 54 (33%), hit other 18, miss with same inputs 6, miss 87 (note these are per-sampled-build; the sets/frame 2662 line counts all). Reading: pass restarts (item 4) are 32 per frame, 23 of them one-draw passes opened after something else closed the pass (run_list:8290/8386/8410 callers: look there first); a reorder/merge target of ~20 fewer passes is plausible. Item 7: a third of set builds repeat the previous build of the same layout (skippable resolve+hash), ~54 of 164 builds.
- 2026-12-14 16:45: run B (`sched.host_cpus=ff000` on top of run A's settings; PASS, runs\20261214-163134, mean 116.0 fps, 1% low 102.4): the runtime logged `using processors ff000 of ffffff`, but my process-affinity watcher did not apply (pin.txt empty), so this is NOT a pinned-CCD measurement, only console cores placed on the frequency CCD. Replay 4.4 ms/frame at 1787 draws; counters the same as run A (passes 31.2/frame, 22.3 one-draw; set builds 159: 52 hit+same). A truly pinned 4-core run is still open (needs a working affinity watcher: filter the process by the sandbox path; Get-CimInstance ExecutablePath was probably null).
- **Recommendation.** Item 4: the biggest pass ender is `run_list:8410` = Op::Barrier ending the pass (10.9/frame, ~5 draws each) because `[nvn] barrier_keeps_pass` is off (the flag already exists, default false: "Off until a run shows it is safe"); next the target changes in ensure_pass (9.4/frame, 2.7 draws), and two one-draw enders: `run_list:8290` (occlusion-counter report, 5/frame) and `run_list:8386` (framebuffer-feedback copy, 3.8/frame). Test barrier_keeps_pass=1 first (a flag, no code) and compare passes/frame and replay ms: up to ~11 of 32 passes. Item 7: worth doing: a third of set builds (52-54 of ~160/frame) repeat their layout's last inputs; skipping their resolve+hash is a decent part of the 15 % build_set share, less than the survey's 0.3 ms only if ~half are really cheap, so measure after.
- Left: a pinned 4-core run; perf with replay_stats off vs on (sampling unchanged, 1-in-16). Status set to fix-ready (diagnostics only; no user Verify beyond none).
- 2026-12-14 16:38: status in-progress -> fix-ready
- 2026-12-14 16:41: status fix-ready -> in-progress
- 2026-12-14 16:45 (main session): review round 1: the new counters count only on sampled frames (rs_on, 1 in 16) but were divided by every present, so all 0052 numbers above are ~16x low (31 passes/frame is really ~500, matching 0047's trace; barrier enders ~175/frame). Fixed in the report (per sampled frame, spf = 1/frames); built, check ok, not yet run. Next (paused for the night at the user's request): rerun run A (unpinned, render_place=3) and a real pinned 4-core run (an affinity mask on the process, not sched.host_cpus), rewrite the numbers and the recommendation, then back to fix-ready.
- 2026-12-14 22:05 (xc1de-feature): **corrected numbers (supersede the 16:40-16:45 entries, which were 16x low).** DLL at b53a2c8, perf_rotate, film-0027, 120 fps. Settings off default besides the reference ini: `debug.enabled=1`, `nvn.replay_stats=600`, `sched.render_place=3` (all -Set). Run A unpinned: `runs\20261214-215507` PASS, errors 0, 116.0 fps (10 s window), 1% low 96.6. Run B pinned: `runs\20261214-215815` PASS, errors 0, 113.7 fps / 1% low 83.8; process affinity 0xFF000 (processors 12-19: 4 cores with SMT, the non-V-cache CCD) set by a watcher after the run started, read back `1044480`; the runtime's console cores then sit on those processors, and `render_place=3` (mask 3) matched none of them so the render thread was unplaced. Sampled frames, measured turns (~1850 draws/frame):

| | unpinned | pinned 4 cores |
|---|---|---|
| replay ms/frame | 4.81 | **7.77** (draw setup 5.30, rest 2.13) |
| passes/frame | 530 | 530 |
| of them one-draw / 0-draw / 2-3 / 4-15 / 16+ | 376 / 43 / 63 / 39 / 9.5 | 377 / 43 / 62 / 39 / 9.5 |
| started: no pass open / target change / depth read-only | 378 / 151 / 1 | 377 / 152 / 1 |
| set builds/frame | 2690 | 2685 |
| hit, same inputs as the layout's last build | 877 (33%) | 881 (33%) |
| hit other inputs / miss same / miss | 292 / 92 / 1430 | 290 / 91 / 1422 |

Pass enders (per frame, draws per pass): `run_list:8412` Op::Barrier 192 (5.1), `ensure_pass` target change 152 (2.9), `run_list:8292` occlusion-counter report 88 (1.0), `run_list:8388` feedback copy 62 (1.0), `earlyz_mask_rebuild` 14 (0), `prepare_textures:2627` 10 (1.0). The counts match 0047's trace (~500 passes) and `sets/frame` 2662; they are the same on both CPUs, only the cost per pass differs.
- **Recommendation (final).** Item 4: yes, worth it. ~530 passes/frame, 71% hold one draw, and 0047 priced ensure_pass at ~1.0 ms (0.21 of it the device-fault checkpoint per pass) on the fast CCD, so about 2x that on the 4-core stand-in. Order: (a) `barrier_keeps_pass=1`, a flag that already exists (default off): removes up to 192 of 530 passes (the Barrier ender); measure passes/frame and replay ms, and check for artifacts since the flag is "off until safe". (b) the two one-draw enders: occlusion-counter report (88) and feedback copy (62): 150 passes; look at whether they need to end the pass at all. (c) the 152 target changes (2.9 draws each) are real pass boundaries; only reordering the game's passes would cut them: not cheap. (d) independent of any of that: the per-pass checkpoint string/map cost. Item 7: yes: 877 of 2690 builds (33%) re-resolve and re-hash inputs identical to the layout's previous build, plus 92 more that miss with the same inputs; `build_set` is 15% of the render thread, so a skip of the one third saves roughly 5% of it (~0.3 ms, as 0047 estimated), more on the 4-core where the replay is 7.8 ms. A skip needs a cheap "nothing bound changed since the last build" test, i.e. dirty flags on the binding state, not a hash.
- Not done: replay_stats off versus on perf (unchanged 1-in-16 sampling, so cost is as before). Status back to fix-ready.
- 2026-12-14 22:02: status in-progress -> fix-ready
- 2026-12-14 22:03: status fix-ready -> resolved
- 2026-12-14 (main session): merged (diagnostics only); resolved. Item 4 -> 0058, item 7 -> 0059.
