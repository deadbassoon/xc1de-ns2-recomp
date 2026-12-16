---
id: 0066
title: Memory partitions: survey the game's allocators (size, creation site, peak use) and one way to grow them behind [memory] settings
type: feature
status: verifying
severity: S3
area: runtime
found_in: dev@19a74e9
branch: feature/memory-partitions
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
The game carves fixed-size allocator partitions sized for the console's budget. Features that push past console limits keep hitting
them one at a time: the fx arena (0037, extra blocks linked from the runtime's kernel region), the grass cell pool (0057 -> 0064,
pool sets), the grass instance stream (0064, 6 -> 24 MiB, storage from the game heap fn 0x9bc9a0). Future work (more or longer
effects, draw distance, game-side higher-res assets) will hit more. The host has room: SetHeapSize grants several GiB lazily
committed (RT/src/mem/memory.cpp:195), and the runtime's own kernel region (4 GiB) is ~2% used. Not every limit is memory: count
fields (the grass list's u16), fixed arrays and handle limits need their own fixes.

Two parts:
1. **Survey (investigation)**: list the game's allocators/partitions: creation site, size, what lives in them, and peak use in play
   (title, Colony 9, a full field such as Gaur Plain, a busy battle, a cutscene). Output: a table in Evidence, ranked by how close
   to full each one runs, plus a probe (debug key) that logs each partition's high-water mark.
2. **One mechanism** to grow a partition behind `[memory]` settings: raise its size where the game creates it, or extend it from the
   kernel region (as fx_arena does), chosen per partition from the survey; features gate on what was reserved, so a lower-RAM target
   (Steam Deck) can choose smaller numbers. 0064's reservation (`[memory] grass_extra_mb` or its final name) is the first user and
   moves onto the mechanism; the fx arena follows.

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence
### Investigation 2026-12-15 (xc1de-investigator, part 1 survey; static only)
Tools: `work/fps120` disasm.py / bl.py / ptr.py on main_ns2.bin (+ reloc image), a call-site argument tracker (scratch); the
newest session log `F:\Games\XB\work\logs\play-1797296293.log` and 7 before it; RT `svc_memory.cpp`, `svc_info.cpp`, `memory.cpp`.
**No game run**: the coordinator held all agent-run games (user playing, Gaur Plain fixture to come). So no scene is measured
(title, Colony 9, Gaur Plain, battle, cutscene: all open); peak use below is the probe's job (Diagnostics proposed).
Addresses are main-relative.

1. [read in code] **The game's heap manager** (fns 0x9b9c00..0x9c0700). A table of up to 512 heaps, pointer at **[main+0xc28798]**
   (made in fn 0x9ba740 from a 7 MiB static bootstrap mspace at main+0xc287c0..0x13287c0; the word at 0x13287c0 is the
   manager's busy counter). Entry i (handle i+1) = table + i*0x560; valid bitmap u32[] at table+0xac000, heap count at
   +0xac044. Entry: +0x30 allocator object, +0x38 base, +0x40 size, +0x48 alloc count, +0x50 name (all "" in this build),
   +0xb8 parent handle, +0xc8 flags (+0x08 mutex). API: create fn 0x9bb3c0(&parent, size, name, flag, type, align, ., ., x8=&out)
   and its wrapper fn 0x9bb2e0 (type 1, or 3 when the parent is type 3); destroy fn 0x9bbae0 (40 callers); alloc by handle fn
   0x9bb7a0 (entries fn 0x9bc9a0 (&h, size, align, ...) 486 callers and fn 0x9bd720 (size, &h) 820 callers); free fn 0x9b9d00
   (4421 callers, finds the heap by address). An allocation that does not fit returns NULL: the failure hook fn 0x9a6c40 is an
   empty `ret` in this build, nothing retries, so a full heap shows up as a NULL use somewhere else.
2. [read in code] **Two heap kinds** (factory fn 0x9ba8e0):
   - **type 1 = hard partition**: a dlmalloc mspace (create fn 0x9b7f30, mparams at main+0xc26d70, magic 0x520e9848) over one
     fixed block carved from the parent at create time. Object 0x50 B, vtable main+0xbcd6f0: +0x30 mstate, +0x38 base, +0x40 size.
     mstate (dlmalloc 64-bit layout, confirmed by fn 0x9be6a0 = mallinfo): +0x10 topsize, +0x28 top, +0x40 magic, +0x358
     footprint, +0x360 max_footprint, +0x378 segment. Stats method vtable+0x88 (fn 0x9ba180 -> mallinfo walk, O(chunks)).
   - **type 3 = soft budget**: object 0x80 B, vtable main+0xbcd9c8; every allocation goes straight to the SDK malloc (fn
     0x966fe0) tagged with the heap; +0x30 bytes in use (atomic), +0x38 = +0x40 budget, +0x48 count, byte +0x4c enforce.
     Enforce is written only by fns 0x9bd1f0 / 0x9bd2b0 / 0x9bd370, called only on the two default heaps (from 0x160ad0 and
     0x9c6290), and is 0 after create: **type-3 budgets are labels, not limits**. Stats method vtable+0x88 (fn 0x9c0a90, cheap):
     {budget, budget-used, used, 0, percent}.
3. [read in code] **SDK malloc** (main+0x76f0 malloc, fn 0x966fe0) lives on nn::os VAMM pages. On its first region it maps 1 MiB
   pages until MapPhysicalMemory refuses, keeps the count at main+0xc1b6b8 / 0xc1b6c0, and frees them again (fn 0x969a40):
   that is the `MapPhysicalMemory (system resource exhausted) ... VammManager::AllocateMemoryPages` warning at ~4.4 s in every log
   [measured: 8 of 8 newest logs, same args 22dff00000, 100000], i.e. expected, not a fault. Its ceiling is the RT's
   `svc_total_memory()` = **10.5 GiB on Switch 2** (`[memory] app_memory_mb` overrides; RT svc_info.cpp:29/41, limit applied in
   svc_memory.cpp:707 physical_limit). The game never calls SetHeapSize [measured: no `SetHeapSize` line in the log], so
   RT/src/mem/memory.cpp's heap grant is not where XC1 DE's memory comes from. malloc keeps a live-bytes counter at
   **main+0xbfb248** (+1 count at 0xbfb250; malloc/free and the TLS allocator update both).
4. [read in code] **The heap tree** (creation sites; sizes are immediates unless noted):
   - Roots, fn 0x9c6290 from the config built in fn 0x71c0 (0x72f4..0x7314) and copied by fn 0x9b69a0 to main+0xc260b0:
     R_a [main+0xc26b10] type 3 (no base: SDK malloc), R_c [main+0xc26b14] type 3, **R_b [main+0xc26b18] type 1 over
     malloc(0x60000000) = 1536 MiB** (the size is `mov w8, #0x60000000` at 0x72f8). Default heap [main+0x1343414] = R_a child,
     size 0 (no budget); R_a child 0x11ffe0 [main+0x1343520]; R_c child 0x47ff80 (or 0x11ffe0) [main+0x1343524].
   - fn 0x160ad0 (from 0xe1bfc; handle struct = singleton main+0xc03000): from R_a, type 3 budgets 4 MiB (+0x20), 16 MiB (+0x30),
     32 MiB (+0x40), 320 MiB (+0x50), 0 (+0x60); **type 1 1024 MiB (+0x70, align 0x1000), made the default for new** (0x9bd1f0 /
     0x9bd370); from +0x60, type 3 budgets 12 MiB, 0xb1800, 0xc0000, 2 MiB, 128 MiB (+0x80..+0xc0).
   - fn 0x75b2a0 (from 0x75f2d0, the graphics system; sizes from a struct built there: 128 MiB, 1 GiB, 114 MiB, 10 MiB, 2/256K/3 MiB,
     512 KiB, 2 MiB, and 2/2/18/10/10 MiB read from rodata main+0xa0e4f0..0xa0e500): from R_b, **type 1 G0 = 1318.1 MiB**
     [main+0xc10120], children **170 MiB** [0xc10124], **1024 MiB** [0xc10128], **114 MiB** [0xc1012c], **10 MiB** [0xc10130];
     R_b child 512 KiB [0xc10138]; R_a type 3 5.25 MiB [0xc10134]. R_b keeps ~217 MiB unassigned. The device memory manager
     [[main+0xbe35d8]] (pools at +0x4490, +0x44e0, fn 0x75b6f0) sub-allocates in these; the grass instance stream (0064) is
     one of its buffers (fn 0x775bb0 -> 0x75b6f0).
   - fn 0x675c50 (renderer, singleton [main+0xc0fd10]): from R_a type 3 budget 51.95 MiB (0x33f4000, +8), children type 3 3 MiB
     (+0xc: the stream writer W object lives here), 4 MiB, 13 MiB, 1.5 MiB, 200 KiB, and **type 1 30.25 MiB** (0x1e40000, 0x6762bc).
   - Other create sites (parent/type resolve at run time): 0x5725f0 type 1 2 MiB; 0x985a40 type 1 640 KiB (+ 0x985a78);
     0x666b20 (4 MiB + 2 sized at run time), 0x7990d0 (0x208000 + 2), 0x7c0c70 (12.5 MiB), 0x7f96d0 (3 MiB + 2), 0x9b3c00
     (4.25 MiB + 1), 0x9b6da0 (0xfe0), 0x99b120, 0x781368 (run-time sizes).
   - Shutdown fn 0x9c64c0 destroys the roots and frees R_b's block.
5. [read in code, issues 0037/0057/0064] **In-object fixed pools** (inside one game allocation, not heaps): grass cell pool
   0x380000 (X+0x2000), effect arena 0x20000 (X+0x382000), instance stream 0x600000 (size u32 main+0xbf60d8, halves per frame)
   and the u16 per-list count. These are the only partitions seen running full so far (fx arena overflow 0037, cell pool dry at
   dense x4 0037, stream 2.1 of 3 MiB per frame at x3 0057).

| Partition (kind) | Created | Size | Holds | Peak in play |
|---|---|---|---|---|
| grass cell pool (in-object) | X ctor 0x6d8920 | 3.5 MiB | grass cells | ~0.75 MiB console ring, dry at dense x4 [measured 0037/0057]; extended by fx_arena pool sets |
| effect arena (in-object) | X ctor | 128 KiB | per-frame effect/grass lists | overflowed at radius > console [measured 0037]; 8 MiB from kernel region now |
| grass instance stream (gfx pool buffer) | 0x6dd980 | 6 MiB (2 x 3) | per-frame instances | 2.1 of 3 MiB at x3 [measured 0057]; 0064 grows to 24 MiB |
| R_b root (type 1) | 0x9c6290 | 1536 MiB | G0 + 512 KiB (+~217 MiB free) | not measured |
| G0 graphics (type 1) | 0x75b2a0 | 1318 MiB | 170 / 1024 / 114 / 10 MiB children | not measured |
| default game heap (type 1) | 0x160ad0 +0x70 | 1024 MiB | `new` with the default heap | not measured |
| renderer block (type 1) | 0x6762bc | 30.25 MiB | ? | not measured |
| small type-1 heaps | 0x5725f0, 0x985a40, ... | 2 MiB, 640 KiB, ... | ? | not measured |
| type-3 budgets (12) | 0x160ad0, 0x675c50, 0x9c6290, 0x75b2a0 | 4 MiB .. 320 MiB | soft, SDK malloc | not limits (finding 2) |
| SDK malloc (everything above) | nn::init / VAMM | 10.5 GiB ceiling (S2) | all of it | live bytes at main+0xbfb248, not read yet |

Ranking by how close to full: only the in-object pools have numbers, and they are the ones that ran full. The type-1 heaps are
sized for the console (12 GiB S2 with ~9 GiB for the app) and the PC grants more (10.5 GiB); whether any of them runs near full
in Gaur Plain / battle / cutscene is the probe's first question.
### Measurement plan (leg 2, runs not done yet; one run per scene, same DLL, `-DebugMode -Set memory.heap_probe=5`, `xc1de.fps=120`)
Read from the log: `grep xc1de.mem` -> the first `heap table` (sizes, all scenes), the last `heap summary` and the `peak grew` lines.
Every scene runs >= 90 s after the place is reached so one 60 s summary lands there. Check the place first (shot / `mpfmap` line).
1. **Title**: `agent-run.ps1 -DebugMode -Seconds 90 -Set memory.heap_probe=5` (no script, no save): the table at boot and the baseline.
2. **Colony 9**: `-Save colony9-shadow-tree -Script tests\tt\perf_rotate.tt -Seconds 150` (residential district, chapter 4; the fixture
   is slot 02 on disk but stored as load-menu slot 1 by the fixture mechanism; `colony9-commercial-1022` is the daytime alternative).
3. **Gaur Plain**: `-Save gaur-plain -Script tests\tt\perf_rotate.tt -Seconds 150` with `xc1de.grass_distance=1`, then once with
   `grass_distance=4` (the dense-grass case; 0064's pools and stream are the other users of the heap there).
4. **Battle**: no fixture or script reaches one yet. New `tests/tt/battle_0066.tt`: load `gaur-plain`, walk forward (as walk_grass.tt)
   to the nearest monster, press A to attack, then `@sleep` 60 s of auto-attack; the place check is a shot mid-fight. If the walk
   needs a user-saved spot, ask the user for a fixture "Gaur Plain next to a monster" (a gap to add to fixtures.tsv).
5. **Cutscene**: `-Script tests\tt\event_theater_0026.tt -Seconds 420` (Event Theater, the opening cutscene, from the title; it
   is the heaviest effect scene known).
Decision rule: a heap whose scene peak reaches >= 80% of its size is a part-2 candidate; the summary table goes into Evidence.

### Measurement 2026-12-15 (xc1de-feature, leg 2; probe `memory.heap_probe=5`, DLL of feature/memory-partitions, ini tests/ini/reference.ini)
Settings off defaults: `memory.heap_probe=5`, `xc1de.fps=120`, debug mode (+ `xc1de.grass_distance=1|4` for the Gaur runs). One run per scene,
folders `F:\Games\XB\work\sandbox\memory-partitions\runs\`: title 20261215-200126 (100 s), cutscene 20261215-202444 (event_theater_0026,
420 s, PASS), Colony 9 `colony9-shadow-tree` 20261215-203202, Gaur Plain d1 20261215-203509, d4 20261215-203837 (perf_rotate.tt, 220 s,
PASS; place checked: `mpfmap/ma0101` loaded; a first set at 150 s ended before PERF_END = FAIL and is not used). Battle: skipped (no cheap script).
**The probe's decoding is right on the real game**: 50 heaps at boot; the tree matches the survey (R_b 1536 MiB = heap 3, G0 1318.1 MiB = heap 12,
its children 170 / 1024 / 114 / 10 MiB = 14 / 15 / 16 / 17, default heap 1024 MiB = heap 25, renderer block 30.25 MiB = heap 37). Type-3
heaps exceed their budgets (heap 8 0.66 MiB budget, peak 13 MiB; heap 30 128 MiB budget, 506 MiB in the cutscene): confirms budgets are labels.
Peak MiB (percent of size) per scene; type 1 `used` = size - topsize, so G0 (12) and R_b (3) read full because their children are carved
out of them: read their children, not them. Type 3 with size 0 has no budget (soft heaps over SDK malloc; heap 2 = the default, ~4.1 GiB live):

| heap | type | parent | size MiB | title | cutscene | colony9 | gaur d1 | gaur d4 |
|---|---|---|---|---|---|---|---|---|
| 8 | 3 | 2 | 0.7 | 8 (1144%) | 27 (4041%) | 13 (2015%) | 13 (2012%) | 13 (1985%) |
| 30 | 3 | 24 | 128.0 | 2 (2%) | 506 (395%) | 2 (2%) | 7 (6%) | 7 (6%) |
| 34 | 3 | 32 | 4.0 | 0 (1%) | 7 (168%) | 1 (26%) | 1 (16%) | 1 (16%) |
| 9 | 3 | 2 | 4.2 | 7 (163%) | 7 (163%) | 7 (163%) | 7 (163%) | 7 (163%) |
| 26 | 3 | 24 | 12.0 | 14 (116%) | 14 (116%) | 14 (116%) | 14 (116%) | 14 (116%) |
| 22 | 3 | 2 | 32.0 | 12 (36%) | 34 (108%) | 21 (65%) | 23 (71%) | 23 (71%) |
| 47 | 3 | 45 | 12.0 | 6 (53%) | 7 (59%) | 13 (105%) | 12 (104%) | 12 (104%) |
| 43 | 3 | 42 | 10.0 | 9 (90%) | 10 (103%) | 9 (91%) | 9 (92%) | 9 (92%) |
| 12 | 1 | 3 | 1318.1 | 1318 (100%) | 1318 (100%) | 1318 (100%) | 1318 (100%) | 1318 (100%) |
| 35 | 3 | 32 | 13.0 | 5 (40%) | 13 (100%) | 8 (65%) | 8 (59%) | 8 (59%) |
| 49 | 3 | 2 | 12.5 | 12 (98%) | 12 (98%) | 12 (98%) | 12 (98%) | 12 (98%) |
| 6 | 3 | 2 | 1.1 | 1 (97%) | 1 (97%) | 1 (97%) | 1 (97%) | 1 (97%) |
| 37 | 1 | 0 | 30.2 | 27 (88%) | 27 (88%) | 27 (88%) | 27 (88%) | 27 (88%) |
| 3 | 1 | 0 | 1536.0 | 1319 (86%) | 1319 (86%) | 1319 (86%) | 1319 (86%) | 1319 (86%) |
| 40 | 3 | 39 | 4.0 | 3 (85%) | 3 (85%) | 3 (85%) | 3 (85%) | 3 (85%) |
| 29 | 3 | 24 | 2.0 | 0 (0%) | 1 (68%) | 1 (68%) | 0 (25%) | 0 (25%) |
| 23 | 3 | 2 | 320.0 | 203 (64%) | 203 (64%) | 203 (64%) | 203 (64%) | 203 (64%) |
| 14 | 1 | 12 | 170.0 | 105 (62%) | 105 (62%) | 105 (62%) | 105 (62%) | 105 (62%) |
| 32 | 3 | 2 | 52.0 | 30 (58%) | 30 (58%) | 30 (58%) | 30 (58%) | 30 (58%) |
| 46 | 3 | 45 | 2.0 | 1 (57%) | 1 (57%) | 1 (57%) | 1 (57%) | 1 (57%) |
| 44 | 3 | 42 | 3.0 | 1 (38%) | 1 (43%) | 1 (38%) | 1 (47%) | 1 (47%) |
| 25 | 1 | 0 | 1024.0 | 415 (41%) | 450 (44%) | 457 (45%) | 455 (44%) | 455 (44%) |
| 16 | 1 | 12 | 114.0 | 12 (10%) | 48 (42%) | 12 (11%) | 12 (11%) | 12 (11%) |
| 33 | 3 | 32 | 3.0 | 1 (23%) | 1 (39%) | 1 (24%) | 1 (24%) | 1 (24%) |
| 18 | 3 | 2 | 5.2 | 1 (14%) | 2 (34%) | 1 (26%) | 1 (24%) | 1 (24%) |
| 31 | 3 | 2 | 3.0 | 0 (5%) | 1 (34%) | 0 (16%) | 0 (15%) | 0 (15%) |
| 15 | 1 | 12 | 1024.0 | 168 (16%) | 211 (21%) | 172 (17%) | 172 (17%) | 172 (17%) |
| 17 | 1 | 12 | 10.0 | 1 (11%) | 2 (15%) | 2 (16%) | 1 (14%) | 1 (14%) |
| 2 | 3 | 0 | 0.0 | 3960 | 4171 | 4161 | 4143 | 4143 |
| 4 | 3 | 0 | 0.0 | 12 | 12 | 12 | 12 | 12 |
| 5 | 3 | 2 | 0.0 | 50 | 319 | 183 | 132 | 133 |
| 24 | 3 | 2 | 0.0 | 2 | 17 | 2 | 2 | 2 |

Reading (the peak is a max over 5 s samples of the whole session incl. load, so the title column is the load/boot baseline):
1. **Real hard limits (type 1), fullest first**: renderer block heap 37 (30.25 MiB) 88% already at the title and in every scene (load-time
   allocation, constant); G0 child heap 14 (170 MiB) 62% constant; default game heap 25 (1024 MiB) 41-45%; heap 16 (114 MiB) 11% but **42% in the
   cutscene**; heap 15 (1024 MiB) 16-21%; R_b/G0 have ~217 MiB / 0 spare (G0 is exactly its children). Nothing is close to full in play.
2. **Grass changes nothing here**: Gaur d1 and d4 differ by < 1 MiB in every type-1 heap, Colony 9 and Gaur are within 3 MiB of each other. The
   grass instance stream is a 6 MiB (this branch) pool buffer and its 24 MiB growth (0064) is small against heap 15/16.
3. **Only the cutscene moves things**: heap 16 12 -> 48 MiB, heap 15 168 -> 211 MiB, heap 25 +40 MiB, soft heap 30 2 -> 506 MiB (soft), heap 5
   (soft, no budget) 133 -> 319 MiB.
4. **Part 2 candidates, ranked**: (a) heap 37, the 30.25 MiB renderer block, 88% full from boot with nothing to spare: the first one to hit if
   renderer features (more draw lists, extra passes) are added; sized by an immediate at 0x6762bc, grow with the create-site entryhook (needs
   the user's re-lift). (b) heap 14 (170 MiB), 62%, constant: the headroom for game-side higher-res assets that go through this heap; its
   five rodata sizes (main+0xa0e4f0..0xa0e500) can be raised without re-lift. (c) default heap 25 and heap 16 (cutscene 42%): comfortable.
   (d) Not partitions: soft heaps and the SDK malloc (~4.2 GiB of 10.5 GiB) have headroom and `[memory] app_memory_mb`; no mechanism needed.
   Conclusion: no heap needs growing today; the mechanism (Fix A) is only for heap 37 / 14 once a feature needs them.

## Root cause
(Feature, so no defect.) Part 1 answer, measured (Evidence, 2026-12-15 runs): nothing in the game's memory runs near full in play. What limits it, hardest first:
1. In-object fixed pools (grass cell pool, effect arena, instance stream, u16 counts): already extended (0037/0057/0064).
2. Type-1 heaps (dlmalloc over a fixed block; a full one returns NULL silently): the renderer block heap 37 (30.25 MiB) is 88% full from boot,
   heap 14 (170 MiB) 62%, default heap 25 41-45%; the rest below 45% in every scene. Part 2 is split out (new issue "heap growth").
3. Type-3 budgets: labels, not limits; the SDK malloc (~4.2 GiB of 10.5 GiB, `[memory] app_memory_mb`) has headroom.
Heap 16 (114 MiB, a G0 child) is the GPU heap that 0064 grows by 22 MiB when `[memory] grass_extra_mb` is set: its native peak is 48 MiB (cutscene), so 0064's extra is headroom on top of ample headroom.

## Fix
Start with part 1 (xc1de-investigator). Higher-res textures are expected to be swapped host-side (Vulkan images), which costs VRAM,
not guest memory: confirm when that work starts, it does not depend on this issue.

**First step for xc1de-feature: the partition probe** (described here, not written; Diagnostics proposed below). Then one
measured run per scene (title, Colony 9 fixture, Gaur Plain once the user's fixture exists, a battle, a cutscene) decides which
partitions part 2 grows. Part 2's mechanism, proposed (not built):

- **A. Type-1 heaps: one entryhook on the create fn 0x9bb3c0** (`entryhook 71009bb3c0` in xc1de/sites/sites-main.txt; needs the
  user's re-lift). The hook looks up its return address (lr) in a table of known create sites (0x160c64 default heap, 0x75b33c
  G0, 0x75b3bc/0x75b3fc/0x75b43c/0x75b47c G0's children, 0x6762c0 renderer block, ...) and adds `[memory] <name>_extra_mb` to x1
  before running the function; it records the size actually granted per site (`granted(site)`) so features gate on it, not on
  the setting. Parents first: growing a G0 child must grow G0 and R_b by the same amount; R_b's size is an immediate in
  lifted fn 0x71c0 (`mov w8,#0x60000000`), so it is raised in the same hook at the root create (fn 0x9baec0 / 0x9bb3c0 from
  0x9c6290, or by scaling the malloc size at 0x9c62c0 with a second entry hook on fn 0x9c6290's malloc call) - one table, every
  level. Cost: host commit only for pages touched (VAMM pages commit per page, svc_memory.cpp:695), so a Steam Deck profile picks
  0 extra and pays nothing. The 5 rodata sizes at main+0xa0e4f0..0xa0e500 (2/2/18/10/10 MiB of the 170 MiB heap) are read from
  guest memory at run time, so they could be raised by writing rodata before fn 0x75f2d0 runs (no re-lift; G0 grows with them,
  R_b's ~217 MiB spare covers it) - only for those five.
- **B. In-object pools: keep the fx_arena way** (blocks from the RT kernel region linked into the game's own free list / pointer
  re-pointed), but move the reservation into one shared helper, `xc1de_mem::reserve(name, bytes)` over the kernel region
  (RT/src/kernel/svc_memory.cpp, mem::alloc_kernel), that the `[memory]` keys feed and that logs one line per grant; 0064's
  `grass_extra_mb` becomes its first user, fx_arena's arena and pool sets follow.
- **C. Type-3 budgets and the SDK malloc: no mechanism**; `[memory] app_memory_mb` already sets the ceiling (default 10.5 GiB on
  S2; a Deck profile may lower it, which lowers what malloc measures at boot, finding 3).
Not memory and not covered here: the u16 instance count per grass list, fixed arrays, the 512-entry heap table.

Regression check for part 2: the probe's table in an agent-run (Colony 9 fixture, `-Set memory.<name>_extra_mb=N`) shows the
grown size for that heap and the same peak; with the key at 0 the table matches the console sizes above byte for byte.


## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->

## Diagnostics added
`[memory] heap_probe` (debug key, seconds between samples, 0 = off), PROMOTED to a kept tool: `kDebugKeys` (RT/src/diag/config.cpp),
`config/key-docs.tsv` + `keys.tsv`, MODIFICATIONS.md, docs/DIAGNOSTICS.md section 4 (what it logs and how to read peak/size, type 1 vs 3).
Module `xc1de/src/features/mem_partitions.cpp` (+ `mem_partitions_rules.h`, unit-tested), channel `xc1de.mem`. Read-only, no hook, no guest call;
sampled from fx_arena's `wrap_draw` (needs `xc1de.fx_arena_kb` > 0). Type-1 peak = max of size - topsize (an upper bound); no summary at exit.
Nothing else was added.


## Verify steps
1. Nothing to check in normal play (the probe is off unless `[debug] enabled = 1` and `[memory] heap_probe` > 0).
2. Optional: with those two set, play a minute and read the `xc1de.mem` lines in the log: `heap table: 50 heaps`, then a ranked summary every 60 s.

## History
- 2026-12-15 14:14: new
- 2026-12-15 14:15: status new -> triaged
- 2026-12-15 14:26: status triaged -> in-progress; branch  -> feature/memory-partitions
- 2026-12-15 (xc1de-investigator): part 1 survey, static only (game runs held by the coordinator). Heap manager mapped (512-entry table at [main+0xc28798]; type 1 = dlmalloc over a fixed block, type 3 = unenforced budget over SDK malloc); tree with sizes and creation sites in Evidence; SDK malloc ceiling = RT svc_total_memory (10.5 GiB S2), the 4.4 s MapPhysicalMemory warning is malloc measuring it. No scene measured. Next: xc1de-feature writes the `[memory] heap_probe` probe, then one run per scene; part 2 mechanism proposed in Fix (create-site entryhook on 0x9bb3c0 + shared kernel-region reserve).
- 2026-12-15 (xc1de-feature, leg 1): merged dev; built the heap probe (`[memory] heap_probe`, mem_partitions.cpp/_rules.h, unit test) and wrote the per-scene plan under Evidence. Build ok, check.ps1 ok. No game run (machine time held for 0064). Next leg: the runs of the plan, then part 2.
- 2026-12-15 (xc1de-feature, leg 2): measured title, Colony 9, Gaur Plain d1/d4, cutscene (battle skipped); decoding correct; table + ranking in Evidence. No part-2 growth is needed yet.
- 2026-12-15 (xc1de-feature, wrap-up): merged dev (0064; fx_arena.cpp auto-merged, probe call kept at wrap_draw), probe promoted (DIAGNOSTICS.md, MODIFICATIONS.md), part 2 split into 0071.md, status fix-ready.
- 2026-12-15 (xc1de-feature, review round 1, two important findings, fixed): (1) Tracker kept a heap whose slot was freed, and a new heap in the same slot inherited its Peak: update() now forgets handles missing from the sample and resets the Peak when the allocator object, base or size changes. (2) read_heaps' unlocked loads race heap create/destroy (a sample could mix two heaps, e.g. type-3 used read from freed memory = a permanent multi-GiB peak): after the field reads the bitmap bit, object, base and size are read again and the heap is dropped if any changed; a type-3 used above the SDK malloc's mapped bytes (main+0xc1b6c0, ~10.7 GiB; the live counter at 0xbfb248 is NOT usable as a cap: it read 1546 MiB while heap 2 legitimately holds 3.9 GiB, found by the first re-run) or a type-1 top space above the size is not trusted (no peak recorded). Unit tests added for the dropped torn sample, the plausibility check, forgetting and the reset. Title run 100 s PASS: 20261215-204929 (settings: memory.heap_probe=5, xc1de.fps=120, debug mode), table decodes as before.
- 2026-12-15 (xc1de-feature, review round 2, three findings, fixed): (1) main+0xc1b6c0 is BYTES, not pages: fn 0x969a40 (disasm) adds 0x100000 to x23 per successful AllocateMemoryPages and stores x23 there; the summary line said "pages" (label wrong, scaling right): now logs "mapped N MiB", unit noted in the code and docs/DIAGNOSTICS.md. (2) read_heaps now returns the handles whose bitmap bit reads clear separately (`cleared`); Tracker forgets only those, a heap skipped for one sample (unreadable or torn) keeps its peak. (3) Only a changed allocator object or base resets a Peak; a size change keeps it (type-3 budgets are mutable) and the size is updated. Unit tests: skip keeps the peak, torn re-check keeps it, cleared bit forgets, size change keeps the peak. Title run 100 s PASS 20261215-205421 (memory.heap_probe=5, xc1de.fps=120, debug mode).
- 2026-12-15 (xc1de-feature, review round 3, two findings, fixed): (1) `rd` was is_mapped + memcpy (TOCTOU). The suggested SEH-guarded copy does NOT work in this DLL: with `__try/__except` around a volatile copy (noinline) an unmapped read reached the crash filter and ended the process (run 20261215-210539, "HOST EXCEPTION 0xC0000005 ... guarded_copy"), i.e. the `__try` is not honoured in this build (the earlier memcpy version had looked fine only because the optimizer dropped the unused copy in the self-test). Replaced by `ReadProcessMemory(GetCurrentProcess(), ...)`, which returns false for memory that is not there and raises nothing; is_mapped stays as a cheap pre-check. A start-up self-test logs "read guard self-test: 3 of 3 unmapped reads dropped" (addresses 0x8, 0x7000'0000'0000, 0x1000'0000'0000). Header comment updated. Worth a follow-up: RT's own `__try` users (tt_game.cpp guarded_copy, cheats.cpp safe_read) may be equally inert in this build. (2) `frame()` takes a try-lock (std::mutex): a second calling thread skips its sample. Not unit-testable (lives in the module with the runtime's logger). Title run 100 s PASS 20261215-210614 (memory.heap_probe=5, xc1de.fps=120, debug mode, 0 errors), table and peaks as before.
- 2026-12-15 (xc1de-feature, review round 4, two findings, fixed): (1) the re-check read the bitmap word twice, so one sample could put a handle in `cleared` and keep it in `hs`: the word is now read once (bits2) and that value decides both. (2) the mparams magic read was unchecked: a failed read or a magic of 0 would let a zeroed mstate (+0x40 == 0) pass; now `magic_ok` (read ok and non-zero) gates every type-1 heap (used_ok false, no peak) for that sample. Unit tests: bit flipping between reads (cleared and not kept), zero magic with a zeroed mstate, unreadable magic. Title run 100 s PASS 20261215-211117 (memory.heap_probe=5, xc1de.fps=120, debug mode, 0 errors); table and peaks as before (heap 37 87.7%, heap 25 40.5%).
- 2026-12-15 21:16: status fix-ready -> verifying
