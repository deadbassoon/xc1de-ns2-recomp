<!-- Status 2026-12-17 (end of session 1 of the review)
DONE: 19 merged fix-ready issues -> verifying; 0086 -> fix-ready (branch feature/rec-a4, parked); cross-link History lines on 31 issues (commit 4c20539);
      32 clean merged worktrees removed.
CORRECTIONS to the text below: the "51 of 54 worktrees clean+merged" figure was wrong (the ancestor test ran in the main checkout); the real count was 36
      candidates, 32 removed. Left on purpose: 11 unmerged, next + upstream-base (reference), 3 dirty (grass-flicker, map-distances-visible, next-perf).
      4 directories could not be deleted (cutscene-glitch, pass-restarts, perf-survey = long paths / locked files, vertex-form-b = in use?); git no longer lists them: delete by hand.
      0012/0013/0014 branches predate the 0028 realign (history rewritten): git cannot say whether they are merged; not "stale", just unknowable by git.
TODO (needs a feature branch): section 3 tooling (new fields, parked status, GROUPS.md, merge-feature.ps1, check.ps1 rules), DEFAULTS.md, archiving the 4 big issues' Evidence,
      group:/upstream: tags on all open issues, plans index. Closures awaiting the user's yes: 0089, 0079, 0014, 0065, 0018, 0019.
-->
# Issue review 2026-12-17: consolidate, align, group, and tighten the process

## Context

75 issues are open (27 closed), 27 plans, 54 worktrees, 4 handoffs in 2 days. Work now outruns the tracking. I read the index, `docs/ISSUES.md`,
the handoffs, the memory's pending-decisions log, the upstream scan, and the summary and last History entry of every open issue, and I
checked branch state with git. Findings below. Nothing is changed yet (plan mode).

User choices (asked): scope = bookkeeping + groups + process docs, closures listed for the user's yes; rule 7 stays user-only, with batched asks.

## 1. Findings

### 1.1 Status drift (largest problem; the index misleads)
- **19 issues are `fix-ready` but already merged into dev and installed (c8c6679)**: 0046, 0050, 0055, 0058, 0060, 0063, 0070, 0072, 0074, 0075, 0076,
  0077, 0078, 0080, 0081, 0082, 0083, 0085, 0091. By ISSUES.md they are `verifying`. The handoff's "status tidy" has been owed since 2026-12-15.
  First step is to confirm each with `git merge-base --is-ancestor <merge> c8c6679`.
- `fix-ready` and genuinely unmerged: 0019 (agent-cost, parked since 2026-12-11), 0028 (upstream-realign). 0086 A4 is `triaged` but its branch
  `feature/rec-a4` has a finished fix (+0.035 ms/frame, thread mode only). It should be `fix-ready`, parked.
- `in-progress` but concluded: 0079 (merged, verdict "keep -O2"; only the `-fomit-frame-pointer` call is open). 0051 is the MT-replay umbrella and legitimately stays open.
- **Stale `branch:` fields.** 0012, 0013 and 0014 point at old branches that git calls unmerged (0012's text says merged, so a squash or integration
  merge broke `git branch --merged`). 0089's branch is merged but its worktree remains. Fix: record `merged_in: <sha>` in the issue at merge time.
- **Stale triage.** 10 issues have sat `triaged` and untouched since 2026-12-11/13 (0004, 0006, 0007, 0008, 0009, 0010, 0018, 0029, 0030, 0043).
  0004 is "after 0003", which resolved long ago, and 0006 waits on 0004. The blockers are stale.
- `verifying` for days: 0016, 0017, 0025, 0042 (user eyes needed since 2026-12-14), 0044 and 0045 (tooling, no in-game check), 0049 (resolvable on item 2 per handoff),
  0053 (waiting on a user trial of `job_wait`), 0064 (user confirmed it works in play), 0066, 0069 (user to judge pages), 0011 (films, DLC movie and mist not tried), 0012.
- 54 worktrees; 51 are clean with HEAD merged into dev. They are noise for `git worktree list` and disk. One stray file sits in the folder: `.claude/worktrees/bd-pr.log`.

