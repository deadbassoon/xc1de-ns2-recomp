---
id: 0006
title: Dev panel, XC1 DE side - Report capture, verify queue, game status
type: feature
status: triaged
severity: S2
area: tooling
found_in: dev@8a37830
branch:
plan:
reports: []
soak:
---

## Summary
After 0003, 0004 and 0005. Fill the dev panel's game hooks for XC1 DE: a **Report** action that captures everything an
issue needs in one press, a **verify queue** that shows the issues waiting for the user's check with Pass/Fail
buttons, and game status lines. This closes the loop of [docs/ISSUES.md](../ISSUES.md): capture in game, triage and
fix by agents, verify in game.

## Repro
Today a bug report is "something looked wrong around 10 minutes in" plus a log search.

## Expected / Actual
- Expected: Report (button, or Ctrl+F12) writes a complete folder; the verify queue lists `verifying` issues.
- Actual: F12 screenshots and manual log reading.

## Evidence
- Game state known to the runtime (2026-12-11): film playing `nxrt::media::is_movie_playing()`
  (`RT/include/nxrt/movie_vdec.h:39`); real-time cutscene: byte `main+0xedf1a0` bit 0, a 4 ms thread logs
  "real-time cutscene starts/ends" (`xc1de_boot.cpp` ~2457-2483); fps mode changes ("frame rate -> N fps", ~2001); the
  map chunk loads (`xc1de_gfx_ns2.h` ~1259). Not exposed: event ids, play time, position.
- No in-memory log ring: cut the current `nxrt.log` file at the press (path from the log module).
- `tools/dev/issue.ps1 queue` writes `F:\Games\XB\work\verify\queue.json` (`{generated, installed, issues: [{id,
  title, severity, soak, steps}]}`) on every install; `issue.ps1 ingest` reads `work\verify\results.jsonl` (one JSON
  object a line: `{id, result: pass|fail, note, report, installed, time}`): fail -> reopened, pass -> resolved unless
  the issue has a soak threshold.
- Clip capture: `tools/dev/uicap/capture.cmd <name> [s]` (ffmpeg ddagrab).

## Root cause
No capture path exists.

## Fix
1. Report: `F:\Games\XB\work\reports\<yyyyMMdd-HHmmss>\` with `shot.png` (+ optional burst of 8), `log-tail.txt` (last
   2 MB of the session log), `config.txt` (effective config + diff from defaults), `installed.txt` (copy of
   `INSTALLED.txt`), `state.json` (film, cutscene flag, last chunk, fps mode, frame-time stats of the last 10 s from the
   hitch gauge), `note.txt` (one line typed in the strip). Optional "+ clip": start `capture.cmd` for 30 s (it records
   from now on; a rolling pre-buffer is a follow-up). On the next start, a crash/freeze/fatal report of the previous
   session is copied into the newest report folder of that session.
2. Verify queue section: reads `queue.json`; per issue its title, steps, Pass / Fail / Note (and "attach Report");
   appends to `results.jsonl`. Shows which build is installed, so a verify is tied to it.
3. Status lines: film / cutscene / chunk / fps mode / ui_lerp state.
4. `/issue` and `issue.ps1 new -Report <dir>` already read `note.txt`; check the round trip.

## Regression check
- A testtools script: press the Report key, wait, check (in a wrapper script) that the folder has every file and
  `state.json` parses; press it during the intro film: `film: true`.
- `issue.ps1 ingest` on a sample `results.jsonl` moves a test issue as expected (Pester-free: a small script in
  `tools/ci/`).

## Diagnostics added
None (the capture is a permanent tool, debug mode only).

## Verify steps
1. In the field, Report with a note: the folder exists with all files; `/issue` from it gives a sensible issue file.
2. With an issue in `verifying` (install refreshes the queue), the strip lists it; Pass writes `results.jsonl`;
   `issue.ps1 ingest` updates the issue.

## History
- 2026-12-11 10:50: new (user request 2026-12-11: better issue capturing and tracking); triaged
