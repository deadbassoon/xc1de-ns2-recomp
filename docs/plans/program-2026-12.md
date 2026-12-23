# Program: verification, accuracy, headless testing, speed, settings, upstream (2026-12-23)

Approved by the user on 2026-12-23. The work is in the issues; this page holds the order and what is not in one of them. Nothing is posted,
pushed or installed without a separate yes.

| # | Work | Issue | State |
|---|---|---|---|
| 1 | Merge upstream 0.0.4 | 0114 | merged, install pending |
| 2 | Every graphics option checked against the picture | 0115 | merged, install pending (needs Set up) |
| 3 | Film fix as the next upstream PR (upstream #27) | 0027 | branch `pr/film-slot-r2`, measured (810 jumps back in 1766 frames, 0 with it); needs a yes to push and post |
| 4 | Headless runs proven, then the default | 0116 | merged, the default; one run with the monitors off is open |
| 5 | Scripted scenes, approved pictures, `compare.py` | 0007 | tools exist; scenes and references open |
| 6 | The same scenes on upstream main and a PR branch | 0067 | after 5 |
| 7 | Films against an ffmpeg decode | 0008 | open |
| 8 | Lichii as a second renderer | 0117 | set up; needs the add-on's original package from the user |
| 9 | Original ARM code in Unicorn against ours | 0122 | open |
| 10 | Finished speed-ups on by default, one batch with OBS closed | 0113 | needs the user |
| 11 | Grass range as one setting | 0056 | open |
| 12 | Debug settings behind debug mode; Experimental section | 0125, 0126 | open |
| 13 | Merge script and stale-status check | 0124 | open |
| 14 | Remaining upstream PRs, one or two at a time | [upstream-pr-texts.md](upstream-pr-texts.md) | after 6 |
| 15 | Translator prototype | 0123 | after 9 |

## Rules agreed with it

- An issue without a visible effect closes on a passing check (docs/ISSUES.md rule 7).
- A bug fix is two commits where it can be: a test that fails, then the fix. A speed claim needs alternating A/B/A/B runs.
- Lichii ranks differences for review and never decides pass or fail: it has open bugs of its own here.
- Player settings are listed only after an on/off picture check. Native functions, memory tracking and job waits are never in a menu.

## Upstream order after the film fix

Test and crash-report fixes; helper headers and direct imports; removal of the XC2 code, then the split of `xc1de_boot.cpp` (agree the order
with open PR #30, which edits the same file); 90/120 fps; smooth menus; graphics options; native functions with their proof. Threaded renderer,
dev panel and debug mode: ask in an issue first. Our issue files, agents and dev scripts stay local.

## Needed from the user

- The path of the original game package (.nup / .nsp), for Lichii (0117).
- One sandbox run while the monitors are off (0116).
- Saves in a battle, in Tephra Cave, and in a place with light shafts or cloud shadows on the console.