### 1.2 Redundancy and overlap
| Cluster | Issues | Finding | Proposed action |
|---|---|---|---|
| Vertex explosions | 0073, 0089, 0090, 0091 | 0089 is the same symptom as 0073. The user saw no explosions on c8c6679 and the cause is the same (form B, barrier_keeps_pass). 0090 and 0091 are tooling spun out of 0089. | 0089 -> `duplicate` of 0073 (user yes). 0090 joins the agent-run group. |
| Shadows | 0087, 0046, 0061 | 0087 (new, S2) is the symptom and its own text says "not assumed the same" as 0046 / 0061. 0061 (forward shaders at shadow_scale 2/4) was split out of 0046. The scan's section C1 (xc2 live CSM, per-cascade bias, depth bias scaled by map size) and C2 (NVIDIA depth bias) have no issue; they are cited in 0087's History only. | 0087 stays the symptom tracker; link 0061 as its first suspect and 0046 as part 1. Add C1/C2 as a checklist in 0087. 0046 goes to `verifying`. |
| Mirror / capture | 0073, 0011, 0093, 0094, 0098, 0097, 0084 | One subsystem (`nvn_gpu_pool.cpp` mirror capture, write-back). 0073 verify step 3(b) says `mirror_gfx_storage_writeback = 1` may bring back 0011's waterfall-mist blink, so the two issues are linked but do not reference each other. | One group; cross-link; one investigator leg confirms 0093/0094/0098 together. |
| Upstream-scan items | 0093-0098, 0099, 0100 | 8 issues, all "confirm first, implement only if it benefits XC1DE", all filed the same day. Each would otherwise cost an agent. | One confirm leg (investigator) writes a verdict per item: implement / wontfix. |
| MT replay | 0051 (plan), 0076, 0078, 0081, 0082, 0083, 0086, 0084 | One plan, a chain of steps A0-A4, all merged except A4. The only open question is the user's default flip (G1). | Group; 0051 is the umbrella; 0084 and 0086 are its tail. |
| Frame-builder / 4-core | 0047 children: 0049, 0050, 0053, 0055, 0058, 0063, 0065, 0074, 0075, 0077, 0079, 0014 | 0014 ("perf next steps") duplicates what 0079 and 0047's children now track. | Split any unconverted 0014 items (host_import fast path, hitches) into issues, then close 0014. |
| Grass / memory | 0056, 0060, 0064, 0066, 0071 | 0071 is "part 2 of 0066, build when a feature needs it". 0056 depends on 0064 and 0066. | One group; 0071 marked `parked`; 0056 stays triaged and blocked-by 0066. |
| agent-run / tt hardening | 0044, 0062, 0090, 0092, 0085, 0043, 0103 | Seven small script bugs, each its own branch and agent today. | One bundle branch `agent-run-hardening` (one agent, one review). |
| Test strategy | 0007, 0008, 0009, 0067, 0091 | 0067 (tiered pre-PR render check) overlaps 0007 (golden images) and 0091 (frame strip). 0008 (film oracle) is also the natural check for 0100 (NVIDIA film garble). | 0067 becomes a tier under 0007; 0008 is linked from 0100. 0009 is parked (no capture card). |
| Diagnostics debt | 0004, 0006, 0010, 0029, 0030 | 0076 (`rec_hash`), 0052, 0091 and `pass_probe` added outputs since 0010 ("consolidate overlapping perf outputs") was filed, so it is more needed. | Group; one chore branch after the perf work settles. |

