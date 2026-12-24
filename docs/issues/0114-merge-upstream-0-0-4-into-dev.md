---
id: 0114
title: Merge upstream 0.0.4 into dev
type: chore
status: verifying
severity: S3
area: runtime
found_in: dev@3a56b98
branch: feature/upstream-004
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
Upstream released 0.0.4 (2de47f0): dev is 8 commits behind. Merge it into dev.

## Repro
1. `git log dev..origin/main` listed 8 commits.

## Expected / Actual
- Expected: dev contains upstream 0.0.4 and keeps our changes.
- Actual (before): 8 commits behind.

## Evidence
- `git merge-tree`: two conflicts, `temporal_dlss.cpp` (member list) and `xc1de/src/xc1de_boot.cpp` (deleted on dev, changed by our own #18).

## Root cause
Not a defect: a routine merge.

## Fix
Merge of origin/main 2de47f0 (e26ecd5), two conflicts resolved: the member list in `temporal_dlss.cpp` keeps both sides; `xc1de_boot.cpp` stays deleted, its change was our own #18.
Review (2026-12-23): no change of ours lost or doubled. Its four findings are upstream behaviour, not merge mistakes: films that change from the
hardware to the CPU decoder (issue 0120), the preload pack after a hand-run cache tool (issue 0121), and DLSS that now keeps running when the card is
out of video memory (4dc20f6: upstream revised its own earlier note, `MODIFICATIONS.md` "NOT changed", so we follow it).

## Regression check
- Unit tests 171 of 171 on the branch. `perf_rotate` on film-0027, headless: PASS, 60.0 fps, no hitch over twice the median (run upstream-004 20261223-121134).
- Speed against the build installed before (3a56b98; user's settings, grass x4, 120 fps, same display): grass field 115 to 116 against 116 fps, Gaur Plain cutscene 115.5 to 116.0 on both,
  pictures of the grass alike. Four earlier runs of 2026-12-24 (090205, 090625, 091014, 091056) showed 60 fps and do not count: the user's 60 Hz TV had been switched on by Windows (0127).
- First session on it (user, 2026-12-24): no error line in the log after 9 minutes, presented 1% low 114 fps.

## Diagnostics added
None.

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1. Films, DLSS and the launcher's Play button behave as before; the button prompts show Y / plus on the Xbox and PlayStation tabs (#26).

## History
- 2026-12-23 10:40: new
- 2026-12-23 10:43: status new -> in-progress; type bug -> chore; area  -> runtime; branch  -> feature/upstream-004
- 2026-12-23 12:25: status in-progress -> fix-ready
- 2026-12-24 10:04: status fix-ready -> verifying
- 2026-12-24: installed as dev 7dcdf92 at 10:03; Set up ran at 10:07.
