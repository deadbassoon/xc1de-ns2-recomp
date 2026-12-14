---
id: 0055
title: A faster frame builder lowers the 1% low at 120 fps (guest waits rise)
type: bug
status: triaged
severity: S3
area: fps
found_in: dev@55194a0
branch:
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
Found while measuring issue 0050. When the game's frame builder (guest-83) gets ~1.5 ms faster, the frame at the 120 fps cap gets
*worse*: mean 116 -> 112-115 fps, 1% low ~98 -> 66-78, and the presenting thread's waits (`hitch: per frame ... guestWait`) rise
from 0.3 to 1.2-1.6 ms. The render thread's replay is unchanged (6.0-6.4 ms) and the mirror statistics are identical. 0047 saw the
same signature once (`hcfff` 135107: only `sched.host_cpus=fff`, builder faster, 108-112 fps, 1% low 64-66, `sync` 1.0-1.5 ms,
"cause not found"). So the runtime's pacing between the builder, the render thread and present_ahead seems to lose frames when the
builder leads by more; it blocks every builder speed-up (0050's write-watch split, 0047 item 1's CCD pin without the whole process).

## Repro
1. Branch feature/write-watch-split (0050): `agent-run.ps1 -Save film-0027 -Script tests\tt\perf_rotate.tt -Seconds 200 -Set xc1de.fps=120,memory.ww_hot_cold=1`
   against the same without `memory.ww_hot_cold=1`; compare the `hitch:` lines between PERF_MEASURE and PERF_END.

## Expected / Actual
- Expected: a faster builder leaves fps and 1% low at the cap unchanged or better.
- Actual: 1% low 66-78 instead of ~98, mean 112-115 instead of 116, guestWait +1 ms.

## Evidence
Runs (sandbox `write-watch-split`, DLL of commit e32f084 built from a tree whose build-info says 0b085a8 dirty; reference ini,
fps 120; other agents' games and builds may have overlapped, not recorded):
- off: `runs\20261214-143557` measured windows 116.0 / 116.0 fps, 1% low 98.0 / 97.9, guestWait 0.3, poll 2.03-2.05 ms.
- on: `runs\20261214-144028` 115.3 / 114.1, 1% low 78.4 / 67.5, guestWait 1.2-1.3, poll 0.39-0.40 ms.
- on (repeat): `runs\20261214-144641` 112.1 / 114.5, 1% low 66.3 / 67.9, guestWait 1.5-1.6, poll 0.44 ms.
Standing still before the turn (t110-t140, cold-page faults 0-3 per 10 s) the on-runs are also lower (1% low 66-87 vs 74-99), so the
fault and protect activity of 0050 is not the likely cause. Next: the sampler on guest-83 and the presenting thread in both variants
(`[prof] sample_hz`), and where the extra guest waits sit (which SVC, which sync object).

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

## Fix

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1.

## History
- 2026-12-14 14:53: new
- 2026-12-14 (main session): moved from feature/write-watch-split (filed there as 0052, a number dev had taken). Gates every frame-builder speed-up of the 4-core track (0050, 0054, 0047 item 1); next: investigate.
- 2026-12-14 14:54: status new -> triaged
