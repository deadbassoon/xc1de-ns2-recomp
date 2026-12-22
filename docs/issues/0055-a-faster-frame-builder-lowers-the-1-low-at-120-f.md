---
id: 0055
title: A faster frame builder lowers the 1% low at 120 fps (guest waits rise)
type: bug
status: resolved
severity: S3
area: fps
found_in: dev@55194a0
branch: feature/render-pacing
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

### Investigation (xc1de-investigator, 2026-12-14)
Setup read in code and logs [read in code]: at the reference ini the runtime limiter paces in the present call on `nvn-render`
(`play: frame pacing: limiter in the present call (no frame update to hook)`), cap 116 from the sandbox `controls.ini`
(`[display] fps_limit = 116`, vsync 1, swapchain fifo), `present_ahead` 1 (auto, mirror_capture on): `guest-83` queues a present and waits
in `present.backpressure` only while one is still pending (`nvn_gpu.cpp` `present()`). The game's own limiter (main+0x979680, on the
guest `main` thread) waits for 8.31 ms (1/120 x 0.997). `guestWait` = SleepThread/WaitSynchronization/ArbitrateLock/
WaitProcessWideKeyAtomic/WaitForAddress time of the presenting thread (`guest-83`) only (`svc.cpp` GameSvcTimer). The hitch ring
is stamped at `present.frame_tick`, BEFORE the limiter wait (`nvn_present.cpp:137`), so its intervals carry replay-time jitter the
limiter then absorbs; the trace's `frame` mark (after acquire) is the paced one.

Earlier runs that already separate the two suspects [measured] (perf-survey, DLL 55194a0 clean, reference ini, `debug.enabled=1`,
`prof.sample_hz=500`, `prof.sample_window_s=10`, `nvn.replay_stats=600`, all from -Set/agent-run; measured windows PERF_MEASURE..PERF_END):
| run | -Set beyond fps 120 | mean fps | 1% low | guestWait |
|---|---|---|---|---|
| 130509 | `sched.host_cpus=ff` | 116.0 / 115.9 | 97.1 / 94.7 | 0.5-0.6 |
| 135107 | `sched.host_cpus=fff` | 108.2 / 112.0 | 64.1 / 66.3 | 0.7 |
| 133744 | `xc1de.fps=240` (game limiter 4.2 ms, runtime cap still 116) | 111.1 / 112.2 | 66.9 / 67.1 | **0.2** |
| 134443 | `xc1de.fps=240`, `sched.host_cpus=fff` | 115.9 / 115.8 | 94.9 / 88.8 | 0.1 |
| 135934 | `xc1de.fps=240`, `gfx.present_mode=immediate` | 115.5 / 116.0 | 91.8 / 95.8 | 0.7 |
So the signature also comes with the game's limiter opened (fps 240, a guest that leads more) and **without** the guestWait rise:
the +1 ms guestWait is a side effect, not the lost time. It is not the game limiter's own sleep either (at 240 it hardly sleeps).

