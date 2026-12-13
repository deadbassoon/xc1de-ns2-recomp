# XC1 DE NS2: UI at the rendered frame rate (plan)

Branch `feature/xc1de-ui-fps` (off `dev`; needs the 120 fps hook of [xc1de-120fps.md](xc1de-120fps.md)).

At 90/120 fps the gameplay renders every frame, but the UI (HUD, menus, icons, text) still visibly changes at 30 Hz.
**Status (2026-12-10): merged into `dev` and parked.** `[xc1de] ui_lerp = 1` (off by default) interpolates the UI draws
that go through the eight +0x50s; A/B footage shows menus clearly smoother. To-do, picked up when something is noticed in
play: battle HUD still stepped (party gauge, palette's selected art; see Next 1), the node draws that bypass the +0x50s,
15 Hz animations, and the timed-B party gauge ring (game judgement untouched; with the lerp it is drawn ~17 ms later on
average, 33 ms at most, if it is lerped at all). `ui_probe = 1` is diagnostics only: turn it off for normal play.

The analysis below started as static analysis (2026-12-09). Addresses are `main` module offsets.
**[V]** = seen in the disassembly, **[I]** = inferred. Scratch scripts of the research: `dref.py` (code refs through GOT
slots), `vcall.py` (virtual-call sites), `strs.py` (strings referenced from a code range); they lived in the job temp
folder and should be copied to `work/fps120/` if needed again.

## Findings

### The UI logic already runs once per rendered frame [I, strong]

- **UI update**: the LayoutManager singleton `*0xbfbe88` (ctor `0x7990d0` from `0x25cac`, vtable `0xbbc3a0`) is registered
  in the scene manager (`0x653c70` -> `0x67bd60`, list at +0x9e8). Chain [V]: app vtable `0xb816e8` slot +0x50 `0x5700`
  -> `0x99c2c0` (at `0x5820`) -> vcall slot +0x58 at `0x99c614` -> `0x653be0` -> `0x6771a0` -> `blr` at `0x677a68` -> LM slot
  +0x10 `0x7996d0` (pointer-to-member thunk, `br x1`) -> state `0x799380` init / `0x7997d0` waiting for load / **`0x799870`
  running** -> `0x79c7a0`, `0x7b89c0`, `0x7b9680`, `0x7a33c0`.
- **UI draw**, in the same `0x99c2c0` call: slot +0x70 (`0x67a040` -> `0x67a2c0`) -> LM slot +0x20 `0x799710` starts job
  `0x9b1340(id)` whose callback is **`0x7993c0`** (registered by `0x9b2840` at `0x79935c`); slot +0x78 (`0x67a900` ->
  `0x67abe0`) -> LM slot +0x50 `0x799740` waits for it (`0x9b1ba0`).
- `0x99c2c0` and `0x6771a0` never read the tick flag [V], and UI code tests the tick itself (`0x79e424`, `0x79e46c`,
  `0x79e4a8`, `0x79fdb4`, `0x7b45f0` = vtable slot `0xbbce58`, `0x7b47b8` = slot `0xbbce60`), which only makes sense if it
  is called more often than the tick.
- Not settled: who calls app slot +0x50 (`0x5700`); not `0x9c7a80` / `0x9c7b80` / `0x9c7c40` (slots +0x40/+0x48/+0x60).

### `0x46b70` is the per-frame commit ("flip") dispatcher, not the UI update [V]

Reached every frame: `0x9c7ec0` -> `0x9c7c40` -> vcall slot +0x60 (`blr` at `0x9c7c70`) -> app slot +0x60 `0x5880` (state
3..8) -> `b 0x46b70` with app+0x210. Tick gate: `bl 0x972fd0` (w0 = 0, reads `[0xbe63f8]` = byte `0xc1d31b`) at `0x46b88`,
`tbz` to `0x46bec`. On a tick: `0x6580`->`0xdab0`, `0x67c0`->`0x28e70`, `0x66a0`->`0x25dd0` (tail-calls **`0x7995c0`**, the
UI index advance), `0x5da0`->`0x39330`->`0x99c840` (scene flip; vcall +0x88 at `0x99cb70` -> `0x67b9c0`), `0x6b20`->`0x16fc0`.
Otherwise: `0x39340`->`0x99ce30` and `0x17010`. All direct BL.

The game update (app slot +0x48 `0x5480`: dt into [app+0x220]) goes `0x46190` -> `0x46490`, tick-gated at `0x464c8`; the
layout module's entry there, `0x25dc0`, is `ret`.

### What holds the UI at 30 Hz: commit and buffer rotation [V]

- **`0x7995c0`** (ticks only): fps and 1/fps at LM+0x6c/+0x70 (ctor seeds 30 and 1/30 from `.rodata 0xa058d8`); write slot
  **`0xc10360`** (0/1 at 30 fps, else 0/1/2); read slot **`0xbf7c18`** = previous write slot. Every reference to both lies
  in `0x798d30..0x7b8a18`: UI-only.
- **Node commit `0x79e260`** (from node virtuals +0x28/+0x30): every call copies the pending block node+0x110 (flags +0x44)
  into node+0x328..0x3dc; only on a tick moves resources from node+0x420[w] / +0x440[w] into +0x438 / +0x458 (the "swap" at
  `0x79e420..0x79e4dc`; old ones freed by `0x7b7070` (0x38 bytes) / `0x7b8820` (0x50 bytes)). Pending flags are cleared at
  `0x79e53c` when fps == 30, else they accumulate and `0x7b45c0` / `0x7b47a0` commit them on the tick.
- **Render-side node state is a ring at node+0x120 + i*0x50** (2 or 3 entries), indexed `(n + [*0xbfb4a8+0x1a9] - 1) % n`
  (getters `0x79f9a4..0x79f9e8`). `+0x1a9` is the **device-wide** index, advanced on ticks only by `0x9b4950` (gate
  `0x9b49c8`) and read by 3D code too (`0x657f84`, `0x6b19fc`, `0x72c7d8`, ...).
- When fps != 30, `0x9b4950` also runs every frame: `+0x1aa` advances mod 3, `+0x1ab` = (1a9+2)%3, `+0x1ac` = (1a9+1)%3, and
  jobs `[+0x2480]` / `[+0x2484]` run: very likely the engine's own 3D interpolation between the two committed slots [I].
  The UI takes no part in it.

### UI animations step by the nominal frame time, not a fixed 1/30 [V]

Step = `[LM+0x70] * [LM+0x84] * node[+0x414]` (1/fps x global speed x node speed), in `0x79ff90` / `0x7a0770`; time
advances at `0x79fd6c` (clamped to the end). At fps != 30 a start sync: node+0x498 = 1 multiplies the first step by fps/30
(`0x79fdd8..0x79fe04`), state 2 waits for the previous-tick flag (`0x972fd0(1)` at `0x79fdb4`), then 1/fps per call. No
inline 1/30 (`0x3D088889`) in `0x780000..0x7c0000` (the two at `0x7e3f30` / `0x7f5ea0` are effect code). So the UI does
not run fast at 120 fps, and **rebuilding the lists every frame would not help**: the renderer reads the ring slot the
per-tick device index picks.

### Hookability

- Wrappable (vtable / pointer reached): `0x5480`, `0x5700`, `0x5880`, `0x653be0`, `0x7996d0`, `0x799870` (via `br`),
  `0x7993c0`, `0x7b45c0`, `0x7b47a0`; layout-node virtuals +0x28 `0x79eb10`, +0x30 `0x79ee70`, +0x60 `0x7a06a0` /
  `0x7a0d80`, +0x68 `0x79ff90` / `0x7a0770` (vtables `0xbbc680..0xbbcd50`).
- Direct BL only (need sites + re-lift): `0x7995c0`, `0x972fd0`, `0x79e260`, `0x79fcb0`, ring getters `0x79f7d0`,
  `0x79f8c0`, `0x79f9a4`, `0x7a0110`, `0x7a01b4`.

## Approaches

- **a. Commit and rotate every frame** (rejected): needs the tick check forced true for UI callers only (midhook on
  `0x972fd0`'s `ret` `0x972ff0`, keyed on lr), `0x7995c0` per frame, and the ring index is the shared device `+0x1a9`:
  rotating it per frame breaks 3D, not rotating it writes a slot the GPU may be reading, and the per-frame resource swaps
  free objects still in flight.
- **b. Keep 30 Hz logic, interpolate at draw time** (chosen): with three ring entries, w (being written), r (last committed)
  and r-1 are intact, so draw lerp(ring[r-1], ring[r], alpha), the scheme the engine appears to use for 3D through
  `+0x1ab` / `+0x1ac`. alpha from the tick accumulator `0xc1d31c` (~ 1 - acc*30) or the per-frame `+0x1aa`.
  - Without a re-lift: wrap the node draw virtual or the draw job `0x7993c0`; write the lerped values into ring[r], call the
    original, restore.
  - Cleaner, with a re-lift: midhooks at the ring getters' returns (`0x79f7d0`, `0x79f824`, `0x79f8c0`, `0x79f914`,
    `0x79f9a4`, `0x79fa18`, `0x7a0110`, `0x7a01b4`) pointing x0 at a host copy with the lerped entry.
  - Needs the 0x50-byte entry mapped (+0x28 a q-vector, +0x44 flags, rest unknown); lerp only continuous fields (position,
    scale, alpha), snap on discrete changes and flag bits.
  - Costs: one more tick of UI latency (~33 ms); menus that jump elements need a skip rule; cursor and text stay 30 Hz.
- **c. A per-system rate field**: none for the commit rate. LM+0x6c/+0x70/+0x84 only scale the animation step.

### The layout node, its rings and its GPU data (second session, 2026-12-09) [V unless marked]

- **Node ctor `0x79dca0`**: two 3-entry rings of 0x50-byte objects (vtable from GOT `0xbe4b08`, slot 0 = copy-from): ring A
  at node+0x120 with `node+0x118` = &A[`+0x1a9`] (per tick), ring B at node+0x210 with `node+0x110` = &B[`+0x1aa`] (per
  frame). Entry fields mirror the node's **base block at node+0x328**: +0x08 position xy (flag bit 1), +0x10 rotation (bit 3),
  +0x14 scale xy (bit 2), +0x1c/+0x20 (bit 4), +0x28 colour rgba (bit 5, alpha at +0x34), +0x38/+0x40 (bit 6); flags at
  +0x44. So the "0x50-byte entry" of step 2 is mapped statically: entry + 0x08 = base + 0x00.
- **Commit `0x79e260`** copies the flagged fields of B[cur] (this frame's pending changes) into the base block on every call.
- **Getters** `0x79f7a0` (position), `0x79f890` (scale), `0x79f980` (colour): A[cur] if flagged, else A[(`+0x1a9` - 1) % n]
  if flagged, else the base block. Setters `0x7a00d0` / `0x7a0170` flag A[cur] and write node+0xe4 = `+0x1a9` % n and
  node+0x3e0[`0xbf7c18`] (GOT `0xbe4a90`).
- **Resources**: +0x420[w] / +0x440[w] use w = `0xc10360` (GOT `0xbe4ab0`). +0x438 is the running **animation** (0x38
  bytes, stepped by `0x7b70c0(anim, node+0x328, step)` and freed by `0x7b7070` when it ends); +0x458 is a 0x50-byte object
  (`0x7b8820` dtor, `0x7b8880` start). The tick-only swap thus starts queued animations on a tick.
- **Node update = virtual +0x28 `0x79eb10`** (shared by most node vtables in `0xbbc680..`): pending flag bits 12..15 ->
  node+0xe8, speed node+0x410 -> +0x414, commit, animation step (step = `[LM+0x70]*[LM+0x84]*speed`, 0 when node+0xe8 has
  0x200), then the node's 2x3 transform from position, rotation (sin/cos `0x9d1360` / `0x9d1370`), scale, int16 layout
  offsets node+0x384..0x38a and the screen scale `[[0xbce808]+0x48]+0x644`; then virtual +0x50(node, arg2, matrix, colour
  node+0x348) and +0x40(node, arg1, 1).
- **GPU data**: e.g. the type with vtable `0xbbc770` (+0x50 = `0x7a75f0`) writes its transform, already in NDC (scaled by
  `+0x654` / `+0x658`, offset -1 / +1), into **node+0x4d8[`0xc101a0`]** (getter `0x76db70`). `0xc101a0` (GOT `0xbe3910`) is
  the 2D renderer's own 0/1 buffer index: `0x75f470` flips it (and cycles `0xc101a4` 0..2, writes `0xbf7550` = the other)
  when the byte `[[0xc0fd40]+0x6020]+0x5763` is 1; it is called from `0x9729f0` in the present path `0x9c7e40` (skipped
  when `0x9b3420` returns true), main loop `0x9c7ec0`.
- [I] So per-frame visual motion needs (1) `0x79eb10` running per frame with a per-frame step, and (2) the +0x50 writes
  reaching a buffer the GPU reads that frame. Which of the two is the 30 Hz one is what the probe below answers.

### Probe run 1 (2026-12-10, `play-1796889878.log`, Colony 9 at 116 fps) [measured]

- `app+0x60` commit, LM update thunk / running, draw start, **UI draw job: 116/s each = every frame**. The UI logic and its
  draw are per frame, as inferred.
- Tick byte 30/s; `0xc10360`, `0xbf7c18`, device +0x1a9 / +0x1ab / +0x1ac change 30/s; **+0x1aa and the 2D buffer index
  `0xc101a0` change every frame** (116/s, at the commit and at the draw job). So the 2D GPU buffer already flips per frame:
  it is not what holds the UI at 30 Hz.
- **Node +0x28 is almost never called** (0, once 348 and 219 a second); **node +0x30 `0x79ee70` runs ~74,000-208,000 a
  second** (~640-1800 nodes a frame), `0x7a0770` likewise, `0x79ff90` never. +0x30 is +0x28's per-frame twin: same
  pending-flag handling, commit, animation step on node+0x328 and transform, but under a parent matrix (arg x1, +0x58 /
  +0x5c / +0x60 / +0x64) and stored in the node (translation node+0x3f8, rest +0x400), then `0x79f1e0`. The base-change
  count of run 1 watched +0x28 and so says nothing.
- Probe changed for run 2: the base tracking and the 24-call node trace now sit on +0x30, the per-second line counts
  base changes on tick frames vs all frames ("node +0x30 base changed N (on tick frames M of K calls)"), and the trace
  shows the transform translation (`xf`). Reading: if changes fall only on tick frames, the values feeding the UI (game
  state, setters into ring A, queued animations) arrive at 30 Hz and approach b (interpolation) is the way; if they fall on
  every frame, the UI's own motion is already per frame and the 30 Hz look comes from elsewhere (what the draw reads).

### Probe run 2 (2026-12-10, `play-1796890337.log`) [measured]

- Node +0x30 runs 74,000-180,000 times a second, but **its base block (node+0x328..0x357) almost never changes inside
  the call**: 0-10 calls a second, none on tick frames, while the HUD was moving. The one node traced set its alpha to 0.5
  once and then stayed still. So the moving HUD is not driven by the layout animation / commit path that +0x30 runs.
- `0x7a0770` ("+0x68 anim b", 300,000 a second) is not an update: it returns the animation step `[LM+0x70]*[LM+0x84]*
  node+0x414` (0 when paused, node+0xe9 bit 1 or [node+0x4f0] bit 1). The step is per frame (1/fps).
- The 24-call trace was cut after 9 entries: the logger truncates long lines.
- Probe changed for run 3: per node, what +0x30 hands to the draw (transform node+0x3f8..0x40f, colour node+0x348..0x357)
  is compared with the node's previous call, whatever changed it in between; changes are counted on tick frames vs all,
  with a histogram of the gap in frames since that node's previous change ("gaps 1/2/3/4/5/6+": 1 = per frame, ~4 at
  116 fps = the 30 Hz tick). The node trace now logs one line per call.

### Probe run 3 (2026-12-10, `play-1796890956.log`, menus opened and closed repeatedly) [measured]

- The user's 30 Hz complaint is **menu box movement and menu open / close animations** (most visible at 4K).
- Even then, the +0x30 output of the base node type (`0x79ee70`; transform node+0x3f8.., colour node+0x348..) changed
  only 0-64 times a second, and no node changed twice within 6 frames. So these nodes do not carry the menu motion.
- Why, statically: the draw `+0x38` (`0x79f4c0`) composes the parent's matrix and colour (draw context x1+0x40 / +0x48)
  with the node's local transform and calls `+0x50(node, ctx, 2x3 matrix, colour)`. A moving menu box can be one moving
  parent or group with static children. Five node types have their own +0x30 / +0x38 (vtables `0xbbc760`, `0xbbc7d0`,
  `0xbbc8c0`, `0xbbcc50`, `0xbbccd0`: +0x30 `0x7a7aa0`, `0x7a9390`, `0x7ab750`, `0x7b1660`, `0x7b3420`), with the
  same base / transform fields. The setters at `0x79f600..0x79f750` (position, rotation, scale, +0x1c, colour, +0x38,
  matrix) write into **ring A's entry `[node+0x118]`, indexed by the per-tick +0x1a9**. `0x79e560` (node+0x103 modes
  1 / 2) projects world-anchored UI.
