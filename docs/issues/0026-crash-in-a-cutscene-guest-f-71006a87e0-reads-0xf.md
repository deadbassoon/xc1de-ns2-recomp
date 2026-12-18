---
id: 0026
title: Crash in a cutscene: guest f_71006a87e0 reads 0xffffffffffffffff
type: bug
status: resolved
severity: S1
area: xc1de
found_in: dev @ 9fbcffa
branch: feature/cutscene-crash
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
Reported by the user 2026-12-11 on dev @ 9fbcffa: the game crashed during a cutscene, ~47 min into a 120 fps session (DLSS K, render_quality native, debug mode on, dev panel used earlier). New crash site: not in any earlier log.

## Repro
Title screen > Event Theater > the cutscene "未来を掴む者" (its effect files are `ev01040100_*`), 120 fps (DLSS K, native, debug mode on).
The user thinks it crashed near the end, where the scene switches to a pre-rendered film, and the game window was minimized at the
time. Not reproduced yet (once in a 47 min session). No save fixture needed: it starts from the title screen.

Menu path (the user, 2026-12-11): title screen, any button past "press any button"; on the menu the cursor starts on Load
Game: Down x2 to Event Theater, A; A (opens メインストーリー); A (opens 第一章); Down; A (plays 未来を掴む者).

Agent-run repro (2026-12-11): Event Theater's list depends on the save files and the sandbox has none, so the same menu
path (`tests/tt/event_theater_0026.tt`) plays the **new-game opening cutscene**; the crash reproduces there too (same site,
~190 s into the run). That is the agent-run repro. 未来を掴む者 itself needs a save fixture (`agent-run.ps1 -Save <fixture>`).

## Expected / Actual
- Expected: cutscene plays.
- Actual: HOST EXCEPTION 0xC0000005 on guest thread guest-83, reading 0xffffffffffffffff, in xc1de_boot.exe+0x1e1c401; last guest function entered f_71006a87e0.

## Evidence
Report folder: F:\Games\XB\work\reports\20261211-1540-cutscene-crash\ (xc1de_boot_crash.txt, play-1797029619.log / .err.txt).
- Guest frame chain (x29): lr=0x71006a90f8 <- 0x7100742ef0 <- 0x71006cee28 <- 0x71006c5f08 <- 0x710067a718 <- 0x710067a550 <- 0x710067a08c <- 0x710099c65c <- 0x7100005824 <- 0x71009ac2bc <- 0x71009ac3a8.
- x0 = 0, x1 = 0x3b, x2 = 0xf: likely a -1 / end sentinel or index used as pointer (an empty list or a not-yet-loaded resource).
- Frame times normal up to the crash (112 fps mean, last frame presented 0.0 s before). VRAM 10.2 / 24.3 GiB. No sync wait outstanding.
- Not related to the 15:27 freeze file (that was the dev panel's Dump threads).
Suspects: a game timing assumption broken at 120 fps in cutscene code (the load guard covers loads only), a streaming/resource race, or a recomp lifting/ABI issue in f_71006a87e0.

### Investigation (xc1de-investigator, 2026-12-11)
Looked at: the crash report's registers and host stack, disassembly of the host exe at the fault (`llvm-objdump` on
`xc1de_boot.exe`) and of the guest (`work\tools\dis.sh`, full `main_text.o`), the session log's last 120 s.
- [measured] Host fault `xc1de_boot.exe+0x1e1c401` = `movzbl 0xf(%rax)` = guest `ldrb w8, [x24, #0xf]` at main+0x6a90b4.
  "Reading 0xffffffffffffffff" is how Windows reports a non-canonical address: x24 = `0x404bd1a2c303cc03` is two floats
  (3.18, -131.8), not a pointer. It was loaded from `items[x19 = 1]` of a list node (`x28` = items = `0x23a4901ff8`,
  `x22` = flags = items + 0x80, `x20` = count = 16). The context values are current (the host block writes x24/x28/x19 back
  before the faulting load).
- [read in code] f_71006a87e0 (reached by tail call from main+0x6a04b0, called at main+0x742eec) draws one render list of a
  billboard/effect renderer: list A (count, items, next@0x10) and list B (count, items, flags, next@0x18) of item pointers
  (vec3 @0, u32 @0xc, angle byte @0xf). The crash is in the list-B loop (main+0x6a9010..0x6a90b4).
- [read in code] All list memory comes from a per-frame bump arena in a render object X: base `[X+0x7150]`, offset u32
  `[X+0x7160]`. X is one allocation of 0x3a5a20 bytes made at main+0x6d91d0: arena = X0+0x382000, and `[X+0x7158]` =
  X0+0x3a2000, i.e. **the arena is exactly 0x20000 bytes (128 KiB) and the next buffer starts right after it**
  (`[X+0x7158]` is carved into 0x600-byte float buffers at main+0x6a3108 / 0x6a3ce4 / 0x6a4834).
