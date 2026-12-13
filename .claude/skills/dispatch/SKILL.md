---
name: dispatch
description: Start work on one issue of the XC1 DE NS2 recomp - create its branch and worktree, mark it in progress, and launch the xc1de-feature or xc1de-investigator agent with the issue file as its brief. Use when the user says /dispatch NNNN or asks to start, hand off or spin off work on an issue.
---

# /dispatch <id>

1. Read the issue. It must be `triaged` (or `reopened`) with a next action; if it is `new`, triage it first. Check
   its dependencies (an issue it says comes "after" must be merged into dev).
2. Pick the topic (short, lower-case, dashes; reuse `branch:` if the issue has one) and the agent:
   `next: investigate` -> `xc1de-investigator`; `next: fix` -> `xc1de-feature`; `needs-info` -> stop and ask the user.
3. Worktree: `powershell -File tools\dev\new-worktree.ps1 <topic>` (or `-Existing` when the branch exists; for an old
   branch behind dev, merge dev into it first). Note the printed path.
4. In the worktree: `powershell -File <worktree>\tools\dev\issue.ps1 set <id> status=in-progress branch=feature/<topic>`
   and commit it there (plain `git commit`), so the issue file travels with the work and comes back with the merge.
5. Launch the agent (Agent tool, `subagent_type` as chosen, run in the background) with a short prompt:
   "Issue: <worktree>\docs\issues\<file>. Worktree: <worktree>. Branch: feature/<topic>. Follow your instructions."
   Add only what the issue does not say (e.g. a constraint the user just gave). Do not paste the conversation.
6. Tell the user in two lines what was started. When the agent reports: read its report and the issue, run
   `/code-review` on the branch, and propose the merge into dev (`git merge --no-ff`) and the install.

Cost rules (issue 0019; measure with `py -3 tools\dev\agent-cost.py`):
- Put file:line pointers and "do not touch" lists in the issue before dispatching; that is the cheapest context.
- xc1de-feature runs on Sonnet (its frontmatter). Pass `model: opus` to the Agent call only when the fix itself still
  needs reverse engineering or design (the issue has no Root cause with file:line), or for the next leg after two
  review rounds of a Sonnet leg still found real bugs. Review-fix legs stay on Sonnet: the findings are the brief.
  xc1de-investigator and xc1de-triage stay on the session model.
- Review level by risk: `/code-review low` for mechanical diffs, `medium` otherwise.
- A review-fix leg goes to the same agent (SendMessage) only if its context is small; past ~100 turns start a fresh one
  from the issue file. Each leg of a long agent re-reads its whole context every turn.