### 1.3 Contradictions and conflicts to resolve
1. **0053 vs 0065.** 0053 ships `job_wait` / `limiter_wait` default off. 0065 (spin-then-sleep) is held, and its text says it is "likely wontfix" if 0053 holds. One user trial decides both. Record that link.
2. **0055 vs the speed-ups.** 0055 shows a faster builder lowers the 1 % low at 120 fps. 0050 (`ww_hot_cold`), 0075 (`native_blend`) and MT replay all make it faster, and all default flips are deferred. They must be evaluated together under 0055's pacing guard, not one at a time.
3. **Default-flip debt.** Keys merged default-off and awaiting the user: `native_blend`, `replay_backend=thread`, `rec_async_end`, `ww_hot_cold`, `vamm_run_reserve`, `job_wait`, `limiter_wait`, `XC1DE_ZIG_LEAN` (-fomit-frame-pointer). They are scattered over six issues and the memory log. They need one register and one A/B protocol (OBS closed).
4. **0073's open end.** The user decided "comment on upstream #13 and open a PR once part A is confirmed in play with `mirror_capture = 0`", yet the status is `verifying` and the Verify steps still mix parts A, B and optional probes. The user's note that the Event Theater cutscene "ran slower" (100-111 fps, 1 % low) has no issue of its own.
5. **0046 "part 1".** The fix-ready issue implies a part 2 that is really 0061, and 0087 asks whether it is either. The three need one stated relationship.
6. **0099 vs our divergence.** dev is 686 commits ahead of origin/main and 3 commits behind. Upstream #16 (lock the rung inside the top 16:9 rung) overlaps our 0017 and 0035 area, and upstream's 0dd8e91 is already ours (0042). 0099 is S4 but is the cheapest risk reduction: every day without it widens the later PR rebases (0028).
7. **0080 / 0072 are "dry-checked only".** Their real check happens only at the next Set up and install, so they must stay `verifying` until then, not `fix-ready`.

### 1.4 Needs validation (by whom)
- **User eyes:** 0016, 0017, 0025, 0042, 0011 (films, DLC movie, mist), 0012 (graphics options list), 0024 (needs-info: where, F12 DLSS vs Bilinear), 0075 `native_blend` default, 0046 and 0087 (does it show at shadow_scale = 1?), 0073 part A with `mirror_capture = 0`, 0068 (DLSS Load Game).
- **User with OBS/GSM closed (clean fps):** 0038, 0065, 0053 trial, 0055 verdicts, the default-flip matrix, x4 vs x8 grass.
- **Agent, no user needed:** 0018 stick test (or wontfix), the 0093-0098/0100 confirm leg, 0044/0045/0049/0085 resolve on a word from the user, 0103 (also 0092) plus the new flaky `gfx_pacing`.
- **Needs a real run before it counts:** 0072 install note and 0080 Set up (`RE-LIFT NEEDED` line, `-O2` for the build CPU).

