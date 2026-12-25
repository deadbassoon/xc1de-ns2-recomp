# Memory and heaps

Survey issue 0066 (merged on dev, part 1 static plus a measured leg 2); growth work is its part 2, issue 0071. Conventions: [README.md](README.md).
Related: in-object pools in [renderer-fx-arena.md](renderer-fx-arena.md); the heap-16 growth of 0064 (`[xc1de] grass_dense` above 1.5, issue 0056: the GPU heap grows by the stream's size less the game's, +4 MiB) is in the same file.
Open: battle scene not measured (no cheap script); the allocator-object internals behind a heap record's +0x30 beyond the two kinds; the other grid-teardown callers; 0070 (SEH `__try` guards in the runtime may not catch) affects any probe that relies on a guarded read.

## Heap manager (fns `0x9b9c00..0x9c0700`) [read] (0066)

- Table of up to 512 heaps, pointer at `[main+0xc28798]` (made in `0x9ba740` from a 7 MiB static bootstrap mspace at `0xc287c0..0x13287c0`; the word at `0x13287c0` is the busy counter).
  Entry i (handle i+1) = table + i*0x560; valid bitmap u32[] at table+0xac000, heap count at +0xac044. Entry: +0x30 allocator object, +0x38 base, +0x40 size, +0x48 alloc count, +0x50 name (empty in this build), +0xb8 parent handle, +0xc8 flags, +0x08 mutex.
  **Two pointers to the manager, both kept** (0066 settled neither): 0066 / the probe read `[main+0xc28798]` directly (`kTablePtr`) and decode record i-1 = table + i*0x560 with base +0x38, size +0x40, parent +0xb8; this was [measured] right on the real game (50 heaps, sizes match the creation sites).
  0064 / fx_arena.cpp reach the same manager as `[[main+0xbe6af0]]` (`kHeapTable`, "fn 0x9bd190: id i's record M + (i-1)*0x560", size +0x40) and read the heap's base at +0xb0 in prose (that offset is not what the probe uses). [guess] `main+0xbe6af0` is a data cell holding the address of `0xc28798` (same manager); the base offset +0x38 (probe, measured) vs +0xb0 (0064 text) is unresolved.
- API: create `0x9bb3c0(&parent, size, name, flag, type, align, ., ., x8=&out)`, wrapper `0x9bb2e0` (type 1, or 3 when the parent is type 3); destroy `0x9bbae0` (40 callers); alloc by handle `0x9bb7a0` (entries `0x9bc9a0(&h,size,align,..)` 486 callers, `0x9bd720(size,&h)` 820 callers);
  free `0x9b9d00` (4421 callers, finds the heap by address); base/size queries `0x9bd130 / 0x9bd190`. An allocation that does not fit returns NULL; the failure hook `0x9a6c40` is an empty `ret`.
- Two heap kinds (factory `0x9ba8e0`):
  - **type 1 = hard partition**: dlmalloc mspace (create `0x9b7f30`, mparams at `0xc26d70`, magic 0x520e9848) over one fixed block carved from the parent. Object 0x50 B, vtable `0xbcd6f0`: +0x30 mstate, +0x38 base, +0x40 size. mstate (dlmalloc 64-bit; `0x9be6a0` = mallinfo): +0x10 topsize, +0x28 top, +0x40 magic, +0x358 footprint, +0x360 max_footprint, +0x378 segment. Stats `vtable+0x88` (`0x9ba180`, O(chunks)).
  - **type 3 = soft budget**: object 0x80 B, vtable `0xbcd9c8`; allocations go straight to SDK malloc (`0x966fe0`) tagged with the heap; +0x30 bytes in use (atomic), +0x38 = +0x40 budget, +0x48 count, byte +0x4c enforce. Enforce is written only by `0x9bd1f0 / 0x9bd2b0 / 0x9bd370` (default heaps, from `0x160ad0` and `0x9c6290`) and is 0 after create: **type-3 budgets are labels, not limits.** Stats `vtable+0x88` = `0x9c0a90` (cheap).

## SDK malloc [read; the log lines measured on 8 of 8 logs] (0066)

- `main+0x76f0` malloc -> `0x966fe0`, on nn::os VAMM pages. At its first region it maps 1 MiB pages until MapPhysicalMemory refuses (count at `0xc1b6b8 / 0xc1b6c0`) and frees them again (`0x969a40`): the `MapPhysicalMemory (system resource exhausted)` warning at ~4.4 s of every log is expected.
- Ceiling = RT `svc_total_memory()` = 10.5 GiB on Switch 2 (`[memory] app_memory_mb`; RT svc_info.cpp:29/41, svc_memory.cpp:707). The game never calls SetHeapSize. Live-bytes counter `main+0xbfb248` (+ count at `0xbfb250`).