Traced pair [measured] (sandbox `builder-pacing`, DLL a75564d clean (build-info), reference ini, settings off their defaults:
`xc1de.fps=120`, `diag.wait_sites=1`, `diag.hitch_ms=11`, `prof.trace=<sandbox>\ft-<v>.txt`, `debug.enabled=1` (-DebugMode), and
for "on" `memory.ww_hot_cold=1`, all -Set; the rest is the reference ini + launch.env. Both started at once (no lock wait), so no
other game run overlapped; builds of other agents may have). Window PERF_MEASURE..PERF_END, 2318 frames each:
| | off `150012` | on `150644` |
|---|---|---|
| hitch lines: mean / 1% low | 115.2, 115.6 / 89.7, 92.8 | 115.5, 115.2 / 83.6, 75.0 |
| trace `frame` mark (after the limiter): mean, p99, frames >11 / >13 ms | 115.6, 10.0 ms, 5 / 0 | 114.7, 12.2 ms, 49 / 9 |
| nvn-render replay per frame: mean / p90 / p99 | 6.09 / 7.08 / 8.42 | **6.74 / 8.15 / 10.14** |
| of it `gpu.exec` (recording the commands) | 5.64 | 5.95 |
| limiter wait per frame | 2.03 | 1.52 |
| `present.end` (`end_frame`: submit + vkQueuePresentKHR) per frame; events >1 / >2 ms | 0.15; 22 / 5 | **0.30; 122 / 77** |
| present-to-present (end of present.end) < 8.0 ms / < 7.0 ms | 75 / 6 | 219 / 37 |
| guest-83: submit (`mirror.take`) / present.backpressure / guest SVC waits | 2.16 / 0.65 / 0.14 | 0.57 / 1.33 / 1.07 |
- The builder's extra guest waits (`WaitProcessWideKeyAtomic`) overlap 8-11 % of a replay in "on" (2 % in "off"), the same for short
  and long replays: they are idle time of the builder, not what makes a replay long. The back-pressure wait grows with replay length
  (0 % of 6-7 ms replays, 20 % of those over 9 ms): a consequence of a late render thread, not a cause. In "off" the long replays
  coincide with the builder's write-watch poll (`mirror.take` covers 3 % of replays under 6 ms, 22 % of those over 9 ms; the poll
  is `GetWriteWatch(RESET)`, whose TLB shoot-down interrupts every core of the process, 0047). In "on" the poll is 0.47 ms, but
  the hot/cold split adds 60-800 `VirtualProtect` calls per 10 s ("made cold"/"protects" in the pool line) [measured; their effect
  on the replay is a guess].
- Two things lose the frames in "on", both on the render thread:
  1. **Replay got slower and its tail fatter** (+0.65 ms mean, p99 8.4 -> 10.1 ms): with ~0.4 ms of present work the render
     thread's slack at 116/s (8.62 ms) is ~2 ms in "off" and ~1.4 ms in "on", so many more frames miss their slot. The earlier
     signature runs show the same: replay 6.3-6.4 (130509) -> 6.5-6.8 (135107 `fff`, 133744 fps 240).
  2. **A miss cascades through the present**: a frame that misses its slot is followed by presents 7.0-7.8 ms apart (the limiter
     schedules from its own timeline, and a present that blocked leaves the next one short), faster than the display's 120 Hz
     (8.33 ms) with a cap only 3.4 % under it; the fifo swapchain queue fills and the next `vkQueuePresentKHR` blocks 3.8-4.5 ms,
     which makes another 11.7-12.7 ms interval. Sequences around each long present.end: e.g. intervals 12.28, 7.00, 7.76, 8.33,
     then a 3.81 ms block -> 11.74. "off" has the same mechanism but 5 triggers instead of 49.

No lead, `nvn.present_ahead=0` (same probes; `151222` off, `151934` on; both waited for another agent's run to end first, so no
game run overlapped) [measured]: the game waits for each present, builder and replay run one after the other, so this is a
builder-bound rate, not the cap: off 67.9-69.7 fps (1% low 58-60), on 77.4-81.1 (62-66): **the faster builder gains 10 fps when it
is the limit**. Replay without the lead: off 6.23 / p99 7.89 ms, on **6.11** / p99 7.90 ms, no present.end over 2 ms in either. So the
hot/cold split itself (its faults and protects) does not slow the replay; the +0.65 ms and the fat tail of "on" appear only while
the builder runs a frame ahead, concurrently with the replay.