### 1.5 Upstream-safe classification (proposal; rule: touches only `third_party/fefw-recomp/runtime` and no game addresses = candidate)
| Class | Issues |
|---|---|
| Candidate now (generic runtime fix, user decided to offer) | 0073 barrier fix + part A (after the user's confirmation, with the comment on #13), 0070 (`guarded_copy` SEH) |
| Candidate after proof / numbers | 0063 push_uniforms + set cache, 0049, 0050, 0058, 0074, 0053 (job wait, if kept), 0085/0091 are local tooling |
| Large design: open an upstream issue first | MT replay (0076-0083, 0086), 0082 (`vk_place`) |
| Local only (game-specific or our workflow) | 0060, 0064, 0075 (game function), 0056, 0066 survey part, 0069, 0072, 0080, 0019, 0006, 0044, 0062, 0090-0092, 0103 |
| Already tracked as upstream work | 0028 (realign + PR texts), 0042 (merged), 0099 (merge back) |
| Port-in from other repos, confirm first | 0093, 0094, 0095, 0096, 0097, 0098, 0100 |

### 1.6 Closure / retirement candidates (each needs the user's yes)
0089 -> duplicate of 0073. 0079 -> resolved after the `-fomit-frame-pointer` decision (move that decision to the register). 0014 -> split then close.
0065 -> wontfix if 0053's trial holds. 0018 -> wontfix if the stick test shows nothing. 0071 -> `parked` (not closed). 0009 and 0013 -> `parked`.
0019 (agent-cost, fix-ready since 2026-12-11) -> merge or wontfix: its findings are already in CLAUDE.md's token section.

## 2. Proposed groups (a new `group:` field; none exists today)

| Group | Members | Gate / next step |
|---|---|---|
| **GFX-VERTEX** capture correctness | 0073, 0089, 0011, 0016 (check), 0084, 0090, 0093, 0094, 0098 | user confirms part A (`mirror_capture = 0`); upstream #13 comment + PR; confirm leg for 0093/0094/0098 |
| **GFX-SHADOW** | 0087, 0046, 0061 (+ scan C1/C2) | user answers "shows at shadow_scale = 1?"; then 0061 or a cascade cause |
| **GFX-GRASS-MEM** | 0056, 0060, 0064, 0066, 0071 | 0064/0066 verify; 0056 when the user wants it |
| **PERF-MT** | 0051, 0076, 0078, 0081, 0082, 0083, 0084, 0086, 0096, 0097 | G1: default flip of `replay_backend` (user) |
| **PERF-BUILDER** (0047 children) | 0049, 0050, 0053, 0055, 0058, 0063, 0065, 0074, 0075, 0077, 0079, 0080, 0014 | the default-flip matrix (OBS closed) |
| **PERF-STALLS** | 0038, 0043, 0062 | OBS-on investigator session (waits on the user) |
| **TOOL-AGENT-RUN** | 0044, 0045, 0062, 0085, 0090, 0091, 0092, 0103 | one bundle branch |
| **TOOL-TEST** | 0007, 0008, 0009, 0067, 0100 | 0007 spike first |
| **TOOL-DIAG** | 0004, 0006, 0010, 0029, 0030 | after PERF-BUILDER settles |
| **UPSTREAM** | 0028, 0042, 0099, 0093-0098, 0100 | 0099 first |
| **SETUP-INSTALL / KB** | 0069, 0072, 0080 | next real install |
| **GFX-MISC** | 0012, 0013, 0017, 0018, 0023, 0024, 0025, 0068 | each its own check |
| **FEATURE-RT** | 0102 | Phase 0 of its plan |

## 3. Process updates (learned from this review)

1. **Status cannot drift.** `tools/ci/check.ps1` gains: fix-ready/in-progress whose branch is an ancestor of dev; `branch:` that does not exist; `triaged` older than 7 days without `parked`; `verifying` with no verify steps. A `merge-feature.ps1` helper (merge --no-ff, `issue.ps1 set status=verifying merged_in=<sha>`, regenerate the index, remove the clean worktree) is the only way code reaches dev. This also fixes the squash/integration-merge blind spot.
2. **New frontmatter** (add to the template, `issue.ps1 set/index`): `group:`, `blocked_by:`, `waiting_on: user|obs-off|install|none`, `merged_in:`, `upstream: local|candidate|after-proof|offered #N|merged`. The index gains Age, Group and Waiting columns and a generated `docs/issues/GROUPS.md` (members, state, next gate). `parked` becomes a status for "valid but waiting on a named condition" (0065, 0071, 0013, 0009, 0086); today those sit in `triaged` and look like unscheduled work.
3. **Defaults register.** `docs/DEFAULTS.md`, generated from `config/keys.tsv` plus an `issue:` and `flip_when:` note per default-off key (the 8 keys above). Rule: a feature merged default-off must name its flip criterion and the A/B in its issue. Flips happen in one batch with one OBS-closed matrix run, not one at a time.
4. **Handoffs become short.** Four overlapping handoffs hold state tables duplicated from the issues. Generate the status table from `issue.ps1 queue`/GROUPS.md; keep the handoff to narrative of at most 30 lines (what ran, what is parked, what is unsafe). Move the 100-line chronology in the memory `pending-user-decisions` to the register plus one pointer line.
5. **Issue size cap.** 0073 is 91 KB, 0064 70 KB, 0037 45 KB, 0046 41 KB; every agent re-reads them each turn (token economy: ~97 % of cost). Rule: Evidence runs and probe tables go to `docs/issues/NNNN/evidence.md`; the issue keeps Summary, Root cause, Fix, Verify and a History of at most ~40 lines. `check.ps1` warns above 40 KB. Archive the existing four big ones in the execution phase.
6. **Batched user verification.** `issue.ps1 queue` emits one checklist per installed commit, split into "needs your eyes" and "reply 'ok' to resolve" (tooling, runtime, no visible change), and caps it at ~8 items per install. Rule 7 stays user-only.
7. **Measurement hygiene is a gate.** `agent-run.ps1` records `obs64 / GameSentenceMiner / heavy-CPU process` in `summary.json` (0043's guard) and marks fps / 1 % low verdicts `contaminated` when they are present; briefs name "OBS-off" as a precondition. Agents never use `find /` (4 hours of one core on 2026-12-16) or cold builds while the user plays.
8. **Dedupe at filing and a weekly sweep.** `issue.ps1 new` prints the open issues whose title/keywords overlap (0089 vs 0073 and 0087 vs 0061 were found late). `/triage --sweep` runs weekly on `triaged`/`parked`/`verifying` older than 7 days and proposes schedule / park / wontfix.
9. **Batch scan-type issues.** A scan that files N "confirm first" issues (0093-0100) gets a parent issue (or group) and one confirm leg; an issue is only created for an item that survives it.
10. **Plans index generated.** `docs/plans/README.md` lists 5 of 27 plans. Generate it from plan frontmatter (`issue`, `state`) and move done plans to `docs/plans/archive/`. Link each plan to its group.
11. **Upstream rhythm.** Merge `origin/main` into dev at each upstream release (0099 now), and keep `docs/plans/upstream-pr-texts.md` as the only place PR drafts live, driven by the `upstream:` field. Each periodic scan ends with "issues filed" and "checked, nothing" lists (the 2026-12-17 scan already does).

## 4. Execution (when approved; this branch of work happens on dev, bookkeeping only)

1. **Verify facts** (read-only): for each of the 19 and each verifying/stale-branch issue, `git merge-base --is-ancestor`, the merge sha, and INSTALLED.txt (c8c6679). Output a table to the user before any write.
2. **Bookkeeping** with `tools\dev\issue.ps1 set` (never hand-edit the generated index): fix-ready -> verifying for the confirmed set; 0086 -> fix-ready (parked); 0079 note; stale `branch:` cleared and `merged_in` filled; cross-links added (0087<->0061<->0046, 0073<->0011<->0089, 0053<->0065, 0100<->0008, 0067->0007, 0071->0066, 0014 split list). Commit on dev with plain `git commit`.
3. **Tooling** (a feature branch `feature/issue-tracking-v2`, one agent, reviewed, merged --no-ff): the new frontmatter, `parked` status, index columns, GROUPS.md, `merge-feature.ps1`, `check.ps1` rules, template and ISSUES.md update, a short CLAUDE.md pointer. Then tag `group:` / `upstream:` on all 75 open issues.
4. **Defaults register + big-issue archive** (same branch or a follow-up): `docs/DEFAULTS.md`; move Evidence of 0073, 0064, 0037, 0046 to sidecar files (no information lost, kept in git).
5. **Worktrees:** `git status` in each of the 51 clean, merged worktrees, then `git worktree remove`; leave the 3 with work (check `builder-pacing`, `rec-a4`, `raytracing`). Never put a junction in a worktree. Delete the stray `bd-pr.log`.
6. **Memory:** replace the chronology in `pending-user-decisions.md` with pointers to DEFAULTS.md and GROUPS.md; add one memory for the process rules in section 3.
7. **Ask the user (one message) for the yes on closures:** 0089, 0079, 0014, 0065, 0018, 0019.

## 5. Verification
- `tools\dev\issue.ps1 index` regenerates cleanly; open counts before/after reconcile (75 open now; expect 74 after 0089 and fewer once 0079/0014 close).
- `tools\ci\check.ps1` passes, and its new status-drift rule fails on a deliberately drifted copy (a regression check for the process fix).
- `git worktree list` shows only worktrees with unmerged work; no data lost (every removed branch's tip is an ancestor of dev).
- Spot-check three moved Evidence sections (0073, 0064, 0046) for byte-equal content against the old files with `git diff --stat` and `rg`.
- No game, install or `F:\Games\XB` writes in any step; no pushes.