## The heap tree (creation sites; sizes immediates unless noted) [read] (0066)

- Roots, `0x9c6290` from the config built in `0x71c0` (`0x72f4..0x7314`), copied by `0x9b69a0` to `0xc260b0`: R_a `[0xc26b10]` type 3 (no base); R_c `[0xc26b14]` type 3; **R_b `[0xc26b18]` type 1 over malloc(0x60000000) = 1536 MiB** (`mov w8,#0x60000000` at `0x72f8`).
  Default heap `[0x1343414]` = R_a child, size 0; R_a child 0x11ffe0 `[0x1343520]`; R_c child 0x47ff80 (or 0x11ffe0) `[0x1343524]`. Shutdown `0x9c64c0`.
- `0x160ad0` (from `0xe1bfc`; handle struct singleton `0xc03000`): from R_a type 3 budgets 4 / 16 / 32 / 320 MiB / 0 (+0x20..+0x60); **type 1 1024 MiB (+0x70, align 0x1000), made the default for `new`**; from +0x60 type 3: 12 MiB, 0xb1800, 0xc0000, 2 MiB, 128 MiB (+0x80..+0xc0).
- `0x75b2a0` (graphics system; from `0x75f2d0`; one direct call at `0x75f374`; config of u32 sizes on its stack: 128 MiB, 1 GiB, 114 MiB, 10 MiB, 2/256K/3 MiB, 512 KiB, 2 MiB, and 2/2/18/10/10 MiB from rodata `0xa0e4f0..0xa0e500`): parent = sum + 0x20000; from R_b **type 1 G0 = 1318.1 MiB** `[0xc10120]`,
  children **170 MiB** `[0xc10124]`, **1024 MiB** `[0xc10128]`, **114 MiB** `[0xc1012c]` (u32 `[x0+8]` = 0x7200000, id stored at `0x75b468`; the GPU heap kind 6 of the instance stream, see renderer-fx-arena.md), **10 MiB** `[0xc10130]` (kind 7; u32 `[x0+12]` = 0xa00000); R_b child 512 KiB `[0xc10138]`; R_a type 3 5.25 MiB `[0xc10134]`.
  R_b keeps ~217 MiB unassigned. Device memory manager `[[main+0xbe35d8]]` (pools at +0x4490, +0x44e0, `0x75b6f0`) sub-allocates in these.
