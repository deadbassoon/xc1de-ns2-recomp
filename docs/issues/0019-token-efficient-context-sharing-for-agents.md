---
id: 0019
title: Token-efficient context sharing for agents
type: chore
status: fix-ready
severity: S2
area: tooling
found_in:
branch: feature/agent-cost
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
Every agent starts cold and re-derives context; that is the main cost of the pipeline. Find out where the tokens go and
settle the cheapest way to give an agent exactly the context it needs. User request 2026-12-11: "figure out the most
token-efficient method of sharing and utilizing context (if there is one)".

## Repro
Measured with `py -3 tools\dev\agent-cost.py` (transcripts under ~/.claude/projects; numbers and tool names only).
Session 69eb1e1f (the first agent waves, 2026-12-11). in/cc/cr/out in tokens; eq = in + 1.25 cc + 0.1 cr + 5 out
(list-price ratios); rd = Read/Grep/Glob calls, sh = Bash/PowerShell calls; wall includes rate-limit pauses.
| Agent | cc | cr | out | turns | rd | sh | eq |
|---|---|---|---|---|---|---|---|
| main (21 prompts) | 728k | 34.6M | 169k | 159 | 13 | 81 | 5.2M |
| 0005 dev panel (2 legs) | 828k | 39.5M | 178k | 218 | 9 | 198 | 5.9M |
| 0002 runtime config | 589k | 19.2M | 87k | 104 | 7 | 94 | 3.1M |
| 0001 dead probes | 288k | 18.1M | 59k | 88 | 13 | 79 | 2.5M |
| 0003 split boot | 139k | 3.0M | 20k | 29 | 7 | 23 | 0.58M |
| /code-review medium (4 runs) | 111-213k | 2.0-3.2M | 13-26k | 24-33 | 0-5 | 23-31 | 0.43-0.62M |
| Explore (4 runs) | 80-216k | 0.9-7.3M | 13-37k | 18-54 | 0-35 | 16-49 | 0.26-1.2M |
Older main sessions: 19-116M cache reads each (650 turns for the longest, 1940 min).

## Expected / Actual
- Expected: an agent spends its tokens on the change, not on finding its way.
- Actual: unknown split; first guess is that exploration (reading big files, re-surveying what the brief or an
  earlier agent already knew) dominates.

## Evidence
Verdicts on the hypotheses (numbers above; 'rd' undercounts exploring because agents cat/grep through the shell):
- Token mix: cache reads are 94-99% of all input tokens in every agent and ~66% of cost-equivalent; output ~15%,
  cache creation ~17%, fresh input ~0. So cost = turns x average context (agents run 105-210k context per turn; an
  Explore agent ~80k). Reads before the first edit are tiny in number (0-5 Read/Grep calls; the exploring is shell
  calls), so "exploration dominates" is not supported: Explore agents cost 0.3-1.2M, implementers 2.5-5.9M.
- H1 briefs with pointers: not measurable yet (no A/B); keep, free. To test.
- H2 resume vs respawn: 0005 (2 legs) cost 5.9M eq, the most expensive agent, at 181k context per turn against 104k
  for the short fresh 0003. Resumed context is re-read on every later turn, so a long-lived agent gets steadily more
  expensive per turn. Supports: do not stretch an agent; hand off through the issue file at ~100 turns. Whether a
  fresh agent is cheaper overall (re-reading cost) is to test.
- H3 small files / map docs: to test (needs the 0003 split first).
- H4 digested evidence: to test; shell output volume is the likely lever (context growth), not measured per call yet.
- H5 model per task: Sonnet 5.5 agent for this issue ran 5 turns for 0.1M so far; real comparison needs a same-size
  mechanical issue on both models. To test. Review level by risk is free.
- H6 stable prefix: 91-98% cache hit already on every agent, so the prefix already caches; only keep it short.
- H7 thin main: the main session is as costly as the biggest agent (5.2M eq; 34.6M cr over 159 turns). Older sessions
  with 650 turns reached 116M cache reads. Supports: split sessions at wave boundaries.

## Root cause
The cost is the number of turns times the context carried on each, not the reading of files: every turn re-reads
the whole context (cache read, 94-99% of tokens). Long-lived agents and the long main session are the expensive parts.

## Fix
Done in this leg: steps 1 and 3 (`tools/dev/agent-cost.py`; the "Token economy" section of CLAUDE.md, matching edits in
`.claude/agents/xc1de-feature.md`, `xc1de-investigator.md` and `.claude/skills/dispatch/SKILL.md`). Step 2 (A/B waves
for model per task, map docs, log digest, resume vs respawn) stays open: mark "to test" above; rerun
`agent-cost.py --all` after two waves and compare eq per issue.
1. Instrument: record per agent the tokens, tool calls, and how many were reads/greps before the first edit (from the
   transcript JSONL under ~/.claude/projects). Write `tools/dev/agent-cost.py` that prints that table for a session.
2. Run the next two waves with the measurements; try 3 (map doc for xc1de/src after 0003), 4 (log digest) and 5 (a
   cheaper model on one mechanical issue) as A/B.
3. Write the result into CLAUDE.md / the agent definitions as rules (with the numbers), and close this issue.

## Regression check
This leg: `py -3 tools\dev\agent-cost.py --all` and `--json` run on the 10 existing sessions without error (table
above). Tier 0: `tools\ci\check.ps1`.
`agent-cost.py` on later sessions: tokens per issue of similar size trend down; no quality regression (review findings
per branch).

## Diagnostics added
`tools/dev/agent-cost.py` (permanent).

## Verify steps
1. Run `py -3 tools\dev\agent-cost.py` and check it matches your sense of which agents were expensive.
2. Read the measured table and the rules that came out of it; decide which to adopt.

## History
- 2026-12-11 14:19: new
- 2026-12-11 14:21: severity S3 -> S2
- 2026-12-11 14:21: status triaged -> in-progress; branch  -> feature/agent-cost
- 2026-12-11 14:23: status in-progress -> fix-ready
- 2026-12-17: Issue review: fix-ready since 2026-12-11, 97 commits unmerged on feature/agent-cost; its findings are already in CLAUDE.md's token section. Decide: merge or wontfix (user).
