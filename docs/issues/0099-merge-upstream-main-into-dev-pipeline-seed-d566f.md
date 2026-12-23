---
id: 0099
title: Merge upstream main into dev: pipeline seed (d566fdf) and the two merged upstream PRs
type: chore
status: resolved
severity: S4
area: setup
found_in: dev@76f238b
branch: feature/upstream-merge-2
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
From the upstream scan of 2026-12-17 (docs/plans/upstream-scan-2026-12-17.md, section B4). The user asked (2026-12-17) for each to be confirmed
first and implemented only where it benefits XC1DE.

`git log main..origin/main`: `d566fdf` (ships `config/pipeline_keys.seed` so a new install prewarms the opening and first
areas), `56773aa` (PR #16: locked rung inside 16:9) and `5b7e938` (PR #17: prompt style for a Bluetooth Switch pad). None
are in dev. Also in MorpheusCode117/xc3-ns2-recomp, not in ours: `dd2b43b` `[nvn] live_translate` (missing shaders
translated during play; upstream xc1de #5 "Reyn has no face" is that class), `3363b3e` `[nvn] pipe_skip`, `5da8a2a`
(small effect textures stay 1x when the scene is scaled).

Next action (confirm, then fix):
1. Fast-forward `main` to origin/main, merge into dev on a branch (docs/plans/upstream-realign.md for the method);
   resolve conflicts, build, smoke.
2. Confirm each xc3 item's benefit before porting: does our log ever show a missing translated shader (live_translate),
   and would 5da8a2a change anything at our render scale 3? File what is worth it as its own issue.

**Round 2 (2026-12-18 afternoon): upstream moved again.** `main` fast-forwarded to origin/main `d23ee0c`; `dev..main` = 5 commits:
- `4b9eea8` DLSS model K in Performance with native-size input (#19) = our `pr/dlss-native-input-preset` (87e1ab6) as merged upstream.
- `172eb3d` uniform blocks read from the pool at GPU time when mirror_capture is off (#22) = our `pr/snapshot-uniform-slack` (84857bb),
  issue 0073. dev already has this fix in its own (earlier, larger) form: keep dev's behaviour; take upstream's test
  (`tests/gfx/test_nvn_snap_rules.cpp`, `nvn_snap_rules.h`) only if it builds and passes against dev's code, otherwise note why not.
- `4f8ab45` (upstream's own) fall back to the built-in upscaler when no DLSS mode takes the render size (`temporal_dlss.cpp`, overlaps
  dev's 0068 DLAA-viewport change: check that both behaviours survive).
- `ac53797` (upstream's own, #9) keep the language named in nxrt.ini after Set up and outside the launcher: `tools/setup/xc1de_setup.py`,
  `config/keys.tsv`, CONFIG.md and `xc1de/src/xc1de_boot.cpp`, which on dev is `xc1de/src/boot.cpp` + `features/`: port the hunk there.
- `d23ee0c` docs/MODS.md (mods and re-translations), QUICKSTART line.

Next action: on `feature/upstream-merge-2`, `git merge main` (method: docs/plans/upstream-realign.md, as round 1 / 27ffc52); resolve
conflicts (MODIFICATIONS.md rows: keep both); build, check.ps1, RT unit tests, one agent-run smoke; note in 0073 that upstream
merged #22 and in 0068 that #19 merged. Out of bounds: no push, no change to `main` or the `pr/*` branches, no behaviour change
beyond what the five commits bring.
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
- 2026-12-17: filed from the upstream scan, triaged (confirm before implementing)
- 2026-12-17: Issue review: do first among the upstream items: dev is 686 commits ahead of origin/main and 3 behind; upstream #16 (rung inside top 16:9 rung) overlaps 0017 / 0035, check on merge.
- 2026-12-17 (main session): step 1 done on feature/upstream-merge (ab3a7b9): main fast-forwarded to origin/main d566fdf and merged;
  conflicts: test_nvn_texgpu.cpp (comments, dev's kept), MODIFICATIONS.md (rows), prompts_live.h. PR #16 was already in dev (issue
  0031; nvn_gpu_texture.cpp merged with no change). PR #17's name fallback (Pro Controller / Joy-Con typed Other -> Switch) is applied
  where dev reads each pad's kind (`prompts::pad_kind_with_name`, features/input.cpp), so the icons and the confirm swap follow it;
  its list-by-index fix does not apply (dev passes the active pad's kind). d566fdf's pipeline seed: tools/tests 6 passed.
  Step 2: live_translate: no. Our only missing shaders are two run-time compute blocks the translator rejects (filed as 0104),
  not blocks absent from the cache, so translating during play would not help. `pipe_skip` and 5da8a2a (small effect textures stay
  1x) not evaluated tonight: they need xc3's commits read first; left open here.
- 2026-12-17 (main session): merged into dev (27ffc52) after review: the one finding (a failed pipeline seed write stopped setup; upstream code) fixed with a test (offer upstream). Smoke PASS (run upstream-merge 20261217-213403). Open here: `pipe_skip` and 5da8a2a.
- 2026-12-18 night (main session): the two xc3 extras read (gh api on MorpheusCode117/xc3-ns2-recomp).
  - `3363b3e` pipe_skip: xc3's gpl_async skipped a draw whose shader parts were still compiling whatever its target, so a one-shot
    bake / render-to-texture could be lost; pipe_skip = recent (default) allows the skip only when every target of the pass was drawn
    in the last 2 frames or is a main target, else the draw compiles at once (~260 lines, nvn_gpl/nvn_pipeline/nvn_replay).
    **Ours has the old behaviour** (nvn_pipeline.cpp ~1418: `if (pending && !later) return VK_NULL_HANDLE`). The user's play logs
    (`libraries ahead: ... draws deferred N for M parts`, F:\Games\XB\work\logs): 0 in 10 of the last 12 sessions, **24 for 22 parts**
    (play-1797578681) and **48 for 23** (play-1797573820), 1-2 draws at a time from 150 s to 66 min (new areas' pipelines). Sandbox
    runs (warm cache) show 0. Which targets those draws had is not logged: a probe naming them decides whether to port. New issue.
  - `5da8a2a`: `[gfx] render_scale_min_width` default 0 -> 330 (xc3's 320x180 AO masks scaled 1.5x drew lines on rock). Ours is
    still 0; XC1's scale is 2x (integer). To settle with a screenshot diff of 0 vs 330 in Colony 9.
- 2026-12-18 00:55 (main session): **pipe_skip ported** as issue 0105 (merged b3291e3): cold-cache runs showed 7 skipped draws lost for
  good, among them a toon-ramp bake at boot; `[nvn] pipe_skip = recent` (default) compiles those at the draw. **5da8a2a not ported**:
  XC1's scene scale is 3.000 (`nvn.tex: render scale 3.000`), an integer, and the user has reported no lines on rock; xc3's lines came
  from 1.5x scaling of its 320x180 AO masks. Nothing of 0099 left but the user's install.
- 2026-12-18 16:10 (main session): round 2: main fast-forwarded to d23ee0c (5 new upstream commits, two are our PRs #19 / #22 merged); next action in the Summary.
- 2026-12-18 15:18: status triaged -> in-progress; branch  -> feature/upstream-merge-2
- 2026-12-18 (main session): round 2 reviewed and merged into dev (8beae6a). Review nits, not fixed (the fallback never triggered in the user's last 25 play logs: no out-of-range DLSS input): on the return to DLSS after fallback frames the history is not reset (a possible one-frame ghost), and a live `[dlss] preset` change made during fallback frames is consumed without set_options. Verify: the language check (`[system] language` = a non-English name in nxrt.ini, xc1de_boot.exe started without the launcher: the log names that language); DLSS play as usual.
- 2026-12-18 15:24: status in-progress -> fix-ready
- 2026-12-23 10:43: status fix-ready -> verifying
- 2026-12-23: resolved by the main session (rule 7): merge without an effect of its own; dev passed unit tests and smoke runs since, last with upstream 0.0.4 on top (0114).
- 2026-12-23 12:25: status verifying -> resolved
