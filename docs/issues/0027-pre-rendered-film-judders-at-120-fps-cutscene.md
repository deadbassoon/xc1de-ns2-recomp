---
id: 0027
title: Pre-rendered film judders at 120 fps (cutscene 未来を掴む者)
type: bug
status: resolved
severity: S2
area: media
found_in: dev@e0c4f67
branch: feature/film-flicker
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
Reported by the user 2026-12-11 on dev @ e0c4f67 (first build where 未来を掴む者 gets past issue 0026's crash): at 120 fps the
pre-rendered film at the end of the cutscene "judders like crazy" (at 60 fps too: it flickers between the current and previous frame) for its whole length. The real-time part before it is fine.
Not known yet: whether other films judder too, and whether it happens at 60 fps or 30 (the film was never reached at 120 fps
before 0026's fix, because the crash came just before it).

## Repro
1. `[xc1de] fps = 120`; title screen > Event Theater > メインストーリー > 第一章 > 未来を掴む者 (needs a save; in the agent-run
   sandbox without saves, `tests/tt/event_theater_0026.tt` plays the new-game opening, which may or may not contain a film).
2. Watch the pre-rendered film at the end of the cutscene.

Agent-run repro (2026-12-11): save fixture **`film-0027`** (`F:\Games\XB\work\fixtures\film-0027\save`, a copy of the user's
saves; never committed). Menu path, the same keys as `tests/tt/event_theater_0026.tt`: title, A; Down x2 (Event Theater), A;
A (メインストーリー); A (第一章); Down (未来を掴む者, second entry); A. The film's player is set up 164 s after the pick and plays
~10-35 s later. The 0026 script's timing is not reliable with saves: (a) `@sleep 45000` before the first press is too short,
in 3 of 7 runs the title was still at "Press Any Button", the presses shifted and the menu loaded a save (Colony 9 battle);
(b) the Down 3 s after opening 第一章 was lost once (run `20261211-214724`: `chapter1_pick.png` shows the cursor on the first
entry 巨神と機神, which has no film). **`tests/tt/film_0027.tt`** has the working timing: `@sleep 75000` before the first press,
4 s after each menu A, 6 s after opening 第一章 before Down, 2 s and the `chapter1_pick` shot before the final A:
  `powershell -File tools\dev\agent-run.ps1 -Save film-0027 -Script tests\tt\film_0027.tt -Seconds 440 -DebugMode -Set xc1de.fps=120`
Check `shots\chapter1_pick.png` (cursor on 未来を掴む者) and the log's `movie.trace: MediaExtractor::Initialize` before
reading anything else from a run.
The film is running when the log has `movie.trace: MediaExtractor::Initialize` (player set up) and, ~10 s later,
`vcodec: release #0`; it ends at `vcodec: decoder 1: end of stream delivered`.

## Expected / Actual
- Expected: the film plays at its own steady rate (30 fps content shown with an even cadence), as on the Switch 2.
- Actual: playback judders (uneven frame pacing) for the whole film.

## Evidence
Log: `F:\Games\XB\work\logs\play-1797048259.log` (2461 s session; the user's install, not a report folder).
- Film: 307.46 s to ~341 s; AV1 3840x2160, 749 packets, software decode on dav1d 1.5.1 (8 threads), Vorbis audio
  (log lines 5198-19358). A second film or a restart is at 345.6 s (line 26548).
- [measured] Decode keeps up: `vcodec: state` lines show ~30 pictures placed and read each second, `owed 0`, `errors 0`.
- [measured] The game presents at a mean of 110-115 fps during the film (`hitch:` summaries at 311/321/331 s: 1% low 65-79 fps,
  worst 229.5 ms at the start, 39-46 ms later), so 30 fps pictures land on a present clock that is close to, but not, 120 Hz.
- [measured] `movie: audio gate` W lines every second: the next sound is a steady ~1.0 s ahead of the picture
  (`picture at 3.403 s, next sound at 4.410 s`, then the same offset throughout), with 11-63 sounds held.
- The frame-rate feature logs `target 120 fps, films 120 fps` at start (xc1de/src/features/framerate.cpp:513): films
  run on the 120 fps period; `[xc1de] cutscene_fps` is 0 (its 60 fps cap applies to retail 3.0.1).
User follow-up (2026-12-11), which changes the picture:
- It is **not frame-rate specific**: at 60 fps it judders just as much, only faster.
- It looks like **flickering between the current and the previous film frame**, not uneven pacing.
- The window was in the foreground. This is the only pre-rendered film the user has seen (未来を掴む者's switch to the title drop).
So the leading suspect is now a stale picture alternating with the current one, e.g. the decoded image pool (`count 1`, `held 3`),
the NV12 output buffer the game reads (a double buffer read one behind), or the GPU copy of a CPU-written film texture (pool
mirror / write tracking: `nvn.pool ... written by the CPU after a copy`) refreshed only every other frame. The cadence
suspects below are secondary.
Suspects (unverified, from the log before the follow-up): (a) the film player's picture timing follows the game's 120 fps period/nominal rate (main+0xbf8660 =
120) instead of the film's own timestamps, so pictures are shown for an uneven 3-5 presents; (b) the presents themselves are
uneven (110-115 fps against a 120 Hz limiter); (c) the 1 s audio/picture offset makes the player drop/repeat pictures to
catch up. Not related to issue 0026's fx_arena (the effect renderer is not on the film path).

Investigation (xc1de-investigator, 2026-12-11):
- [measured] The sandbox's new-game opening has no film: none of the 11 `cutscene-crash` runs (420 s each, opening played to
  ~300 s) logs a `movie.trace: MediaExtractor` or `vcodec: decoder` line. Save fixture `film-0027` made (with the user's leave)
  from a read-only copy of `F:\Games\XB\save` -> `F:\Games\XB\work\fixtures\film-0027\save` (11 files, 6 MB).
- [measured] User log, decode side is clean: every picture is decoded, placed and read back exactly once (`placed N read N-1`
  each second), fill hashes differ picture to picture (`vcodec: fill k ... h <hash>`), the pool holds 1 image (index 0 every
  time). The real film starts at 317.44 s (first `release #0`; 307.4-317.4 s is the player's setup and a 10 s wait for audio).
- [measured] No texture is built over the memory the game reads the picture into (no `nvn.tex: ... film frame was read into`,
  no `film write #`, no `film texture N: rewritten`) and no `nvn.copy: buffer->texture from a film frame buffer` line: the
  runtime's film probes do not see how the picture reaches the GPU in this game. [read in code] The copy probe compares a GPU
  buffer address with host pointers (api_cmd_work.cpp:388), and the texture probe runs at creation, when the textures (307.46-
  307.71 s) predate the first read (317.4 s), so both can miss.
- [read in code] `[xc1de] ui_lerp` is on in the user's session ("ui lerp: on (snap over 0.250)"); it blends a node's matrix
  and colour between its last two 30 Hz values (xc1de/src/features/ui_lerp.cpp:194-240); the colour is never checked
  against the snap threshold (only k < 6). If the film is shown through UI image nodes whose alpha toggles per picture, the
  lerp would show both pictures at once for a tick. [guess] until the A/B below.
- [read in code] The 2D renderer's GPU data is double buffered (`node+0x4d8[[main+0xc101a0]]`, flipped every present by
  0x75f470, docs/plans/xc1de-ui-fps.md:114-119) while the UI's draw lists swap on the 30 Hz tick: a picture written into
  only one of the two slots per tick would alternate with the previous one at the present rate. [guess]

- [measured] Sandbox repro works: run `work\sandbox\film-flicker\runs\20261211-210108` (dev @ e0c4f67 DLL, fixture
  `film-0027`, script = `tests/tt/event_theater_0026.tt`'s menu path, 120 fps, `media.video_decoder_log=1`): the chapter-1
  list shows 未来を掴む者 as the second entry (shot `chapter1_pick`), the cutscene starts at 66 s, the film's player is set up
  at 230.8 s (frame 26102), pictures are read 240.7-265.4 s (about frames 27200-30000), end of stream at 265.4 s.
- [measured] The game reads every picture into **one** NV12 buffer: `ReadDecoderOutputImageNv12` destination uv
  0x23e0599000 (y one plane below) for every read #1-#300, stride 3840; no second buffer. So whatever alternates is on the
  GPU side of that one buffer (its pool copy, or a texture the GPU converts it into), not in the decoder.

- [measured] **Flicker reproduced in the sandbox**: run `20261211-211107` (`-Shots 28300:28331`, 120 fps) saved presents
  28300-28321 of the film (`shots\0283xx.png`). Clustering the presents into distinct pictures (mean abs difference < 1 on a
  480x270 grey copy) gives the sequence `0 0 1 2 2 3 4 5 1 6 3 3 7 5 8 6 9 7 10 8 11 9`: from 28312 on, every other present
  shows the picture two steps older (7 5 8 6 9 7 10 8 ...). Consecutive presents differ by ~10 grey levels almost every
  time, where a 30 fps film at ~4 presents per picture should repeat. (The PNG writes slow the run, so here a new picture
  comes about every 2 presents.) So the screen alternates per present between the current film picture and an older one:
  the user's "flicker between the current and the previous frame".
  The run then froze (watchdog, `xc1de_boot_freeze.txt` in the sandbox) while the full frame trace of 28320 wrote every
  target as PNG (248-259 s): an artefact of the trace, not of the film.
- [measured] Frame trace of 28320 (same run): after the scene (1008 draws, the real-time scene is still drawn under the
  film) and the compute pass whose output is copied to the swapchain image t1 (`cs 0794aaf8... bypassed -> direct copy
  3840x2160 to t1`), draw #1009 (fs 2041ee5c) and #1010 (fs e66bea55) render into t28347, a 3840x2160 RGBA8 texture at
  0x21564DA000 (the same storage as the user's "film texture #5"), then #1011/#1012 (fs 77dc4c60) and #1013 (fs 5cd373c0)
  draw onto t1. The trace's short mode (after 600 draws) hides which textures #1009-#1013 sample.

- [measured] How the picture reaches the GPU (run `20261211-214037`, `nvn.trace_after_fs=2041ee5c`, `trace_min_sec=268`,
  `trace_compact=2`, `NXRT_NVN_TRACE_TARGETS=999999` so no PNGs: frame 30897, right after read #2): the film is converted by
  draw #1127 (fs 2041ee5c, `fs ubo0` = 3840, 2160, 1920, 1080) into t28677 (3840x2160 RGBA8 @0x21564DA000), reading the NV12
  picture from **storage buffers**: `fs ssbo0 218d0c1a00/12441600` (Y + UV) and `fs ssbo1 218d8aaa00/4147200` (UV = ssbo0 +
  3840x2160). Then #1129/#1130 (fs 77dc4c60) and #1131 (fs 5cd373c0) composite onto the swapchain image (t2 in that frame;
  t1/t2 alternate per present). 0x218d0c1a00 lies in the 114 MiB pool at 0x218B8C1000 (flags 0x24, mirrored, CPU writes
  captured at submit), not in the buffer `ReadDecoderOutputImageNv12` writes (0x23DFDB0000, page offset 0x000 vs 0xa00, so
  not an alias either): **the game copies each picture with its own CPU code from its read buffer into a GPU pool buffer**,
  and the GPU reads that buffer through the pool's device-local copy.

- [measured] **The GPU NV12 buffer is a ring of three slots and the bound slot changes between consecutive presents** (run
  `20261211-215525`, `tests/tt/film_0027.tt`, `NXRT_NVN_TRACE_FRAME=31300,31301,31900,31901,32500,32501,33100,33101`,
  `trace_compact=2`, shots of the same frames ±2). Slots, 0xBDD900 apart in the 114 MiB pool: A 0x218c4e6800, B 0x218d0c4100,
  C 0x218dca1a00 (each 12441600 bytes; UV at +0x7E9000). Film conversion draw (fs 2041ee5c) per frame: 31900 B, 31901 C,
  32500 C, 32501 C, 33100 C, 33101 A. Shots (mean grey, distinct-picture labels): 31898-31903 = 180/55/55/177/57/57 (bright,
  dark, dark, bright, dark, dark); 33098-33103 = labels 0 0 0 1 0 0 (33101, the frame that bound slot A, shows another
  picture and 33102 goes back). So the alternating picture goes together with a change of the bound slot, or with a slot
  whose GPU content is older than the game believes. Slot B straddles the pool's 32 MiB import-chunk boundary at
  0x218D8C1000 (A and C do not) [read in code: chunks of `pool_import_chunk_mb` = 32 from the pool base 0x218B8C1000,
  nvn_gpu_pool.cpp:98-110 notes a 4K NV12 SSBO across chunks needed kMirrorCaptureOverlap = 12 MiB once before].

- [measured] An A/B with `nvn.pool_mirror=off` is not possible: run `20261211-220410` lost the device at 10.4 s (boot), so
  the pool copies cannot simply be switched off to test H1 below.
- Ruled out [read in code / measured]: the decoder (each picture decoded, placed and read once, distinct hashes); the
  present interval (logged once, 1, never changed by the game); the frame-rate feature's nominal-rate restore (no "rewrote"
  line); `[xc1de] ui_lerp` and the 2D renderer's double buffer (the film is a plain draw from storage buffers, not a UI node:
  draws #1127/#1129/#1131 of run `20261211-214037`); the 120 fps period hook alone (the user sees it at 60 fps too).

- [measured] **Probe `[nvn] film_slot_trace`** (xc1de-feature, run `20261211-223049`, 120 fps, fixture `film-0027`, script
  `tests/tt/film_0027.tt` with 12-frame presses): 3405 presents of the film logged at record (game thread), replay (render
  thread, CPU bytes) and GPU readback of the bound buffer, plus 821 decoder reads, each with a hash of 64 Y samples.
  - The bound slot only moves forward: A x4, B x4, C x4, ... (run lengths 4 x769, 3 x108). The command list recorded at present
    N is replayed at present N+1. **Not H2**: the game never binds an older slot.
  - The GPU copy is current: wherever the CPU bytes were stable, the GPU readback equals them ("same"); "DIFF" only where the CPU
    was writing the slot during the replay. **Not H1**: no stale pool copy.
  - What alternates is the slot's *content*: the game writes the newest picture into the slot it is binding, at the end of that
    slot's 4-present window, then binds the next slot, which holds a picture three steps older. Shown by the GPU (slot, read #):
    `B365 B365 B365 B368 C366 C366 C366 C368 A367 A367 A367 A369 B368 B368 B368 B371 ...`: three presents of picture n-2, one of
    n+1, then n-1 ... ; 810 backward steps in 3404 presents. The write into slot X overlaps the recording of the last present that
    binds X (record-time hash of X is partial there), so that present gets the new picture and the other three the old one.
    With one present per 30 Hz picture tick (30 fps) each slot is bound for one present, the one during which it is written,
    and the stale presents disappear; at 60 fps one of two presents is stale (the user's "current and previous frame").

## Root cause
Neither H1 nor H2 (probe results in Evidence). The film is drawn by a layout node (vtable main+0xbbc998, draw virtual
main+0x7ac890 -> main+0x7ac570, found from the guest backtrace of the bind). Its picture lives in a ring of 4K NV12 storage
buffers, one descriptor per UI ring slot at node+0x910 + i*0x28 (+0x08 size, +0x10 address), and the draw binds the slot of
the UI **write** index main+0xc10360 (0/1 at 30 fps, 0/1/2 otherwise; advanced on the 30 Hz tick). The game copies each new
picture into that same slot near the end of the tick, then the tick advances the index. With one present per tick (30 fps)
every frame shows the picture just copied; at 60 fps one present of two, at 120 fps three of four, show what the slot held
three ticks earlier, so the film alternates between the newest picture and one three steps older. The game itself reads its
other per-slot descriptor (node+0x988) at the read index main+0xbf7c18 when not at 30 fps (main+0x7ac6a0..0x7ac6bc), but not
the picture. Not the decoder, not the pool mirror (GPU readback equals the CPU bytes), not the frame rate hook.

## Fix
`xc1de/src/features/film_slot.cpp` (new, `[xc1de] film_slot_fix`, default on), second review (2026-12-12): completion is taken
from the game's own copy, not inferred.
- **The copy** (found with a temporary memcpy probe in the runtime's `memcpy` HLE, run `20261212-011156`, then the
  disassembly): the player thread decodes into one of two picture buffers (player+0x348/+0x350, newest index player+0x340,
  ready flag player+0x358+index; main+0x640220..0x64024c, memcpy of 12441600 bytes, lr main+0x640240). The node's picture
  source copies the newest of them row by row into a ring slot: virtual **main+0x6367e0** (pointer at main+0xbb8300; this,
  x1 = destination slot, w4 = mode, w5 bit 0 = do it; reads the player through main+0x63c580 / 0x63c5a0; when no picture is ready
  it only clears the slot: readiness is bit 0 of player+0x358+index, index the byte player+0x340, main+0x63c5a0, tested at
  main+0x63683c). It is a vtable function, so `fn_register` wraps it with no new hook site or re-lift. Per slot address the
  wrapper records the film of the copy (player and its two picture buffers) and the copy's start, marks the slot busy, and on
  return records "completed, sequence n" if a picture was ready (the same test, read just before the call), or "no picture"
  if the call only cleared it (nothing for w5 bit 0 clear or mode 2, which return without writing). A completion counts only if
  it is still the last copy started into that slot for that film.
- **Bind rule**: the draw wrapper (draw virtual main+0x7ac890) remaps the film's storage binds of every slot to the slot holding
  the node's newest completed copy: of the film that last started a copy into the node's slots, completed after the node (with
  these slot addresses) first drew, with no copy running into it. That may be the write slot the draw sees (between its copy and
  the tick, and at a film's end when the index comes round to the last picture's slot: third review). With no such copy the draw
  binds w as the game does. At a film's end, when the game stops copying, the newest completed slot stays. All three slots are
  remapped (runtime remap takes up to four ranges), so a guest reload of the index (main+0x7ac59c) after a tick, or an index that
  moved several steps in a hitch, still lands on the completed slot. The target must be mapped (12441600 bytes).
- **New film**: another player object or other picture buffers (the two films of 未来を掴む者 have different players: run
  `20261212-012028`), another drawing node or other slot addresses. A copy of the old film still running when the new one starts
  copying is not taken. Slots and nodes are tracked per address (12 slots, 4 nodes), so two films drawn at once would keep apart;
  this game plays one film at a time as far as seen (two films in this scene, one after the other, no interleaved copies in run
  `20261212-012028`). No wall-clock gap, no content sampling.
- Lag: each picture is shown from the first present after its copy completed, for one tick, in order: no more delay than the
  console's 30 fps. The earlier (w + 1) % 3 was one tick behind.
30 fps (two slots) is untouched. Checks twenty code words of main first (another build is left alone). Runtime:
`nvn::set_storage_bind_remap` (`nvn_backend.h`, `api_cmd_state.cpp`), a per-thread remap of the storage-buffer binds a guest
function records (up to four ranges). The `[xc1de] cutscene_fps` cap would not have helped: it follows `is_movie_playing()`
(nn::movie), which is false for this nn::codec film (run `20261211-223925`: no "frame rate ->" line).

## Regression check
`tests/tt/film_0027.tt` with fixture `film-0027` and the debug key `[nvn] film_slot_trace`, then `tools/dev/film_slots.py`
(PASS = no present shows an older film picture than the one before, and no present between a film's first and last picture
shown is something other than one of its decoded pictures, such as an unwritten slot or a torn copy; per film it also reports
the pictures never shown and whether the last one was; films are split at a draw pause > 8 presents or a fourth slot address):
  `powershell -File tools\dev\agent-run.ps1 -Save film-0027 -Script tests\tt\film_0027.tt -Seconds 450 -DebugMode -Set xc1de.fps=120,nvn.film_slot_trace=1`
  `py -3 tools\dev\film_slots.py F:\Games\XB\work\sandbox\film-flicker\runs\<stamp>`
- Before (feature/film-flicker @ 1381848, probe only): run `20261211-223049` (120 fps): **FAIL**, 807 steps back in 3405
  presents, GPU pictures `A439 A439 A442 B440 B440 B440 B443 C441 ...`; run `20261211-223925` (120 fps, cutscene_fps 30): FAIL, 808.
- After (fix): run `20261211-235529` (120 fps): **PASS**, 0 steps back in 3297 presents, `C442 C442 C442 C442 A443 A443 A443 A443
  B444 ...`; run `20261212-000240` (60 fps): **PASS**, 0 in 1760 presents, each picture 2 presents; final build @ 0d5a266: run `20261212-001013` (120 fps) **PASS**, 0 in 3265
  presents. Same build with `xc1de.film_slot_fix=0`: run `20261212-001727` **FAIL** (the check fails without the fix on the
  identical DLL).
- Second review (copy hook, build @ b890869): run `20261212-012641` (120 fps target, mailbox) **PASS**: 0 steps back, 0
  unmatched inside a film, GPU != CPU at replay 0, in 1766 presents; run `20261212-013231` (60 fps) **PASS** (0 / 0 / 0 in 1766);
  run `20261212-014509` (120 fps, 22 busy CPU threads alongside) **PASS** (0 / 0 / 0 in 1767, run lengths 1x55 2x766 3x59);
  same DLL with `xc1de.film_slot_fix=0`: run `20261212-013844` **FAIL** (795 steps back, 2 unmatched inside). Caveat: since
  ~01:00 this machine presents at 60 fps whatever the target (fifo and mailbox alike; limiter 15 ms per frame), so the
  "120 fps" runs ran the three-slot ring (nominal rate 120) at two presents per tick; the 120-present case was measured only by
  the earlier builds (runs `20261212-004548`, `20261212-003832`). The load run had no hitch during the film (worst 236 ms was
  before it), so several index steps between two draws were not exercised in a run; the bind rule does not depend on them.
  Copies seen: 1179 in run `20261212-012028`, the two films under two player identities. Last picture: the game reads the last
  two pictures of the second film but never copies them (fixed and unfixed alike); the fix ends on the last copied one.
- Third review (per-node/per-film tracking, write slot allowed when newest, clear-only calls, build of the 4ab1c13 tree;
  agent-run labels it 7267661, the configure stamp): run `20261212-020036` (120 fps target) **PASS**: 0 steps back, 0 unmatched
  inside, films end on #730 / #883 with 0 steps back in their last 32 presents; run `20261212-020715` (60 fps) **PASS** (0 / 0,
  ends #730 / #882, 0 in the last 32); same DLL with `xc1de.film_slot_fix=0`: run `20261212-021304` **FAIL** (792 steps back,
  4 unmatched inside, 8 and 11 steps back in the films' last 32 presents: the end-of-film check fires without the fix). All three
  presented **60.0 per second** during the film (1774 presents in 29.6 s at the 120 target): 120 presents per second could not
  be reached on this machine, so the three-slot ring ran at two presents per tick, as in the second review. Copy calls: 881
  copies and 297 clears (main+0x636b58: no picture ready, a tail call to memset(dst, 0, ...) at main+0x636e74), all clears
  before film 1 (294) and between the films (3), none inside a film, so the readiness pre-check classified no copy as a clear.
  Smoke `agent-run.ps1 -Seconds 60`: run `20261212-021930` PASS, errors 0.
- Earlier review fix (w - 1 with sampling, superseded): runs `20261212-004548` (120) / `20261212-005137` (60) PASS,
  `20261212-005750` (fix off) FAIL.
- Frame pacing: the runs from 23:55 on (fix on *and* off, e.g. `20261212-001727` with the fix off) have 15-40 frames over 2x the
  median per 10 s and a 1% low of 26-40 fps, already in the real-time cutscene before the film and the fix's first use; the
  runs before 22:50 had 0-3 and 83-111 fps. So it follows the machine's state, not the fix (the wrapper only reads three
  descriptors per film-node draw), but a clean A/B on a quiet machine is worth one look at review.
- Smoke: `agent-run.ps1 -Seconds 60` PASS (run `20261212-000906`, errors 0, 59.9 fps).

## Diagnostics added
- `[nvn] film_slot_trace` (debug key, in `kDebugKeys`): **promoted**, it is the regression check's data. Logs on `nvn.film` each
  record (game thread) and replay (render thread) of a 4K NV12 storage binding, a GPU readback of the bound buffer at the end
  of the submission, and each decoder read, with a hash of 64 Y samples. Documented in `config/key-docs.tsv`,
  `docs/DIAGNOSTICS.md` (Film / media row) and `MODIFICATIONS.md`. The guest backtraces used to find the draw were removed.
- `tools/dev/film_slots.py` (new): reads those lines, PASS/FAIL on picture order and on unmatched pictures inside a film;
  reports per film the pictures never shown and whether the last one was.
- `[nvn] film_slot_trace` also makes `features/film_slot.cpp` log each copy call (`nvn.film: copy done|clear|ignored #n slot ..
  film ..`; clear = no picture was ready, ignored = superseded or another film); `film_slots.py` counts them and reports per film
  the picture it ends on and the steps back in its last 32 presents (third review).
- A temporary memcpy probe in the runtime's `memcpy` HLE (`src/core/runtime.cpp`, copies of 4 MiB and more with the guest
  backtrace) found the player's copy (run `20261212-011156`); removed before commit.
- `tests/tt/film_0027.tt`: presses held 12 frames and 6 s after each menu A (the 4-frame presses at 120 fps were lost in two
  runs: `20261211-221826`, `20261211-222439`).

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1. At 120 fps, play 未来を掴む者 from Event Theater (メインストーリー > 第一章, second entry): the pre-rendered film at the end plays
   smoothly, no flicker between pictures, for its whole length.
2. The same at 60 fps.
3. At the film's end the last picture stays until the scene moves on: no jump back to an earlier picture.

## History
- 2026-12-11 20:45: new
- 2026-12-11 20:46: status new -> triaged
- 2026-12-11 20:56: status triaged -> in-progress; branch  -> feature/film-flicker
- 2026-12-11 22:20: xc1de-investigator: flicker reproduced in the sandbox (fixture film-0027, tests/tt/film_0027.tt); narrowed to the game's 3-slot NV12 ring on the GPU side (H1 stale pool copy, H2 game picks an older slot); next: probe by xc1de-feature
- 2026-12-12 00:25: xc1de-feature: probe says neither H1 nor H2: the film node binds the UI write slot, which the game overwrites at the end of each tick; fix `features/film_slot.cpp` binds slot (w+1)%3 above 30 fps; regression check `tools/dev/film_slots.py` FAIL before / PASS after (120 and 60 fps)
- 2026-12-12 00:23: status in-progress -> fix-ready
- 2026-12-12 01:55: xc1de-feature (second review): completion from the game's own copy (wrap of main+0x6367e0), bind the newest completed slot, never w or a busy slot, reset on a new player; film_slots.py guards films without reads; 120/60/load PASS, fix off FAIL (machine presents at 60 fps since ~01:00)
- 2026-12-12 02:25: xc1de-feature (third review): bind may take the write slot when it holds the newest copy (no step back at a film's end); slots tracked per address with the film of each copy, nodes per address (new node or slot addresses: only later copies); a late copy of the previous film is ignored; no-picture calls (memset) leave no picture; is_mapped on the target; film_slots.py reports each film's end; 120 target/60 PASS, fix off FAIL; machine presents 60/s
- 2026-12-12 01:05: xc1de-feature (review fixes): bind the newest complete slot (w - 1, one tick less lag than (w+1)%3) for every slot the guest may load, only once written for this film, hold one tick when the game stops copying at a film's end; film_slots.py also fails on unmatched pictures inside a film; 120/60 fps PASS, fix off FAIL
- 2026-12-12 02:20: status fix-ready -> fix-ready
- 2026-12-12 04:30: status fix-ready -> verifying
- 2026-12-12 17:10: status verifying -> resolved
- 2026-12-24: the fix is offered upstream as https://github.com/MorpheusCode117/xc1de-ns2-recomp/pull/32 (branch `pr/film-slot-r2` b479c0d on their 2de47f0; 810 jumps back in 1766 film frames without it, 0 with it). For their issue #27; that it is the same fault is likely, not proven. Worktree `pr-film` stays for review comments.