- Renderer `0x675c50` (singleton `[0xc0fd10]`): from R_a type 3 budget 51.95 MiB (0x33f4000, +8); children type 3: 3 MiB (+0xc, where W's object lives), 4 MiB, 13 MiB, 1.5 MiB, 200 KiB; **type 1 30.25 MiB** (0x1e40000, `0x6762bc`).
- Other create sites (parent / type at run time): `0x5725f0` type 1 2 MiB; `0x985a40` type 1 640 KiB (+ `0x985a78`); `0x666b20` (4 MiB + 2 run-time), `0x7990d0` (0x208000 + 2), `0x7c0c70` (12.5 MiB), `0x7f96d0` (3 MiB + 2), `0x9b3c00` (4.25 MiB + 1), `0x9b6da0` (0xfe0), `0x99b120`, `0x781368` (run-time).

## In-object fixed pools (not heaps) [measured / read] (0037, 0057, 0064, 0066)

Grass cell pool 0x380000 (X+0x2000), effect arena 0x20000 (X+0x382000), instance stream 0x600000 (u32 `main+0xbf60d8`, halves per frame), the u16 per-list count: the only partitions seen running full so far.
Pool sets and the larger stream added for `[xc1de] grass_dense` (issue 0056; 24 MiB, `rules::stream_bytes`) are in renderer-fx-arena.md. Dense x4 ran the cell pool dry (0037); the stream used 2.1 of 3 MiB per frame at x3 (0057).

## Heap table at boot (50 heaps, probe `[memory] heap_probe`) [measured] (0066 leg 2)

Handles: R_b = 3 (type 1, 1536 MiB), G0 = 12 (type 1, 1318.1 MiB), its children 14 / 15 / 16 / 17 = 170 / 1024 / 114 / 10 MiB (type 1), default game heap = 25 (type 1, 1024 MiB), renderer block = 37 (type 1, 30.25 MiB), SDK-malloc soft default = 2 (type 3, size 0 = no budget, ~4.1 GiB live). Type 3 peaks exceed their budgets (heap 8 budget 0.66 MiB peaks 13 MiB; heap 30 128 MiB budget peaks 506 MiB in the cutscene): budgets are labels.

Type 1 `used` in the probe = size - mstate topsize (an upper bound), so G0 (12) and R_b (3) read full because their children are carved out of them: read their children.

Peak MiB (percent of size) per scene, from a max over 5 s samples of the whole session incl. load (the title column is the boot/load baseline). Runs in `F:\Games\XB\work\sandbox\memory-partitions\runs\`: title 20261215-200126, cutscene (event_theater_0026) 20261215-202444, Colony 9 20261215-203202, Gaur Plain d1 20261215-203509 and d4 20261215-203837. Settings: `memory.heap_probe=5`, `xc1de.fps=120`, debug mode, tests/ini/reference.ini (+ `xc1de.grass_distance=1|4`).

| heap | type | size MiB | title | cutscene | colony9 | gaur d1 | gaur d4 |
|---|---|---|---|---|---|---|---|
| 37 renderer block | 1 | 30.2 | 27 (88%) | 27 | 27 | 27 | 27 |
| 14 G0 child | 1 | 170 | 105 (62%) | 105 | 105 | 105 | 105 |
| 25 default game heap | 1 | 1024 | 415 (41%) | 450 (44%) | 457 (45%) | 455 | 455 |
| 16 GPU heap (stream, 0064) | 1 | 114 | 12 (10%) | 48 (42%) | 12 (11%) | 12 | 12 |
| 15 G0 child | 1 | 1024 | 168 (16%) | 211 (21%) | 172 | 172 | 172 |
| 17 G0 child | 1 | 10 | 1 (11%) | 2 (15%) | 2 | 1 | 1 |
| 12 G0 / 3 R_b | 1 | 1318 / 1536 | full (children carved out) | | | | |
| 2 SDK-malloc soft default | 3 | no budget | 3960 | 4171 | 4161 | 4143 | 4143 |
| 30 | 3 | 128 | 2 | 506 (395%) | 2 | 7 | 7 |
| 5 | 3 | no budget | 50 | 319 | 183 | 132 | 133 |

Reading: nothing is close to full in play except the constant 88% of heap 37; grass d1 vs d4 differ by < 1 MiB in every type-1 heap (the instance stream is a small part of heap 16); only the cutscene moves heaps 15, 16, 25 and the soft heaps. Heap 16's native peak 48 MiB means 0064's +22 MiB (114 -> 136 MiB) is headroom on ample headroom.
Part-2 candidates ranked (0066, built as 0071): (a) heap 37 (88% from boot, size an immediate at `0x6762bc`), (b) heap 14 (the five rodata sizes at `0xa0e4f0..0xa0e500` can be raised without a re-lift), (c) heaps 25 and 16 comfortable, (d) soft heaps / SDK malloc (~4.2 of 10.5 GiB) need no mechanism. Proposed mechanism: an entry hook on the create `0x9bb3c0` keyed by return address (known create sites: `0x160c64` default heap, `0x75b33c` G0, `0x75b3bc / 0x75b3fc / 0x75b43c / 0x75b47c` G0's children, `0x6762c0` renderer block); R_b's size is an immediate in `0x71c0` (`mov w8,#0x60000000`).
Host commit is per touched page (VAMM, svc_memory.cpp:695), so growing a heap that is not used costs nothing.

## The heap probe `[memory] heap_probe` (kept tool, 0066)

Debug key (seconds between samples, 0 = off; needs `[debug] enabled = 1` and `xc1de.fx_arena_kb` > 0 because it is sampled from fx_arena's `wrap_draw`), module `xc1de/src/features/mem_partitions.cpp` + `mem_partitions_rules.h`, log channel `xc1de.mem`: `heap table: 50 heaps`, a ranked `heap summary` every 60 s ("SDK malloc live X MiB, mapped Y MiB") and `peak grew` lines. Read-only, no hook, no guest call. Reads use `ReadProcessMemory` on our own process, because an SEH `__try` guard did not catch an access violation in this DLL (0066 review round 3; issue 0070).
- `main+0xc1b6c0` is the SDK malloc's mapped **bytes** (not pages): `0x969a40` adds 0x100000 per successful AllocateMemoryPages (~10.7 GiB), the plausibility ceiling for a type-3 `used` value; `main+0xbfb248` live bytes. [read, disasm] (0066 review 2)
- Torn reads: a heap is dropped if its bitmap bit, object, base or size changed during the read; only a changed object or base resets a peak, a size change keeps it (type 3 budgets are mutable). Docs: docs/DIAGNOSTICS.md section 4.