- [read in code] The nine allocators never check the offset against the end, only `base != 0`: main+0x69fa6c (list heads,
  n*0x58), 0x6a8640 (0x200), 0x6a86a0 (0x80), 0x6a8700 (0x200), 0x6a8760 (list-B first node, 0x90), 0x6ad720 (0x228),
  0x6ad7d0 (0x228), 0x6ad8a0 (list-B next node, 0xc0), 0x6ad970 (0xb0). When base is 0 they take a drop path: the
  item is not stored, the list desc's count `[desc+0x20]` is decremented and the node count is set to 0.
- [measured + arithmetic] The registers pin the arena: list heads x3 = `0x23a48e20a0`, x4 = `0x23a48e2200` (x5 = `0x23a48e21a0`
  left from a sibling call) solve exactly for arena base A = `0x23a48e2000`, n = 8 lists, list index 4. A + 0x20000 =
  `0x23a4902000`: items[0] (`0x23a4901ff8`) is the arena's last 8 bytes and items[1..15] lie in the next buffer, which holds
  floats. So the frame's lists **overflowed the 128 KiB arena**; the node's pointers were overwritten by the neighbouring
  float buffer and the draw dereferenced one.
- [read in code] The arena is reset once per rendered frame (f_710067a1f0 -> main+0x67a284 -> f_71006d94f0 writes offset 0)
  and f_710067a040 calls that reset, then the draw f_710067a2c0 (the crash stack), so usage is per frame, not accumulated.
- [measured] No sign of the window state or the film: frame rate 111-116 fps and present times unchanged to the last 10 s
  (`nvn.gprof`, `hitch:`), no swapchain change after 2661 s, and the last 32 files opened are effect/model files
  (`ev01040100_l17..l19.wiefb`, `en010501`, `oj010011`), no movie. The crash is in real-time effect drawing; the film
  switch may follow right after the effect peak, but the movie path is not involved.

## Root cause
**The effect renderer's per-frame render-list arena (128 KiB, layout at main+0x6d91d0) overflows in this cutscene at 120 fps**;
the overflowing list nodes land in the adjacent `[X+0x7158]` float buffer, whose writer replaces the item pointers, and the
list draw f_71006a87e0 dereferences a pair of floats (mechanism: Investigation above).
- [measured, probe, 120 fps, game arena] frames of the opening cutscene (the agent-run repro, see Repro) need up to **169272 bytes** (165 KiB, run peak) against 131072:
  ~4 s of consecutive frames over the capacity, ~100 s into the cutscene; the crash followed 16 s later at the same site
  (`f_71006a87e0`, reading 0xffffffffffffffff, guest-83), so the scene reproduces from the title screen in about 3 minutes.
- [measured] Hypothesis 1 (more live items at 120 fps) is **refuted**: at 60 fps the same scene peaks at 168904 bytes
  (120 fps: 169272), also over 128 KiB. The overflow does not depend on the frame rate.
