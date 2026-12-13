---
name: issue
description: File an issue for the XC1 DE NS2 recomp from what the user describes (and optionally a report folder from the dev panel) - writes docs/issues/NNNN-<slug>.md through tools/dev/issue.ps1. Use when the user reports a bug, a wish or a problem seen in game ("/issue the battle HUD stutters", "file this").
---

# /issue

1. From the user's words (and any `F:\Games\XB\work\reports\<stamp>\` folder they name, or the newest one if they say
   "the last report"), work out: a one-line title (what is wrong, where), type (bug/feature/chore), a first severity
   (S1 crash/freeze/softlock/save risk, S2 wrong in normal play, S3 minor, S4 polish) and area.
2. Look at the evidence before writing: the report's `note.txt`, `state.json`, `log-tail.txt` (errors and warnings
   near the end), the screenshot; without a report, the newest `F:\Games\XB\work\logs\play-*.log` if the user says it
   just happened.
3. Create it: `powershell -File tools\dev\issue.ps1 new "<title>" -Type bug -Severity S3 -Area <area> [-Report <dir>]`
   (prints the path; `found_in` is filled from `F:\Games\XB\INSTALLED.txt`).
4. Fill Summary, Repro (as far as known), Expected / Actual, Evidence (paths, the relevant log lines quoted short).
   Do not guess a root cause; leave status `new` for triage.
5. Check for an obvious duplicate in `issue.ps1 list`; if there is one, say so and ask whether to merge the evidence
   into it instead.
6. Commit the issue file and `docs/issues/README.md` on the current branch
   (`git commit -m "issue NNNN: <title>"`).
7. Tell the user the id and title in one line, and offer `/triage` or `/dispatch NNNN`.
