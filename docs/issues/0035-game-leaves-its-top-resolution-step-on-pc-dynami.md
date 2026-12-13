---
id: 0035
title: Game leaves its top resolution step on PC; dynamic_res=off settles at 87.5%
type: bug
status: resolved
severity: S2
area: graphics
found_in: next@bf09733
branch: feature/render-hold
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
XC1 DE NS2's own dynamic resolution steps the 3D size down (1280x720 -> 1216x684, 1120x632, 1024x576, 960x540) when its frame
timing says it is late. On PC at 120 fps with gfx.shadow_scale 4 it swings about once a second on an RTX 4090 that has headroom.
The runtime hides the steps by drawing them at the top step's size ([upscale] lock_render_size / any render_quality but console),
but it cannot lock 960x540 (same size and format as the game's half-size effect targets), so that step reaches DLSS at 1080p and
the picture softens briefly (issue 0022's remainder after the 0031 fix). Goal: the game holds its top step on PC, so the lock has
nothing to hide. The user asked for this (2026-12-13).

## Repro
1. 120 fps, shadow_scale 4, DLSS, render quality native; Colony 9 (fixture `field-0022`, script in issue 0022; or perf_rotate.tt).
2. Log: rung changes (the `DLSS: mode` / render-size lines; with the 0031 fix the mode no longer flips, so watch the render sizes).

## Expected / Actual
- Expected: one render size for the whole session (top step), with dynamic_res=off or a new switch.
- Actual: `[xc1de] dynamic_res = off` (sets red_Auto=off in lib_nx.ini) only partly helps: the swing runs ~17 s after the area
  entry, then settles on the 87.5% step (1120x632), not the top. `[upscale] pin_render_size` (experiment, HANDOVER 95) did not
  stop it either (issue 0022's runs).

## Evidence
- Issue 0022 (Root cause, runs with dynamic_res=off and pin_render_size=1) and 0031 (ladder lock, temporal_dlss mode rule).
- Code: xc1de/src/features/gfx_ns2.cpp (dynamic_res -> lib_nx.ini), RT/src/services/fs.cpp (pin_render_size, pin_scale_field,
  scan_render_size), RT/src/gfx/nvn/nvn_gpu_texture.cpp (ladder lock), config/keys.tsv rows for these keys.

## Questions for the investigation
1. What does red_Auto=off actually do in the game (which code reads it; why does it settle on 87.5% after ~17 s)? Are there more
   lib_nx.ini / game settings for the dynamic-resolution target (min/max scale, the frame-time target)?
2. What does the game's controller measure (CPU frame time, GPU timestamp queries the runtime answers, a vsync count)? At 120 fps
   is its budget 8.3 ms or still the console's 16.7/33.3 ms? A wrong answer from the runtime (e.g. a GPU-time query) may be the
   real cause.
3. The smallest reliable way to hold the top step: an ini value, a patched scale field, a hook on the controller, or answering
   its timing query honestly. Prefer what works for upstream too (upstream offers render_quality and console defaults).

## Investigation (xc1de-investigator, 2026-12-13)
Static analysis of main (`work/fps120/*.py` on main_ns2.bin; all addresses are main+offset) plus the logs of 0022's runs.

**Q1: lib_nx.ini red_* keys and red_Auto=off**
- [read in code] Parser fn 0x672540 (key table 0xbf4738, jump table 0xa0d910). The red_* keys go to two places:
  `red_sclX/Y` -> renderer +0x12ac/+0x12b0, `red_hdsclX/Y` -> +0x12c0/+0x12c4; `red_Auto` -> byte D+0, `red_AtRate` -> D+4,
  `red_AtMaxX/Y` -> D+0x14/+0x18, `red_AtMinX/Y` -> D+0x1c/+0x20, where **D = the dynamic-resolution controller**, a 0x48-byte
  object at [renderer+0x9d8], renderer = [main+0xc0fd10] (getter fn 0x675bb0). Ctor fn 0x65c280, update fn 0x65c520 (once a
  frame, from 0x67806c), apply fn 0x65c2d0, consumer fn 0x70b040 (per view, from 0x679298).
- [read in code] **The game rewrites D.auto itself, so the ini value does not last:**
  - fn 0x70ae20 (called at the top of the consumer 0x70b040, every view every frame) compares the view's cached render mode
    (view+0x74c) with the renderer's (+0x39e8); on a change it stores **D.auto = 1** for modes 0 and 3 (0x70afa4, 0x70b024),
    0 for mode 2 (0x70afe0), and mode 1 uses a fixed 0.5 scale. The first mode change happens before the title screen.
  - fn 0x39640 (a scene component's virtual, vtable entry 0xb83b38) calls the setter 0x656180 -> 0x67c180 with its flag bit 5
    and then **again with 1** (0x39774), i.e. always on.
  - [measured] Consistent: 0022's run P (`dynamic_res = off`, sandbox grass-flicker 20261213-103442) shows the swing on the
    title already (DLSS mode lines at 6.5, 8.8, 13.5, 14.3, 51.6 s), before the area load at 64 s.
- [read in code] On NS2 the rung sizes come from a table, not from red_AtMax/AtMin: apply 0x65c2d0 takes the table path when
  renderer+0x3a6a == 1: scale = s x 0.75 x {1.333, 1.267, 1.167, 1.067, 1.0}[level] (0xa0d67c) = 1.0 / 0.95 / 0.875 / 0.8 /
  0.75 (the measured 1280 / 1216 / 1120 / 1024 / 960 widths). The linear AtMax/AtMin path (1.0 - 0.06 x level) would give
  1203 / 1126 / 1050 / 973, never seen. So red_AtMax/red_AtMin have no effect here.
- [read in code] The step-down threshold is the constant **84.0** (update 0x65c56c, when renderer+0x3a6a == 1 and bit 0 of
  +0x3a6c is clear), not red_AtRate. red_AtRate (97) only sets the step-up thresholds: 0.92 x 97 = 89.2 and 0.85 x 97 = 82.45
  (apply 0x65c304-0x65c32c, constants 0xa05b08).
- [read in code] Forced lowest rung: apply sets level 4 while renderer+0x3944 != 0 (0x65c33c-0x65c354). The game sets that
  flag through fn 0x6564d0 (an API with a bool). This is the game asking for it in some scenes, not the controller.
- [read in code] D+0x44 is a "fixed level" switch: when set, update skips measuring and applies level D+0x38 (clamped 0..4).
  Only the ctor writes it (0). Nothing in the game turns it on.
- So: **no lib_nx.ini value holds the top rung.** red_Auto is overwritten, AtMax/AtMin are not used, and AtRate does not move
  the 84 threshold.
- "Settles on 87.5 % after ~17 s" (run P): the mode lines only show the switches to and from 960x540 (input 1920x1080, a
  DLSS mode change). Rungs 0, 1 and 3 (exactly 3840x2160 when locked) print nothing while DLSS stays in DLAA mode. So "the last
  line was DLAA 3840x2167" does not mean P stayed at 1120x632 [read in code]. The likely reading: the load at the higher rungs
  then stayed below 84 and the controller climbed back up without printing [guess].

**Q2: what the controller measures, and the budget**
- [read in code] Update 0x65c520: load = fn 0x972d90() = device vtable 0xbcae08 slot +0x108 = **fn 0x9790d0**:
  `load % = T / (period x interval) x 100 + 3`, with period = slot +0xc8 (fn 0x98ba00, 1/60) and interval = [main+0xbf8658]
  (1 at 60 fps; 2 when it is 0). T = `[[gfx+0x6020]+0x5ce8]` = the GPU frame timer (object methods 0x7752f0 begin, 0x7753b0
  end): a `ReportCounter(TIMESTAMP)` into the command buffer at frame begin (fn 0x7704d0 -> 0x7707a8) and at frame end
  (fn 0x7708d0 -> 0x770938). The two reports are converted with `nvnDeviceGetTimestampInNanoseconds` and subtracted, in a
  ring of per-frame slots, so the value read is a few frames old.
- [read in code] **The runtime's answer is not GPU time.** RT `nvn_replay.cpp:8257-8291`: Op::ReportCounter TIMESTAMP writes
  `timestamp_ns()` (steady_clock, `nvn_gpu.cpp:1512`) when the **replay thread** reaches the op. `api_device.cpp:215` returns
  it unchanged. So T = the time the nvn-render thread spends between replaying the frame's first and last command, including
  anything it blocks on in between. On the console T is the GPU's time from begin to end.
- [read in code] Budget at `[xc1de] fps = 120`: framerate.cpp `host_vsync_period_ns2` (l.55-84) hooks the period virtual for
  every caller, so the meter also gets 1/120 and the budget is **8.33 ms** (16.7 ms with `fps_meter = 60`).
- [read in code] Controller rules (update 0x65c520, counter D+0x3c, level D+0x38, 0 = top):
  - load >= 84: counter += 2 per frame. At counter >= 5 the level goes down one rung, so **3 frames over** are enough.
  - load < 89.2: counter -= 1 per frame. At -90 the level goes **up** one rung, or **two** if load < 82.45. So the controller
    steps up after **90 frames** under the threshold: 0.75 s at 120 fps.
  - D+0x45 (written at 0x1ea664 / 0x32c680, cleared at 0x1ea6e0 / 0x32c1d8) skips both counters.
  - So at 120 fps the top rung holds only while T < 0.81 x 8.33 = **6.75 ms** nearly every frame.
- [read in code, matches 0022's measured timings] **The ladder lock turns this into a 1 Hz oscillator.** With
  render_quality / lock_render_size, rungs 0-3 are drawn at the top size, so stepping down costs the GPU nothing less. Only
  rung 4 (960x540, which the lock cannot hold, issue 0031) relieves the load. The cycle:
  1. Over threshold at rung 2: 3 frames to rung 3, 3 more to rung 4. That is about 6-7 frames, and matches 0022's measured
     "pairs 7 frames (80 ms) apart" (DLAA 3840x2167 at 75.305 s, Performance 1920x1080 at 75.386 s).
  2. At rung 4 the load is under 82.45. After 90 frames the controller steps up **two** rungs, from 4 to 2, which is 1120x632
     (the 87.5 % rung).
  3. The cycle repeats every ~0.8-1 s (0022 run G: a pair every 0.83-0.99 s).
- [measured] Run `F:\Games\XB\work\sandbox\next-perf\runs\20261213-111138`. Setup:
  - DLL: feature/next-perf build c9f4987+dirty, which has the 0031 ladder fix. This branch has no build of its own, and its
    RT differs from that build only in the temporal_dlss mode rule.
  - Run: field-0022, the 0022 script, -DebugMode, `nvn.replay_stats=60`, the install's nxrt.ini (120 fps, shadow_scale 4,
    DLSS K, render_quality native).
  - Place checked: ma0101 loaded at 65.3 s, steady markers at 106.9 / 136.9 s, 115.5 fps.

  Results in the steady window (57 windows of 60 frames, 0.52 s each):
  - Replay (busy time of the render thread): 5.01 ms/frame on average, 5.60 at most.
  - GPU (Vulkan timestamps): bimodal. 29 windows are under 5.0 ms (min 4.67) and 6 are at 6.0-6.34; the rest lie between.
    Every window before the area load is under 5.0 ms.
  - So, after the 0031 fix, the swing still runs and is now silent. Only 2 DLSS mode lines in the whole run, both at boot.
    About half the time the GPU does the cheap 960x540 frame (~4.7 ms), and the other half it does the top-size frame
    (~6.3 ms).
  - Even the honest GPU time at the top size (6.3 ms) sits just under the game's 84 % line (6.75 ms at 8.33 ms), so ordinary
    spikes trip it. Answering TIMESTAMP with GPU time would not hold the top rung by itself. The game's T, the render
    thread's time across the frame including blocking, is not logged anywhere; its busy part alone is ~5 ms.

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->

The game's dynamic-resolution controller (update fn 0x65c520) steps down one rung after 3 frames whose load is >= 84 %. It
steps up after 90 frames below 89.2 % (two rungs below 82.45 %). Load = T / budget x 100 + 3, and two things make it misfire
on PC:
1. [read in code] T is not GPU time. The runtime answers the frame's begin and end `ReportCounter(TIMESTAMP)` with the
   replay thread's clock (RT `nvn_replay.cpp:8258`, `timestamp_ns()`). So T is the nvn-render thread's time across the frame
   (replay work plus any blocking). At 120 fps the budget is 8.33 ms (framerate.cpp hooks the period for the meter too), so
   anything above 6.75 ms of replay time on 3 frames steps the ladder down.
2. [read in code] The ladder lock (any render_quality but console) draws rungs 0-3 at the top size, so stepping down gives
   no relief until rung 4 (960x540, which the lock cannot hold). The controller drops to rung 4 in ~6 frames, waits 90
   frames, jumps up two rungs to rung 2 (1120x632), and repeats: the 1 Hz 87.5 % <-> 75 % swing of issue 0022.
`[xc1de] dynamic_res = off` does nothing lasting: the game sets red_Auto back to on itself (0x70ae20 on every render-mode
change, 0x39640 always). No lib_nx.ini key can hold the top rung on NS2.

## Fix
Proposed for xc1de-feature (game side, xc1de/src/features; works the same on upstream's runtime, any upscaler, any
render_quality):
1. **Hold the controller with the game's own fixed-level switch.** Keep `[xc1de] dynamic_res` (`console` | `off`). For
   `off`, **stop** the lib_nx red_Auto rewrite (gfx_ns2.cpp:126; it is a no-op that misleads). Instead, **once a frame**,
   after the renderer exists: D = [[main+0xc0fd10] + 0x9d8]. If D != 0, write byte D+0x44 = 1 and int D+0x38 = 0. Update
   0x65c574 then skips measuring and applies level 0 (top rung) through apply 0x65c2d0. One write per frame is cheap, and it
   survives a renderer re-create (the ctor 0x65c280 zeroes D+0x44).
   Where: a per-frame host hook already exists in xc1de (framerate.cpp wraps the period virtual main+0x98ba00, l.475). The
   cleaner spot is an entry hook on update **main+0x65c520** (direct BL only from 0x67806c, once a frame): set the two
   fields, then run the original. Arm only on the recognised build (the same check as `ns2_wait_for_build`, framerate.cpp:414).
   - Alternative, equally small: replace the load meter **main+0x9790d0** (device vtable 0xbcae08 slot +0x108; callers:
     0x65c538 and a debug text at 0x9a83f4) with a host function that returns 3.0f in s0 (= zero time). The controller then
     always climbs to level 0 and never steps down. Same `c->v[0]` return convention as framerate.cpp:82-84.
   - Either way the game's explicit "force lowest rung" flag renderer+0x3944 (API 0x6564d0) still wins in apply
     (0x65c354); that is the game's own request for a scene, so leave it. Log once when it is seen set, to learn whether it
     is ever used.
2. **Default: decided by the user (2026-12-13): `[xc1de] dynamic_res = auto`** (values `auto | off | console`): hold the top
   rung whenever `[upscale] render_quality` is not `console`; `console` leaves the game's ladder alone; `off` always holds.
   Implemented as one value in one place (`dynres.cpp` install). Original proposal text follows:
   `dynamic_res = off` should be the default whenever the 3D size is locked (render_quality != console): rungs 0-3
   already render at the top size there, so the ladder only ever adds the 960x540 dip. `console` keeps the game's behaviour
   for render_quality console. Decide with the user; the keys.tsv row (l.523) and the F1 / launcher hint need the new meaning.
3. Optional, upstream runtime (separate issue, larger): answer TIMESTAMP reports with GPU time (vkCmdWriteTimestamp per
   report, the result written to the report address when the submission retires). This fixes the meter for every NVN title
   that measures GPU time. It does not hold the top rung by itself (see the measurement), so it is not the fix for this issue.
Not proposed: lib_nx values (none holds, Q1); `[upscale] pin_render_size` / `pin_scale_field` (FSR path only:
temporal_ffx.cpp:384, never called with DLSS, which is why run M "logged nothing").


**Implemented (feature/render-hold).** New feature `xc1de/src/features/dynres.cpp`: wrapper on the load meter main+0x9790d0 (device
vtable slot +0x108, an indirect call). It sets D+0x44 = 1 and D+0x38 = 0 (D = [[main+0xc0fd10]+0x9d8]) and runs the original. The
update main+0x65c520 itself is a direct call, so an entry hook would need a re-lift (new site); the meter is reached through the vtable
and needs none. The update calls the meter before it reads the switch (0x65c538, then 0x65c574), so the first call sets it in time.
Once the switch is set the update stops calling the meter; a re-created renderer zeroes the switch, the meter is called again and the
wrapper re-arms. Armed only after `xc1de_framerate::wait_for_build` recognises the build. The game's force-lowest flag
(renderer+0x3944) is left alone: it is set once at 86.7 s in the field-0022 run (area load), and in hold mode the meter is no longer
called, so the trace cannot show whether the update then applies rung 4 for it (open question, see report).
`[xc1de] dynamic_res = auto | off | console` (default `auto`, the user's decision); the red_Auto rewrite is gone from gfx_ns2.cpp.
Debug key `[xc1de] trace_dynres` (kDebugKeys) logs `dynres: level A -> B`. keys.tsv / key-docs.tsv updated; no launcher or F1 text
shows dynamic_res.

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->
Check: `agent-run -Save field-0022 -Script tests/tt/perf_rotate.tt -Seconds 200 -DebugMode -Set xc1de.trace_dynres=1,xc1de.fps=120,gfx.shadow_scale=4,xc1de.dynamic_res=<mode>`
(install ini: render_quality native). Count `dynres: level` lines.
- Before (`dynamic_res=console`): sandbox render-hold run 20261213-112437: 186 level changes after the area load
  (t > 100 s), 12 inside the 21 s PERF_MEASURE window (rung 0 -> 4 -> 2 -> 0 cycles). PASS, 0 errors, 115.8 fps.
- After (`dynamic_res=auto`): run 20261213-112754: 1 line in the whole run (`-1000 -> 0 (fixed 1, hold on)` at boot), 0 in the
  window. PASS, 0 errors, 115.8 fps. (Stable 1% low 87.9 vs 93.3: within the 1-2 fps/low noise of TESTING.md; not a result.)
- A GPU-time histogram was not logged. Smoke with the unit-less hook: runs 20261213-112212 / 112345 (45 s) PASS.
- Not automatable without the game (guest controller state); the trace key is the check, rerun the two commands above.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->
- `[xc1de] trace_dynres` (kDebugKeys, config/keys.tsv): promoted as a permanent debug key (logs level changes in console mode, the
  first level and the force-lowest flag in hold mode). No other probe; the temporary "update called" log line was removed.

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1. 120 fps, shadow_scale 4, DLSS, render quality native, `[xc1de] dynamic_res = auto` (default): in Colony 9, distant grass and terrain stay sharp while standing and panning (no once-a-second softening).
2. F1 perf overlay: GPU time per frame is steady, not alternating between two levels.

## History
- 2026-12-13 10:57: new
- 2026-12-13 10:58: status new -> triaged
- 2026-12-13 10:58: status triaged -> in-progress; branch  -> feature/render-hold
- 2026-12-13 11:20: xc1de-investigator: cause found (controller 0x65c520: 84 % line on the runtime replay clock + the ladder lock leaves only rung 4 as relief -> 1 Hz swing, still running after 0031, measured by GPU time); red_Auto is reset by the game (0x70ae20, 0x39640); next: xc1de-feature, fixed-level switch D+0x44 (Fix 1)
- 2026-12-13 11:31: status in-progress -> fix-ready
- 2026-12-13 11:40: xc1de-feature: dynres.cpp (meter hook), runs 112437 (console) vs 112754 (auto) recorded; fix-ready
- 2026-12-13 11:50: review fixes: auto uses nxrt::render_quality_locks_ladder (shared with RT ladder_lock_active; unit test + standalone check ok); controller pointer cached, writes only on change, no VirtualQuery on the hot path; hold re-confirmed in run 20261213-113544 (1 level line at boot, PASS, 115.9 fps). Note: main+0x979120/0x979138 are calls the meter makes itself (period virtual), not callers of it
- 2026-12-13: user verified on the installed build next @ 70be97c (INSTALLED.txt): "Looks good" (120 fps steady, no grass/background pulse, F1 Advanced graphics). Resolved by the user.
- 2026-12-13 12:42: status fix-ready -> resolved
