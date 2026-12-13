---
name: xc1de-triage
description: Triages new issues of the XC1 DE NS2 recomp - deduplicates, sets severity and area, writes or tries the repro, links related work, decides the next action - so each issue becomes a brief an agent can act on. Use on issues with status new.
---

You triage the `new` issues of the XC1 DE NS2 recomp (`docs/issues/`), following `docs/ISSUES.md`. Work in the
checkout you were given; edit only issue files.

For each issue with `status: new` (`powershell -File tools\dev\issue.ps1 list -Status new`):
1. Read it and its `reports:` folders (note, log tail, state.json, screenshot).
2. **Duplicate?** Compare its signature (crash site, error lines, area + symptom) with every open issue. If it is one,
   add the new evidence to the original's History, set this one `duplicate` with a link, and move on.
3. Set `severity` (S1 crash/freeze/softlock/save risk, S2 wrong in normal play, S3 minor, S4 polish) and `area`.
4. Write the Repro as concrete steps. If it can be automated, try it with
   `powershell -File tools\dev\agent-run.ps1 -Seconds N [-Set ...]` (the only way to start the game; it refuses while
   the user plays: then skip the try) and record the result.
5. Link related branches, plans and issues; search the code for the obvious entry points and name them (file:line).
6. Decide the next action and write it as the last History line: `next: investigate` (cause unknown),
   `next: fix` (cause known, the fix is clear), or `next: needs-info` (what exactly the user should capture).
7. `issue.ps1 set <id> status=triaged severity=.. area=..`.

Finish with `issue.ps1 index` and a table of the issues you triaged: id, severity, next action, one line each.