- [measured] **The cause is our `[xc1de] grass_distance` multiplier** (the user's question, 2026-12-11). The sandbox ini had
  draw x4, LOD auto (x4), grass x4, shadow maps x4. Run peaks of the opening cutscene at 120 fps with the probe (runs under
  `F:\Games\XB\work\sandbox\cutscene-crash\runs\`):

  | draw | LOD | grass | shadow | run peak (bytes) | run |
  |---|---|---|---|---|---|
  | 4 | auto (4) | 4 | 4 | 169272 (crash with the game's arena) | 20261211-185309 |
  | 1 | auto (1) | 1 | 1 | **21216** (no overflow, no crash, game's arena) | 20261211-191232 |
  | 4 | 1 | 1 | 1 | 21232 | 20261211-191858 |
  | 4 | auto (4) | 1 | 1 | 21056 | 20261211-192614 |
  | 1 | auto (1) | 4 | 1 | **169080** | 20261211-192228 |

  The renderer behind this arena draws the grass / flower billboards too: grass x4 (4x the radius, 16x the area) puts ~8x
  as many items into a frame. Draw distance, LOD distance, shadow size and frame rate make no difference. At the console's
  values the scene uses 16 % of the arena, so the game itself is fine; that it did not crash every time at grass x4 is the
  order of the neighbouring buffer's writer. The fix stays the same (enlarge, drop nothing: fewer grass billboards would
  change the look); the size now follows from the multiplier (see Fix).

## Fix
Investigation's plan for the fix (kept for reference): probe first, then enlarge the arena, do not drop effects (the user,
2026-12-11), capacity guard only as a backstop.

Done (`xc1de/src/features/fx_arena.cpp`, new feature module, installed from `boot.cpp`):
- `fn_register` on main+0x653c10, the vtable method the renderer list calls through a pointer (main+0x99c658): `ldr x0,
  [x0, #0x10]; b main+0x67a040`, where main+0x67a040 begins the frame (f_710067a1f0: X = `[[r+0x88]+0x20]`, offset reset) and
  draws the lists. Before the original runs, each X whose `[X+0x7150]` is still the game's arena (X0+0x382000, next buffer
  right after) gets an arena of its own from the kernel region and `[X+0x7150]` is pointed at it. The code at the eleven
  addresses it relies on is checked first (another build of main: not armed).
- Checked in the disassembly: only the nine allocators read `[X+0x7150]` (stores only at main+0x6d91ec, the layout, and
  main+0x61f750, another class); the reset writes only the offset; the old arena stays inside X0, so nothing goes stale.
  Nothing is dropped (the game's drop path is base == 0, never taken).
- `[xc1de] fx_arena_kb` (setting, default **2048** KiB = 16x the game's arena, the area grass x4 covers: a scene that fills the
  console's arena at grass x1 still fits at x4; the measured worst case, 165 KiB at the user's max settings, is 8 % of it;
  `0` = the game's 128 KiB arena). The block is 2 x the size (rounded to whole pages) plus a no-access page. Backstop: a frame
  past the size lands in the slack, is logged (W `fx arena full`) and the arena grows (u64 math, at most 64 MiB, E line once
  at the limit); a single frame past twice the size would hit the guard page (a clean fault instead of corruption). A
  drop-style guard inside the allocators would need new hook sites (a re-lift of main), not done.
- Blocks are reused (the kernel region's bump allocator has no free), but only on **positive evidence** that no X draws into
  them any more, never on a timeout (second review; two X in one block would bring the crash back, a leaked block costs 4 MiB):
  a grown arena's old block (X's base is the new one), the block of an X made anew at the same address (its constructor wrote the
  game's layout again, the only writer of `[X+0x7150]`), and the block of an X **replaced in its ctx**: X is reached only as
  `[ctx+0x20]` (ctx = `[renderer+0x88]`); the owner makes X (main+0x67d7a0: new 0x7280, construct, `str [ctx+0x20]`) and
  deletes it (main+0x67c794 / 0x67d830: teardown, delete, `str xzr [ctx+0x20]`), so when a ctx being drawn holds another X
  and no ctx seen holds the old one, the old X is unreachable. A free block is handed out after 8 more frame begins, best fit by
  size, and only if no X seen has its base inside it (else it is kept out for good, W once); an X whose base is neither the
  game's nor ours is left alone and its block is never handed out. Grown sizes double (g_size x 2^k, at most 64 MiB). A failed
  kernel allocation is logged 5 times at most and not retried for 1200 frame begins (the current arena stays).
  The teardown main+0x6d9470 (zeroes `[X+0x7168]`) was the preferred hook but is reached by direct `bl` only (main+0x67c794,
  0x67d830, and those callers directly too): hooking it would need a new `entryhook` site and a re-lift of main at Set up, so
  the ctx evidence is used instead. The 600-frame reap and its `[X+0x7168]` owner test are gone; kWords now also checks
  main+0x6d91dc..0x6d91e4 (the X0 store) and the owner's new / delete / `[ctx+0x20]` stores.
- Only entry path (review finding 4, checked in the disassembly): main+0x67a040, f_710067a1f0 and the reset main+0x6d94f0 each
  have exactly one direct caller (thunk -> 0x67a040 -> 0x67a1f0 -> 0x6d94f0), no adr/data reference to any of them; the
  thunk main+0x653c10 has one vtable slot (main+0xbb94c8, the only data word pointing at it); `[X+0x7150]` is written only
  at main+0x6d91ec (X's constructor) and main+0x61f750 (a stride-0x10 fill of another class). So every X goes through the hook.
- Not done (the brief): no scaling of grass or effects.

## Regression check
`tests/tt/event_theater_0026.tt` (title screen -> Event Theater path -> the opening cutscene in the sandbox, see Repro), probe on,
at the user's maximum multipliers:
`powershell -File tools\dev\agent-run.ps1 -DebugMode -Script tests\tt\event_theater_0026.tt -Seconds 420 -Set xc1de.fps=120,xc1de.grass_distance=4,gfx.shadow_scale=4`
(The runs below also set `xc1de.fx_arena_probe=1`, `xc1de.draw_distance=4` and `xc1de.lod_distance=auto`: draw and LOD distance were
removed in 08b1816 (issue 0032) and the probe is no longer in config/keys.tsv, so agent-run refuses them; the command above is the
current one, issue 0062.)
Final DLL (after the second review: positive-evidence block reuse, code of 2d442ba):
- Before (`xc1de.fx_arena_kb=0`): **FAIL**, `xc1de_boot_crash.txt`, last guest function f_71006a87e0 (stack through
  f_7100653c10, the hooked thunk), 20 W `fx arena overflow` lines, run peak 168904 of 131072.
  `F:\Games\XB\work\sandbox\cutscene-crash\runs\20261211-194852\summary.json`
- After (`xc1de.fx_arena_kb=2048`): **PASS**, 0 errors, run peak 169272 of 2097152, no `fx arena overflow` / `fx arena full`.
  X replaced twice in the same ctx (title -> game): both `X ... was replaced by ...` retired their block, the second new X got
  the first block back (0x7e0019e000): 2 blocks, 8200 KiB in all, 1 arena live.
  `F:\Games\XB\work\sandbox\cutscene-crash\runs\20261211-195206\summary.json`

Earlier DLL (after the first review, code of f38d24d):
- Before (`xc1de.fx_arena_kb=0` = the game's arena): **FAIL**, `xc1de_boot_crash.txt` at the reported site (last guest function
  f_71006a87e0), 20 W `fx arena overflow` lines, run peak 169080 of 131072.
  `F:\Games\XB\work\sandbox\cutscene-crash\runs\20261211-193038\summary.json`
- After (`xc1de.fx_arena_kb=2048`, the default): **PASS**, script to the end (300 s of the cutscene), 0 errors, run peak 169080
  of 2097152, no `fx arena overflow` / `fx arena full` lines; X rebuilt twice, old arenas reaped, 1 live.
  `F:\Games\XB\work\sandbox\cutscene-crash\runs\20261211-193349\summary.json`
- First version (1 MiB, before the review): before FAIL `runs\20261211-185309`, after PASS `runs\20261211-185637`; 60 fps
  PASS, peak 168904 `runs\20261211-190303`. Multiplier experiments: see Root cause.
- Not covered by agent-run: the minimized window (agent-run cannot minimize) and 未来を掴む者 itself (needs a save fixture):
  both are in the Verify steps.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->
- `[xc1de] fx_arena_probe` (debug key, `kDebugKeys`, `config/key-docs.tsv`): once a second `fx arena: max N / cap C bytes
  (frames, over 75 %, over cap; run peak)`. **Promoted**: kept as a documented debug key (it is how a heavier scene would be
  sized); costs nothing outside debug mode.
- W `fx arena overflow` (only with `fx_arena_kb = 0`, first 20) and W `fx arena full` (the backstop): permanent, not probes.
- `tests/tt/event_theater_0026.tt`: the scripted menu path to the cutscene (the regression check).

## Verify steps
1. 120 fps: title screen > Event Theater > メインストーリー > 第一章 > 未来を掴む者; watch it to the end once in the
   foreground and once minimized for a while: no crash, effects present (sparks, glows) as before.
2. Optional: the same with debug mode on and `[xc1de] fx_arena_probe = 1`: the log's `xc1de.fx` lines show a run peak well
   under the 2097152-byte cap and no `fx arena full` line.
3. Soak: 3 sessions with cutscenes at 120 fps without this crash.

## History
- 2026-12-11 15:41: new
- 2026-12-11 15:43: status triaged -> in-progress; branch  -> feature/cutscene-crash
- 2026-12-11 16:30: investigated (static, from the crash report): 128 KiB render-list arena overflow in the effect renderer; probe and capacity-guard fix proposed for xc1de-feature
- 2026-12-11 19:15: fix on feature/cutscene-crash (xc1de-feature): `features/fx_arena.cpp` gives each effect renderer a 1 MiB
  arena (+ slack and guard page); crash reproduced via agent-run (opening cutscene) before, gone after; 60 fps peaks the same
  (hypothesis 1 refuted)
- 2026-12-11 19:09: status in-progress -> fix-ready
- 2026-12-11 19:45: review fixes (page-rounded size, block recycling + reaping, bounded u64 growth, X0-keyed reuse, single entry
  path verified) and the multiplier experiment: grass_distance x4 is the cause (21 KiB -> 165 KiB); default arena 2048 KiB;
  before/after rerun at max multipliers (FAIL crash / PASS)
- 2026-12-11 20:00: second review fixes: blocks are reused only on positive evidence (grown, rebuilt at the same address, X
  replaced in its ctx), never on the 600-frame timeout; the teardown hook was not possible without a re-lift (direct calls
  only); best fit + doubling sizes; kernel allocation failures rate-limited and backed off. Before FAIL / after PASS rerun at
  max multipliers
- 2026-12-11 20:03: status fix-ready -> verifying
- 2026-12-12 17:10: status verifying -> resolved