Lower cap, `xc1de.fps=100` (game limiter and runtime limiter both at 100: `effective_fps` takes the game rate when it is under the
116 cap; `152714` off, `153415` on; each waited for another agent's run, no overlap) [measured]:
| | off | on |
|---|---|---|
| hitch lines mean / 1% low | 100.0 / 86.5-87.5 | 99.8 / 80.7-86.5 |
| trace frame p99; >11 / >13 ms | 10.28 ms; 1 / 0 | 11.17 ms; 41 / 2 |
| replay mean / p99 | 5.84 / 7.78 | 6.05 / 8.64 |
| present-to-present < 8 ms; present.end > 2 ms | 0; 1 | 12; 16 |
| render idle (waiting for the game) / builder guest waits | 0.0-0.3 / 1.5-2.1 | 1.7-2.5 / 3.8-4.4 |
With 1.4 ms more period the loss mostly goes (frames over 13 ms 9 -> 2, no 7 ms presents worth naming), but "on" is still worse:
replay tail +0.9 ms, and the render thread now idles 2 ms a frame waiting for the game (at 100 the game's own limiter on `main`
paces too, so the two limiters share the frame).

Render thread placed beside the builder, `sched.render_place=3` (+ `sched.place_log=1`; `154130` on, `154842` off; each waited for
another agent's run, no overlap) [measured]. Placement read from the logs: console cores' ideal processors 12 (main), 10, 8
(guest-83, the builder), 6, 4, 2; guest affinity `fffffc`, so processors 0-1 (one V-cache core) are never a guest's; Windows had
given nvn-render ideal processor **15** (on) / **17** (off), i.e. the frequency CCD, before `render_place` moved it to 0 (affinity 3).
| | on, render on 0-1 | off, render on 0-1 |
|---|---|---|
| hitch lines mean / 1% low | 115.8, 116.0 / **94.1, 98.0** | 104.9, 110.2 / 77.0, 81.5 |
| trace frame p99; >11 / >13 ms | **8.66 ms (1% low 115.5); 0 / 0** | 11.67 ms; 60 / 2 |
| replay mean / p99 | **5.26 / 6.97** | 5.46 / 7.70 |
| render idle (waiting for the game) | 0.0 | 1.8-2.7 |
| present-to-present < 7 ms; present.end > 2 ms | 0; 0 | 65; 60 |
With the render thread on the builder's CCD the replay costs 5.3 ms (6.1-6.7 unplaced) and the faster builder no longer slows it
(5.26 on vs 5.46 off): "on" holds the cap with the best lows of any run here. "off" now loses frames the other way: the render thread
idles 2 ms a frame waiting for the 2 ms write-watch poll's builder, and the same present cascade follows.

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->
Not the builder: two runtime properties that any change of the guest's timing exposes.
1. **The render thread is not placed** [measured]: `[sched] render_place` defaults to `off` (`kernel/host_place.cpp`), so Windows
   picks nvn-render's processor (15 and 17 in the two runs that logged it: the frequency CCD of the 7900X3D), away from the builder
   guest-83 (ideal 8, V-cache CCD) whose command data it replays. Its replay then costs 6.1-6.7 ms instead of 5.3 and depends on
   what the guest threads do at the same time: when the builder runs a frame ahead (present_ahead 1) and is faster, the replay loses
   another 0.65 ms and its p99 goes 8.4 -> 10.1 ms. With the lead removed (present_ahead 0) or the thread placed beside the builder
   (render_place 3) the faster builder costs the replay nothing. Why the unplaced replay slows down with a busier/earlier builder
   (cross-CCD cache traffic on the freshly written command memory, SMT sharing) is a [guess]; that placement removes it is measured.
   The same explains 0047's `fff` run (135107: guests confined, render thread left to Windows) and `xc1de.fps=240` (133744).
2. **At a 116 cap on a 120 Hz fifo swapchain one late frame becomes three** [measured]: the limiter (`gfx/frame_limiter.cpp`
   `begin_frame_nohook`, `kMaxCarryPeriods` 0.1) schedules from its own timeline and runs before the present (`nvn_present.cpp:152`),
   so after a miss, and after a present that blocked, the next presents come 7.0-7.8 ms apart, faster than the display's 8.33 ms;
   the fifo queue fills and `vkQueuePresentKHR` (`present.end`, `nvn_present.cpp:282`) blocks 3.8-4.5 ms, which is the next 12 ms
   frame. The cap leaves 0.29 ms (3.4 %) between the frame period and the refresh period, the carry allows 0.86 ms. At fps 100 the
   margin is 1.67 ms and the cascade nearly vanishes (presents < 8 ms: 12 vs 219). This is why any 0.5 ms loss on either co-limiter
   (render thread or builder, both ~2 ms under the period, 0047) shows as a 1% low of 66-78.
The +1 ms `guestWait` is the builder idling (`WaitProcessWideKeyAtomic` for the next frame's work) and costs nothing.

## Fix
Done (commits on feature/render-pacing; `notes/threads.md` does not exist in this repo, so the "no fps change" note lives only in the
`render_place` key text, now updated in config/keys.tsv and key-docs.tsv):
1. `kernel/host_place.cpp`: `[sched] render_place` default `auto`: a whole physical core no console core uses, inside the process affinity,
   in the L3 domain holding most console cores (`GetLogicalProcessorInformationEx(RelationCache)`), a core other than processor 0's preferred.
   None free, or console cores sharing physical cores (4-core CPUs, SMT as cores): left to Windows (= `off`), logged
   (`render_place = auto: no free physical core ...`). The builder's console core is approximated by "the L3 domain with most console cores".
2. `gfx/frame_limiter.cpp`, `play.cpp`: `FrameLimiter::set_min_interval_ms`: with vsync on and a fifo mode, the interval between frame
   starts is never under the refresh period (`apply_frame_cap`; key `[latency] refresh_floor`, default on). Not done: stamping the hitch ring after the limiter.
Review round 1 (commit 59bb611):
1. Limiter floor: the schedule is now `FrameSchedule` (`include/nxrt/frame_limiter.h`, used by `begin_frame_nohook`); the floor counts from the previous
   frame's intended release (its scheduled start, or its arrival when it came later), not from the time the thread woke. A late wake-up no longer moves
   the schedule; a frame that arrives late is still followed by a full floor. An interval can be under the floor by the previous wake-up's lateness.
2. `auto` is `pick_render_core()` in the new `kernel/host_place_pick.h` (no runtime state, so it is tested on made-up CPUs). Processor 0's core is taken
   only when another free core remains (7900X3D: five more); as the machine's last free core (4C/4T, 4C/8T with 3 console cores) it is left to Windows.
3. Cores of other nxrt processes are not taken: a named mutex per processor (`Local\nxrt_cpu_<n>`, `CpuRegistry`) is held for the console cores' physical
   cores and the render core; `auto` skips processors held elsewhere and takes its core atomically (retry when another process wins). For processes
   built before this change `sched_slots_held_elsewhere()` (`sched.cpp`) maps the console-core slot mutexes they hold to processors (exact for the
   same settings and affinity, a guess otherwise).
4. `auto` candidates are cut to `[sched] host_cpus` when it is set (`si.pool`); without it: the guests' pool plus processor 0's core, inside the process
   affinity. Efficiency cores are never taken (the pool can contain them on a 6P+E CPU).
Review round 2 (commit f543d74):
1. Which mode runs: the user's `controls.ini` has `[latency] mode = off`, and agent-run copies that file into the sandbox, so every run of this issue
   and the user's play pace with the limiter (`lowlat: low latency: off (mode 0, backend none)`); the gap was for `mode = auto/on` only. Now
   `apply_frame_cap` hands the floor to the low-latency module (`lowlat_note_cap(cap, floor_ms)`), and the Reflex minimum interval is
   `lowlat_min_interval_us(cap, floor)` (`include/nxrt/lowlat_interval.h`): the cap's period, never under the refresh period. With vsync the cap is
   already under the refresh rate (116, or hz x 0.9995), so the number changes only for a cap above the refresh rate; what Reflex does after a late
   frame is the driver's and is not measured. In this game the present-call limiter (`nvn_present.cpp:155`, which does not ask `paces_frames`) waits
   with its floor under Reflex too; the skipped wait is the main-loop path (`play.cpp:1037/1925`) of other games.
2. `nxrt_mutex_held()` (`host_place_pick.h`): a name that cannot be opened for any reason but ERROR_FILE_NOT_FOUND is held. Used by
   `CpuRegistry::others()` and `sched_slots_held_elsewhere()`.
Original proposal:
1. **Place nvn-render by default** (`kernel/host_place.cpp`): a new `render_place = auto` default that gives the render thread a
   physical core the console core model leaves free **in the same L3 domain as the builder's console core** (on the 7900X3D:
   processors 0-1, i.e. today's `render_place=3`; on a one-CCD CPU: any free core; never an SMT sibling of a console core). The
   L3 domain comes from `GetLogicalProcessorInformationEx(RelationCache)`. `notes/threads.md` records "no fps change" for
   render_place: that was measured before the builder speed-ups, when the builder was the co-limiter; update it.
2. **Stop the present cascade** (`gfx/frame_limiter.cpp`, `nvn_present.cpp`): with vsync on, never release a frame sooner than one
   refresh period (1/display Hz) after the previous present's end (the end of `rend->end_frame`), i.e. limit the catch-up so the
   interval stays at or above the refresh period, and let a blocked present count as lateness for the schedule. Optional, for the
   metric: stamp the hitch ring after the limiter (where the trace's `frame` mark is), so `1% low` measures paced presents and not
   replay jitter the limiter absorbs.
Either one alone helps; 1 is measured (render_place=3), 2 is reasoned from the traces. Land 1 first, then re-measure 0050 on/off.

## Regression check
Unit test `gfx_limiter.min_interval_floor_after_late_frame` (`runtime/tests/gfx/test_frame_limiter.cpp`; built standalone with clang-cl
against frame_limiter.cpp): a 116 fps limiter, a frame 4 ms late, shortest interval after it: **7.79 ms without the floor (before),
8.33 ms with it (after)**, refresh period 8.33.
Game runs (sandbox `render-pacing`, DLL of this branch, reference ini, `-Save film-0027 -Script tests\tt\perf_rotate.tt -Seconds 200 -DebugMode`,
-Set `xc1de.fps=120,sched.place_log=1,nvn.replay_stats=600`; "base" adds `sched.render_place=off,latency.refresh_floor=0`; windows PERF_MEASURE..PERF_END,
two 10 s hitch lines each; the 0054 survey agent's games ran between mine, never during: the agent-run lock; its process-affinity watchers also
caught one of my runs, see History). Run folders under `F:\Games\XB\work\sandbox\render-pacing\runs\20261214-...`:
| variant | run | mean fps | 1% low | replay / guestWait ms | nvn-render |
|---|---|---|---|---|---|
| unpinned base | 163439 | 110.9 / 114.7 | 69.0 / 81.2 | 7.0, 6.3 / 0.8, 0.5 | Windows (15) |
| unpinned new (auto + floor) | 161028 | 116.0 / 116.0 | **97.0 / 98.9** | 4.9, 5.0 / 0.9 | `auto`: ideal 15 -> 0, affinity 3 |
| fff base (0047 reproducer) | 161714 | 115.5 / 115.3 | 74.6 / 70.1 | 6.2 / 1.1 | Windows |
| fff new | 162044 | 114.3 / 115.6 | 77.7 / 85.7 | 6.7, 6.6 / 1.2, 1.0 | auto: no free core (6 console cores on fff): left to Windows |
| ff (4 cores + SMT, pinned) base | 162412 | 116.0 / 116.0 | 95.3 / 98.1 | 5.0 / 0.8 | Windows |
| ff new, first try (auto on core 0) | 164140 | 115.8 / 115.8 | **81.1 / 83.1** | 5.2 / 0.4 | auto: affinity 3 (core 0, which the 4-core model leaves for interrupts) |
| ff new, with the SMT fallback | 164557 | 115.9 / 115.9 | 94.3 / 96.0 | 5.3 / 0.9 | auto: console cores share physical cores: left to Windows (as base) |
Fix after the 164140 run: `auto` does nothing when the console cores share physical cores (SMT used as cores = 4-core CPUs).
(162741: the stand-in's pin was overwritten 3 s after start by another agent's watcher (0xFF000): not used.)
Reading: the 7900X3D unpinned case reaches the issue's target (1% low >= 94; before 69-81). `fff` gains little (floor only; nothing to place).
On the 4-core stand-in the unplaced base is already at 95-98, and placing the render thread on core 0 made it worse: hence the fallback.

### After review round 1 (DLL 59bb611 clean)
Unit tests, built standalone with clang-cl (test_main.cpp + the test + the header / frame_limiter.cpp; the runtime's ctest build was not run):
- `gfx_limiter.floor_keeps_mean_rate_under_jittered_wakeups` (simulated clock, 120 Hz, cap 119.94, wake-ups 0-60 us late, every 50th 0.5 ms):
  **before (floor from the actual start, `-DNXRT_TEST_FLOOR_FROM_ACTUAL_START`): mean 8.3727 ms = 119.435 fps, FAIL; after: 8.33753 ms = 119.940 fps, pass.**
  `floor_after_late_arrival_simulated` and the real-clock `min_interval_floor_after_late_frame` (7.75 ms without the floor, 8.333 with) pass; group 14/14.
- `kernel_render_place` (new, `tests/test_kernel_render_place.cpp`), 6/6 pass. Against the round-0 rules (a scratch copy of the header: processor 0's
  core always a fallback, no reserve, no usable mask) 4 of 6 fail: 4C/4T and 4C/8T with 3 console cores picked processor 0's core (finding 2),
  reserved cores were picked (3), `host_cpus` masks were ignored (4), an efficiency core was picked on 6P+4E. `registry_between_processes`: what one
  registry holds the other sees and cannot take.
Game runs, same command as above (`-Save film-0027 -Script tests\tt\perf_rotate.tt -Seconds 200 -DebugMode -Wait 3600`, reference ini; `settings` off the
defaults from -Set: `xc1de.fps=120`, `sched.place_log=1`, `nvn.replay_stats=600`, `debug.enabled=1`; base adds `sched.render_place=off`,
`latency.refresh_floor=0`; fff adds `sched.host_cpus=fff`; ff adds `sched.host_cpus=ff` with the game started from a shell pinned to ff, affinity
read back as ff twice per run). Area load `mpfmap/ma0101` in every log. Windows PERF_MEASURE..PERF_END:
| variant | run | mean fps | 1% low | replay / guestWait ms | nvn-render |
|---|---|---|---|---|---|
| unpinned base | 20261214-220357 | 115.9 / 116.0 | 90.6 / 93.0 | 6.0, 5.9 / - | Windows: ideal 22 (frequency CCD) |
| unpinned base (repeat, paired) | 20261215-024245 | 116.0 / 116.0 | 99.3 / 100.5 | 5.6, 5.5 / 0.2 | Windows: ideal 3 (V-cache CCD, a console core's sibling) |
| unpinned new | 20261215-040548 | 116.0 / 116.0 | 97.8 / 98.8 | 4.8, 4.7 / 0.4, 0.3 | auto: ideal 1 -> 0, affinity 3 |
| fff base | 20261214-231310 | 116.0 / 116.0 | 101.5 / 101.8 | 4.8 / 0.2 | Windows: ideal 3 |
| fff new | 20261214-231846 | 115.7 / 116.0 | 94.1 / 98.0 | 5.4 / 0.5 | auto: no free core (console cores on fff, usable fff): Windows, ideal 15 |
| ff pinned base | 20261214-235713 | 116.0 / 116.0 | 94.7 / 95.1 | 5.1 / 1.1 | Windows: ideal 2 |
| ff pinned new | 20261215-000035 | 116.0 / 116.0 | 94.3 / 96.5 | 5.0 / 0.2 | auto: console cores share physical cores: Windows, ideal 2 |
Reading: every run holds the cap. The base depends on where Windows happens to put nvn-render: on the frequency CCD (22) replay 6.0 ms and 1% low 91-93,
beside the console cores (3) 5.5 ms and 99-100; `auto` gives 4.7-4.8 ms and 98-99 every time. The lows of 69-81 of the first table's bases did not
recur tonight (fewer runs overlapped; other agents' builds not recorded), so the pairs do not show a gain from the floor, and fff/ff differ within
run-to-run noise (fff new 94-98 vs base 101: nothing is placed in either; one run each, not repeated). The fff and ff pairs ran back to back; the
unpinned "new" run lost the game slot twice (an hour's wait each), so its pair is 024245 / 040548, 80 minutes apart.

### After review round 2 (DLL f543d74 clean)
- `gfx_lowlat_interval.reflex_interval_is_never_under_the_refresh_floor` (new, `tests/gfx/test_lowlat_interval.cpp`): 116 on 120 Hz 8620 us, vsync cap
  8337 us, 144 on 120 Hz **8334 us (before: 6944, the cap's period alone)**; pass.
- `kernel_render_place.registry_unopenable_name_counts_as_held` (new): a mutex with an empty DACL, `OpenMutexA` refused with error 5; **before (the
  round-1 `others()`): processor reported free, 2 checks FAIL; after: held, `hold()` returns 0, pass** (group 7/7). Both built standalone as above.
- Confirmation run `20261215-042828` (same command; -Set `xc1de.fps=120, sched.place_log=1, nvn.replay_stats=600, latency.mode=auto`, `debug.enabled=1`):
  PASS, 0 errors; `low latency: on (backend NVIDIA Reflex)`, `Reflex sleep mode set: ... interval 8620 us`, limiter in the present call;
  measured windows 116.0 / 116.0 fps, 1% low 101.6 / 100.2, replay 4.7 ms, `auto`: ideal 3 -> 0, affinity 3.

## Diagnostics added
None new beyond the setting `[latency] refresh_floor` (promoted: keys.tsv/key-docs.tsv, default on; the escape hatch for the limiter floor).
`[sched] render_place` default is now `auto` and logs what it chose (`render_place = auto: ...`); `place_log` unchanged.
Round 1: no probes. The `auto` log line now also names the usable mask and the processors reserved by other nxrt processes.

## Verify steps
1. Play at 120 fps in the field turning the camera (any 6+ core CPU with a free core): no new hitching; the log has `render_place = auto: ...`.
2. 4-core or 6-core CPU (or any case with no free core): log says `render_place = auto: no free physical core ... left to Windows`; frame pacing as before.

## History
- 2026-12-14 14:53: new
- 2026-12-14 (main session): moved from feature/write-watch-split (filed there as 0052, a number dev had taken). Gates every frame-builder speed-up of the 4-core track (0050, 0054, 0047 item 1); next: investigate.
- 2026-12-14 14:54: status new -> triaged
- 2026-12-14 14:54: status triaged -> in-progress; branch  -> feature/builder-pacing
- 2026-12-14 15:58 (xc1de-investigator): cause found. 8 runs in sandbox builder-pacing (off/on at fps 120 traced, present_ahead 0, fps 100, render_place 3): the unplaced render thread (frequency CCD) slows when the builder leads, and a 116 cap on 120 Hz fifo turns each miss into a cascade; render_place=3 gives on 116/98 with no frame over 11 ms. Fix proposed (default placement, then limiter floor at the refresh period); next: xc1de-feature.
- 2026-12-14 15:57: status in-progress -> triaged; branch feature/builder-pacing -> 
- 2026-12-14 (main session): findings taken to dev from feature/builder-pacing (an investigation branch carrying the unreviewed 0050 code; not merged). Fix goes on feature/render-pacing from dev; reproducer on dev: sched.host_cpus=fff (0047 hcfff) or present_ahead/fps 120 perf_rotate; 0050 reruns its key on/off after this lands.
- 2026-12-14 15:57: status triaged -> in-progress; branch  -> feature/render-pacing
- 2026-12-14 16:50 (xc1de-feature): implemented fix 1+2, unit test, runs in the table above. Paused for the 17:00 stop. Next: (a) read the `new-ff3`
  run (4-core stand-in with the SMT fallback; expect nvn-render left to Windows and 1% low back near base 95-98), (b) fill Verify steps, set status fix-ready,
  (c) optional: unpinned floor-only vs place-only attribution; hitch ring stamp after the limiter. Pin tool: scratchpad pin.ps1 must start
  before agent-run and check the log says `host_cpus ff: using processors ff of ff`; another agent's watcher can re-pin a run (seen once).
- 2026-12-14 16:52 (xc1de-feature): 164557 (SMT fallback, 4-core stand-in) = base within noise; status fix-ready. Not done: threads.md (absent), hitch-ring stamp, floor-only vs place-only attribution.
- 2026-12-14 16:49: status in-progress -> fix-ready
- 2026-12-14 16:52: status fix-ready -> in-progress
- 2026-12-14 16:55 (main session): review round 1, 4 findings (fix all, then rerun the table; paused for the night at the user's request):
  1. `frame_limiter.cpp:189` the refresh floor is measured from `s.prev_start` (actual start), so wake-up lateness accumulates: with
     the vsync cap hz*0.9995 the margin over the floor is 4.2 us, every late wake pushes the schedule back with no catch-up, the mean
     rate falls under the cap, and refreshes without a new frame come every few hundred frames. Measure from the previous
     scheduled time, or allow slack. Add a test of the mean interval under jittered wake-ups, not only the shortest one.
  2. `host_place.cpp:130` 4C/4T (SMT off): console cores on 3 distinct physical cores, `distinct < si.cores` does not catch it,
     `fallback` pins the render thread to processor 0 alone: the measured regression (96 -> 82) becomes the default. Leave it to
     Windows when the only candidate is processor 0's core (or fewer than 2 free processors); fix the header comment.
  3. `host_place.cpp:124` hard affinity to one core ignores cores reserved by other nxrt processes (sched pick's per-process
     registry): a sandbox next to the user's game can pin onto the other's console cores. Exclude reserved cores, or keep the pool
     as affinity and set only the ideal processor.
  4. `host_place.cpp:91` `auto` ignores `[sched] host_cpus`: intersect candidates with `si.pool` / the configured mask.
- 2026-12-15 04:30 (xc1de-feature): review round 1 fixed (59bb611): floor from the intended release + mean-interval test; `auto` leaves the machine's
  last free core alone, skips cores of other nxrt processes (per-processor registry + slot probe), respects host_cpus; unit tests with before/after;
  table rerun (7 runs). Not done: the runtime's ctest build (tests built standalone), a two-process game run of the registry (one game slot),
  hitch-ring stamp after the limiter. Open: the floor's gain is not visible in tonight's pairs (bases already at 91-101).
- 2026-12-15 04:17: status in-progress -> fix-ready
- 2026-12-15 (main session): review round 2, 2 findings (fix each with a unit check, then a short confirmation run):
  1. `gfx/play/play.cpp:532` with Reflex / Anti-Lag pacing the frame (`ll->paces_frames()`), `play.cpp:1037` skips `limiter.begin_frame_nohook()`
     and `lowlat_note_cap` only gets the cap: the refresh floor never applies under `[latency] mode = auto` on NVIDIA with vsync on. Hand the floor
     to the low-latency pacer (minimum interval >= refresh period) or keep the limiter wait while a floor is set. Check which mode the reference ini /
     the user's ini actually run.
  2. `kernel/host_place_pick.h` `CpuRegistry::others()` counts a processor as free when `OpenMutexA` fails for any reason, including
     ERROR_ACCESS_DENIED (an elevated nxrt process's mutex); `hold()` then fails and `pick_auto` retries the same core 4 times. Treat any failure
     other than ERROR_FILE_NOT_FOUND as held; same in `sched_slots_held_elsewhere`'s `held` lambda.
- 2026-12-15 04:25: status fix-ready -> in-progress
- 2026-12-15 04:40 (xc1de-feature): review round 2 fixed (f543d74), two unit checks with before/after, one confirmation run with `latency.mode=auto`
  (116 fps, 1% low 100-102). Not done: the runtime's ctest build; Reflex's behaviour after a late frame on the main-loop path (no game here uses it).
- 2026-12-15 04:36: status in-progress -> fix-ready
- 2026-12-17 15:07: status fix-ready -> verifying
- 2026-12-17: Issue review: this is the guard for every builder speed-up default flip (0050 ww_hot_cold, 0075 native_blend, MT replay thread mode): evaluate them together in one OBS-closed matrix, not one by one.
- 2026-12-21 16:27: status verifying -> resolved
- 2026-12-21 (main session): verified by the user on the installed build 3a56b98 (re-lifted 2026-12-18 22:09), sessions play-1797660752 (1.6 h) and play-1797705721 (4.3 h): no error lines, no crash or freeze, 115 fps median at 120; the user saw nothing wrong in the visual steps. `render_place = auto: ... nvn-render ... affinity 3` logged; hitches are mostly swapchain acquire stalls under the user's OBS capture, none new. Resolved; its role as the guard for default flips moves to 0113.