- Probe changed for run 4: it measures **what is drawn**. Wrappers on the eight +0x50 implementations (`0x7a75f0`,
  `0x7aa000`, `0x7ac3a0`, `0x7acae0`, `0x7ad600`, `0x7add80`, `0x7ae3f0`, `0x7ae9d0`; the default `0x7b40f0` is a
  shared `ret` and left alone) compare each node's matrix and colour arguments with its previous frame ("drawn (+0x50
  args): ... gaps 1/2/3/4/5/6+"); the +0x30 output is still counted ("+0x30 output"). The 24-draw trace follows the first
  node whose drawn values change, one log line per draw. +0x28 and the +0x68 step getters are no longer wrapped.

### Probe run 4 (2026-12-10, `play-1796891352.log`, menus) [measured]: the cause

- While menus open, close and move, the values nodes are drawn with (+0x50 matrix and colour) change with a **gap of 4
  frames** at 116 fps (gaps histogram dominated by "4", the rest 5 / 6+), i.e. **menu fades and slides advance on the 30 Hz
  tick**. Traced examples: a fade with alpha 0.004 -> 0.012 -> 0.020 -> 0.031 -> 0.039 -> 0.047, one step per 4 frames;
  a blink between alpha 0.325 / 0.659 every 4 frames; a fade-out with a small x slide, one step per 4 frames.
