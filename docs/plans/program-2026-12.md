# Program: verification, accuracy, headless testing, speed, settings, upstream (2026-12-23)

Approved by the user on 2026-12-23. The work is in the issues; this page holds the findings behind it, the order, and what is not in one issue. Nothing is posted, pushed or
installed without a separate yes. Last updated 2026-12-24.

**Next session, start here:** 0135 (vines in Satorl Marsh, user report with a save), then 0117 and 0007 (same scene in Lichii and in ours; scenes and references), then the table in order.
State of the machine, the installed build and the open branches: [../handoff/2026-12-24.md](../handoff/2026-12-24.md).

## Findings behind it

- **No automatic check looks at the picture.** The black lines on the title screen passed the build, the smoke run and the log checks; the user found them.
- **We mostly compare with ourselves:** dev against dev, or our native code against our own translated code.
- **One PC hides problems.** Upstream measured our PR #18 costing 4 to 5 fps on an RTX 2000 Ada; the RTX 4090 here sat at the 60 fps cap.
- **Bookkeeping lags and is large:** eight issues still said `fix-ready` five days after their merge; 419 of 690 non-merge commits touch only docs.
- **Good and kept:** sandboxed runs, save fixtures, the reverse-engineering notes, byte-for-byte checks of native functions.
- **Settings were not checked against the picture:** saved graphics settings never reached the game and reflections did nothing (0115).
- What other projects do and what we take over: [sibling-projects-2026-12.md](sibling-projects-2026-12.md).

## Order

| # | Work | Issue | State |
|---|---|---|---|
| 1 | Merge upstream 0.0.4 | 0114 | installed 2026-12-24 (dev 7dcdf92), verifying |
| 2 | Every graphics option checked against the picture | 0115 | installed; reflections confirmed by the user in Satorl Marsh; a saved setting after a restart is still to be tried. Light shafts, cloud shadows: 0134 |
| 3 | Film fix as the next upstream PR (upstream #27) | 0027 | posted as [PR #32](https://github.com/MorpheusCode117/xc1de-ns2-recomp/pull/32); answer review comments from worktree `pr-film` |
| 4 | Headless runs proven, then the default | 0116 | merged, the default; one run with the monitors off is open |
| 4b | Runs that need a window go on a temporary virtual display | 0127 | done; two small points in 0133 |
| 5 | Scripted scenes, approved pictures, `compare.py` | 0007 | tools exist; repeatable runs, scenes and references open |
| 6 | The same scenes on upstream main and a PR branch | 0067 | after 5 |
| 7 | Films against an ffmpeg decode | 0008 | open; an exact pass or fail |
| 8 | Lichii as a second renderer | 0117 | runs the game, muted, with pictures; same-scene comparisons are next |
| 9 | Original ARM code in Unicorn against ours | 0122 | open; pose blend and grass first |
| 10 | Finished speed-ups on by default, one batch with OBS closed | 0113 | needs the user |
| 11 | Grass range as one setting | 0056 | open |
| 12 | Debug settings behind debug mode; Experimental section | 0125, 0126 | open |
| 13 | Merge script and stale-status check | 0124, 0128 | open |
| 14 | Remaining upstream PRs, one or two at a time | [upstream-pr-texts.md](upstream-pr-texts.md) | after 6 |
| 15 | Profile a battle and Tephra Cave; three stutter fixes from Longshot | 0132, 0130 | needs a Tephra Cave save |
| 16 | Translator prototype | 0123 | after 9 |
| later | Recorded graphics commands replayed offline | 0131 | after 5 |

## Speed: what to do and what to leave

- At 120 fps this PC has about 2.5 ms spare per frame, and in town no game function outside the job-wait loop costs over 0.37 ms (0106). More one-off rewrites mainly help weaker processors.
- What pays off, in this order: the finished speed-ups (0113), the translator (0123: every function, every device), the main thread's 5 ms of job polling (0053, 0065), then the threaded
  renderer (0051, 0081, 0083). The last two matter most on 4 cores and on the Steam Deck.
- No more rewrites before 0132. No `-O3` and no profile-guided builds: no reliable gain here (0079) or in sibling projects.

## Rules agreed with it

- An issue without a visible effect closes on a passing check (docs/ISSUES.md rule 7).
- A bug fix is two commits where it can be: a test that fails, then the fix. A speed claim needs alternating A/B/A/B runs.
- Before calling a slower run a regression, run the old build on the same display and settings.
- Lichii ranks differences for review and never decides pass or fail: it has open bugs of its own here. Footage of a Switch 2 is the last resort.
- Player settings are listed only after an on/off picture check, in the launcher and the F1 menu alike.
- Native functions, memory tracking and job waits are never in a menu: on by default with an off switch for one release, then the switch goes.
- Costly options go into an Experimental section, off by default, each with its cost; after a crash the one changed last is switched off.
- Tests are muted, Lichii too. Runs that need the virtual display are done in one batch.

## Upstream

State: four of our PRs are merged (#16, #18, #19, #22), #32 is open. Their main was 2de47f0 (0.0.4) and is merged into dev. 12 prepared branches conflict only in the change log. One or two
PRs open at a time, each rebuilt on their current main, with the results of 0067 and a list of what was not tested.

1. Test and crash-report fixes: their CI can then run the 47 graphics test groups that crash today.
2. Speed: helper headers (84-88 to 116 fps), then direct imports (about 91 to 114), both measured at a 120 fps cap.
3. Removal of the XC2 code, then the split of `xc1de_boot.cpp`: the owner agreed to both on 2026-12-15 in their issue #14. Agree the order with open PR #30, which edits the same file.
4. 90/120 fps as an option, then smooth menus.
5. Graphics options: shadows, F1 options, then draw and grass distance (players have to rebuild the game for that one). **Rebuild this branch from 0115 first**: it still has the dead options.
6. Native functions, one PR each, with the accuracy proof.
7. Ask in an issue first: threaded renderer, dev panel, debug mode. Our issue files, agents and dev scripts stay local.

## Needed from the user

- Turn bloom off, quit, start again: is it still off (0115)?
- A save in Tephra Cave (0132, 0038). A battle needs none: the test starts one from a field save, since the game cannot save in a battle.
- One sandbox run while the monitors are off (0116); one sitting with OBS and GameSentenceMiner closed (0113).
- Decisions: the smaller-code build option `XC1DE_ZIG_LEAN` (0079; 2 to 3 % less processor time, within the noise, and poorer profiles), closing 0019, and 0089 as a duplicate of 0073.
