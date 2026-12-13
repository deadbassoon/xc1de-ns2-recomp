---
name: triage
description: Triage the new issues of the XC1 DE NS2 recomp (dedupe, severity, area, repro, next action) by running the xc1de-triage agent, then summarise. Use when the user says /triage or asks to sort, review or prioritise new issues.
---

# /triage

1. `powershell -File tools\dev\issue.ps1 list -Status new`. If there are none, say so and stop.
2. One or two new issues: triage them inline, following `.claude/agents/xc1de-triage.md` step by step.
   More: launch the `xc1de-triage` agent (Agent tool, `subagent_type: xc1de-triage`) with the list of ids and the
   checkout path, and wait for its table.
3. Read the changed issue files; fix anything that does not meet `docs/ISSUES.md` (a vague repro, a missing next
   action).
4. Commit the issue files and the index on the current branch (plain `git commit`).
5. Show the user one table: id, severity, title, next action. Recommend what to dispatch first (S1 before S2, unblocked
   before blocked) and ask which to start.