- Some UI does move every frame already (a node whose x advanced ~0.0008 every frame at 94 s; stretches with gap 1 only).
  So the draw path itself is per frame; only the tick-stepped layout animations are 30 Hz.
- The drawn change sits 0-2 frames after the device +0x1a9 rotation, consistent with the animation results being written
  to ring A (indexed by +0x1a9) by the setters `0x79f600..`.
- Hence approach b, done at the draw: **`[xc1de] ui_lerp = 1`** (commit after `17e8142`). The +0x50 wrappers keep each
  node's last two tick values and draw the lerp between them over one tick period of host time (1/30 s), putting the
  arguments back after the call. Pass-through: nodes changing on consecutive frames (already per frame), nodes not drawn
  the frame before, and jumps over `ui_lerp_snap` (default 0.25 in the matrix's units). Without `ui_probe` it wraps only
  the frame commit and the eight +0x50s and logs a summary every 10 s; with the probe the per-second line gains "lerp:
  draws / blended / snapped / per-frame". Cost: one tick (~33 ms) of latency on animated UI.

## Next

1. **Interpolation first test: installed with `ui_lerp = 1` and `ui_probe = 1`, not yet run.** Check menus at 4K for
   smooth fades / slides, and for wrong results: elements sliding that should jump (cursor between items, page changes:
   lower `ui_lerp_snap`), smearing, text or icons out of place, a frame of an old position when something reappears.
   A/B with `ui_lerp = 0`.
   **First look (2026-12-10, `play-1796920291.log`)**: the user saw no difference by eye at 4K. The log says the lerp
   works as designed: during menu animations ~4 blended draws per tick change (e.g. 1222 changes, 4466 blended a second),
   no snaps. Checked statically that the blend can reach the screen: the +0x50 at `0x7a75f0` reads the matrix at once and
   writes the node's GPU block `0x76db70` = `node+0x4d8[[0xc101a0]]`, and `0xc101a0` flips every frame (run 1), so putting
   the arguments back after the call is harmless. So the question is whether it shows on screen, measured from footage:
   - **F10 toggles the lerp live** (needs `ui_lerp = 1` at boot; logs "ui lerp: F10 -> ON/OFF"), so ON and OFF are
     compared in one session and scene.
   - `F:\Games\XB\work\tools\uicap\capture.cmd <name> [seconds]`: the primary monitor via ffmpeg ddagrab (only new frames,
     so one captured frame = one present) to `work\caps\<name>.mkv`, HEVC NVENC, plus `<name>.mkv.start` (unix time).
   - `uicap.py cadence <clip> --log <play log>`: ffmpeg's frame difference averaged over a 32x18 cell grid; per cell the
     gaps in frames between changes, split at the F10 toggles. 30 Hz stepping at 116 fps = gaps 3-5; it should fall
     sharply in the ON stretches. `--cells` prints the map of stepped cells. `uicap.py slowmo <clip> <out> --from --to`
     writes a stretch at 1/4 speed with the frame number burned in.
   **A/B run (2026-12-10, `play-1796930302.log`, by eye)**: F10 toggled 5 times, each took effect at once (blended 0 while
   OFF). The first OFF stretch (28.7-39.1 s) had no UI changes at all, so it compared nothing. About half of the drawn
   changes come 6+ frames apart (15 Hz animation or one-off jumps; the histogram does not separate them); the lerp only
   smooths 15 Hz steps for one tick. ~20-24 node +0x38 draws a frame reach none of the eight +0x50s.
   **A/B with footage (2026-12-10, `play-1796931539.log`, `caps\uiab.mkv`) [measured]: the user saw an obvious difference,
   "looks good".** `uicap.py cadence` (32x18 cells, 101-103 fps captured of 116): share of cell changes 3-5 frames apart (30 Hz
   stepping): ON 2.7% (4 s) / OFF **14.5%** (15 s of menus) / ON **5.6%** (34 s) / OFF 4.1% (10 s, mostly per-frame motion:
   gap 1 = 92%, so it dilutes). Still stepped with the lerp ON: the top-left corner (cells 0-1,0-1) and bottom centre
   (15-17,14-16), also in the last OFF stretch: next lead (nodes outside the eight +0x50s, or 15 Hz animations).
   From frames of the clip: the top-left cells are the host's FPS overlay (not the game) plus the left end of the party
   gauge in battle; the bottom centre is the battle palette's selected art (yellow ring). Both are battle HUD, which the
   lerp does reach in part (log 86-99 s: 400-2260 blended a second), but ~21 node draws a frame (more in battle, up to ~53)
   still reach none of the eight +0x50s. Next: log screen position (matrix tx/ty) of stepped nodes and the vtables of the
   node draws that bypass the +0x50s, run in battle with the palette up and a timed-B party gauge prompt.
2. Counting experiment: runs 1-4 done (above). `[xc1de] ui_probe = 1` (commits `3c05dd9`, `f419882` and the boot call that was missing from both,
   `ui_probe::arm` in `xc1de_boot.cpp`). Pass-through `fn_register` wrappers count calls of `0x5880` (frame commit),
   `0x7996d0`, `0x799870`, `0x799710`, `0x7993c0`, node `+0x28` / `+0x30`, `0x79ff90` / `0x7a0770`. At the frame commit and
   at the draw job it samples the tick byte, `0xc10360`, `0xbf7c18`, `0xc101a0`, device +0x1a9..+0x1ac and counts changes.
   Log lines (`play-*.log`): `ui probe /s:` once a second (calls per second, then `at commit:` / `at draw:` tick and change
   counts, then "node +0x28 calls that changed the base"); every 10 s `ui probe: sequence at ...` (24 consecutive samples)
   and `ui probe: node 0x..., 24 calls of +0x28` (one animating node: frame, tick, ring entries, base values, CHG).
   Read it as: `app+0x60` per second = fps; if node +0x28 calls / fps stays constant at 120 the node update is per frame;
   whether `gfx` changes 120/s or 30/s at commit says whether the 2D buffer flips per frame; the node trace shows whether
   its position / alpha change every frame (CHG on consecutive frames) or only on ticks.
2. Depending on 1: if the node update and its base values already move per frame but the GPU buffer flips per tick, the
   fix is on the 2D renderer flip (`0x75f470` gate byte `+0x5763`), not an interpolation. If the base values only move on
   ticks, go on with approach b (lerp between A[r-1] and A[r], or between successive base blocks).
3. Prototype the fix in a wrapper (no re-lift); decide on getter midhooks for the final version.

## Handoff (2026-12-09, from the perf session)

State this branch starts from (dev merged in at `e33e301`):
- **dev** has the load guard (vtable + model-update + unmap SVC, `xc1de/src/xc1de_boot.cpp`, `arm_load_guard_ns2`), the perf
  work (`docs/plans/xc1de-perf.md`: lift compiled with fefw-recomp's helper headers, -O2 native, `[input] directinput`), the
  profiler window labels and named lifted frames, and the save-picture trace. Colony 9 now runs 113-116 fps at the 120 cap.
- **The install (`F:\Games\XB`)** runs dev: exe rebuilt by Finish upgrade with the new headers (23:24), `xc1de_rt.dll` from
  dev at 23:38 (in `app\runtime` and beside the exe). Backups: `backup-pre-loadtrace-20261209\`.
- **`nxrt.ini`**: `[xc1de] fps = 120`; `[prof] sample_hz = 1000`, `sample_window_s = 10` (still on: comment out when not
  profiling); `[nvn] trace_tex_size` commented out; `[input] directinput = false`; `[kernel] wait_stats = 0`.
- **Building**: the runtime DLL with `F:\Games\XB\work\tools\build-dll-full.cmd <worktree root> <build dir>` (clang-cl,
  Ninja; run at low priority); hooks in `xc1de_boot.cpp` need only the DLL, no re-lift. Install the DLL to both
  `app\runtime\` and beside the exe, only while `xc1de_boot.exe` is not running, then
  `app\tools\python\python.exe -I app\engine\xc1de_setup.py --check-manifest --repo F:/Games/XB/app --install F:/Games/XB --cpu x86_64+cx16+fma --package`
  must say `ok: true`. Playable DLLs come from dev-based branches only.
- **Analysis tools** (`F:\Games\XB\work\tools\`): `slice.py <folded> t0 t1 thread` (busy/self/inclusive), `tree.py`,
  `fnshare.py <folded> t0 t1 f_<va>`, `pumpstk.py <folded> t<N> thread marker`, `nso_text.py` / `nso_seg.py` (main's .text /
  any segment bytes from the NSO), `arm\main_text.o` (main's .text as an aarch64 ELF for `llvm-objdump --start-address`),
  `blend-bench\` (harness that runs one lifted function against variants, bit-compares, and times it). The profile
  goes to `F:\Games\XB\work\prof\samples-o2.folded`, the play logs to `F:\Games\XB\work\logs\play-*.log`.
- Shell note for worktree sessions: the guard refuses compound shell commands that `cd` around; use plain separate commands.

## Handoff (2026-12-09, second UI session)

- **Worktree** `.claude/worktrees/xc1de-ui-fps` on this branch. Its `third_party/fefw-recomp/tools/textures/third_party`
  (ignored, 748 MB) was copied from the dev worktree: without it the DLL configure fails ("no ASTC transcoder").
- **Build dir** `C:\Users\elija\.claude\jobs\cf358f83\tmp\uibuild` (job temp: gone with the job; a new full build takes
  ~10 min at low priority).
- **The install runs this branch's DLL** (with the boot call fix, both copies, manifest check ok) with `ui_probe = 1` under `[xc1de]`
  in `nxrt.ini`. Backups of the dev DLL, map and `nxrt.ini`: `F:\Games\XB\backup-pre-uiprobe-20261209\`. To go back: copy
  that DLL to `app\runtime\` and beside the exe, and remove the `ui_probe` lines.
- Static-analysis helpers, copied to `F:\Games\XB\work\tools\`: `dis.sh <start> <stop>` (main's .text via llvm-objdump), `nso_q.py <nso> <addr>
  [n]` / `nso_q.py <nso> find <value>...` (8-byte words of any segment; GOT slots hold their targets in the file),
  `gotuse.py <all.s> <got>` (code that loads a GOT slot and its uses); the first session's `dref.py` / `vcall.py` / `strs.py`
  are in `work\tools\ui-research\` (they need a relocated image and helper modules that were not kept).
