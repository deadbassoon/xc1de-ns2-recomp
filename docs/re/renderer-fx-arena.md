# Renderer: the per-ctx object X, the fx arena, the grass cell pool and the frame instance stream

Built from: issues 0026 (crash), 0037 (findings 10-13), 0057 (read from commit c83c5b2), 0064 (Evidence 1-8), the header of `xc1de/src/features/fx_arena.cpp`.
Conventions: [README.md](README.md). The grass side (draw record, grid, materials) is [grass.md](grass.md); who makes X: [app-components.md](app-components.md).
Open: the heap peak of the GPU heap kind 6 (0066); the other grid-teardown callers `0x7425a0 / 0x742a40` of the pool (0064: not traced).

## X, the render object

- X is reached only as `[ctx+0x20]` (ctx = `[renderer+0x88]`). Made by the owner's acquire `f_710067d790` (`0x67d790`): new 0x7280, construct (`bl 0x6d8920` at `0x67d7e0`), `str x19,[x20,#0x20]`.
  Deleted by the owner's release `f_710067d800` (`0x67d830` calls the teardown when the count was 1) and the ctx teardown (`0x67c794`: teardown, delete, `str xzr,[ctx+0x20]`). [read] (0064, 0026)
- X is refcounted: u32 `[X+8]` (ctor 1; `0x6d9ba0` ++ from the acquire; `0x6d9bb0` -- from the release). [read] (0064)
- Constructor `f_71006d8920` (`0x6d8920..0x6d946c`), teardown `f_71006d9470` (`0x6d9470..0x6d94f0`); direct calls only (hence the entry hooks in `sites-main.txt`). x0 = X at both. The teardown
  finalises X's lock objects (`X+0x18..0x110`), frees X0 (`[X+0x7168]`, `0x9bca60`), clears `[X+0x7168] / [X+0x71f0] / [X+0x7260]`. [read] (0064)
- **X0** = one allocation of 0x3a5a20 bytes (the constructor's allocation at `main+0x6d91d0`): `+0` bitmap 0x2000 | `+0x2000` cell pool 0x380000 (`[X+0x130]`) | `+0x382000` effect arena 0x20000
  (`[X+0x7150]`) | `+0x3a2000` float buffers `[X+0x7158]` (0x600-byte buffers carved at `0x6a3108 / 0x6a3ce4 / 0x6a4834`) | `+0x3a3e00` Halton table 0x384 x 8 `[X+0x7178]` | end. Nothing spare inside X0. [read] (0026, 0037)

## Effect arena (0026)

- Bump arena: base `[X+0x7150]`, u32 offset `[X+0x7160]`, reset to 0 once per frame by `f_71006d94f0`. 0x20000 bytes (128 KiB). The nine allocators (`0x69fa6c` list heads n*0x58, `0x6a8640` 0x200,
  `0x6a86a0` 0x80, `0x6a8700` 0x200, `0x6a8760` list-B first node 0x90, `0x6ad720` 0x228, `0x6ad7d0` 0x228, `0x6ad8a0` list-B next node 0xc0, `0x6ad970` 0xb0) check only base != 0, never the end;
  base 0 takes a drop path (item not stored, desc count `[desc+0x20]` decremented). The grass allocator `0x69fa40` writes through base + offset with no check at all. [read] (0026)
- The crash: list draw `f_71006a87e0` (tail-called from `0x6a04b0`, called at `0x742eec`) draws a billboard/effect render list; list B loop `0x6a9010..0x6a90b4` loaded a float pair as an item
  pointer (`ldrb w8,[x24,#0xf]` at `0x6a90b4`). Cause: the grass multiplier made a frame need up to 169272 bytes (165 KiB) > 131072. [measured] (0026; table of settings there).
  Unaffected by frame rate (60 fps: 168904 bytes).
- Fix: fx_arena gives each X a larger arena from a reserved block pool (see fx_arena.cpp rules 1-5). The only writer of `[X+0x7150]` in the game is the constructor.

## Grass cell pool (0037, 0057, 0064)

- Pool header (set once, by the constructor only, `0x6d9224..0x6d9250`): `[X+0x120]` head = `[X+0x128]` tail = X0+0x2000, header zeroed (0x58 bytes), u32 `[node+0x1c]` = 0x380000. `[X+0x130]` (pool base) is
  written once and read by nothing in `0x69e000..0x6aa000`. `[X+0x138]` scratch of the allocation walk. [read]
- Node: free list `+0x28` next / `+0x30` prev; physical chain `+0x38` next / `+0x40` prev; u32 `+0x1c` size; u16 `+2` flags (bit 1 = used, value 2); u16 `+0x1a` = count + (rest >> 5) truncated to 16 bits. [read]
- Allocation: first fit from the head, needs count*32 + 0x60 (0x60 for an empty cell); sites `0x6a2e9c`, `0x6a352c`, `0x6a3900`, `0x6a39f0`, `0x6a43f4`, `0x6a444c`, `0x6a456c`, `0x6a6204`, `0x6a628c`, `0x6a6570`.
  Split `fn 0x6a1030` when size >= count*32 + 0x1c0 (rest node at node + count*32 + 0x60). Used nodes go to their group's cell list (`[grid+0x158][g]` head, `[grid+0x160][g]` tail). [read] (0037)
  Conflict: 0032 names the pool allocators `0x6a0a00 / 0x6a1040`; 0037 / 0064 `0x6a1030` (split) and `0x6a0970` (free). Both seen; `f_71006a0970` is what the code uses.
- Free `f_71006a0970` (and inline in `0x6a0cc0`, `0x69ec68`, `0x6a46e0`): merges a free physical prev (+0x40) and next (+0x38) by pointer, zeroing the absorbed header (lowest header survives), appends at the tail
  `0x6a0a3c..0x6a0a64` (`[n+0x30]=tail; [tail+0x28]=n; [n+0x28]=0; [X+0x128]=n`). Empty pool: walk ends (`0x6a3538/0x6a3550 cbz x1,0x6a3b10`), the group's last cell is set to -10000 (`0x6a3b14..0x6a3b24`), retried next frame. [read]
- No address arithmetic against the pool base or end exists, so extra blocks appended as separate free nodes (own physical chain, size <= 0x380000) are safe. This is what fx_arena's pool sets do. [read] (0037, 0064)
- Grid teardown: `0x69ee60` (entry; `0x69ec68` body) frees every cell into `[grid+0x168]` = X; callers `0x69e670` (map grass destroy `f_710069e670`, then tail-calls the release `0x67d800`), `0x7425a0`, `0x742a40`. [read]
- [measured] Use: ~0.75 MiB at the console ring (radius 50), ~0.97 MiB with the sparse groups (x1), 1.6 MiB at radius 75, 2.5 MiB at 100; about 6.5 KiB per 10-unit cell x (2R/10+1)^2. 0064: pool in use ~3.1 / 3.5 / 5.1 MiB (of 10.5) at x2.5 / 3 / 4 in Colony 9.

## Frame instance stream and the W writer

- The grass draws (`0x6aa520` dense, `0x6a87e0`, `0x6a9240`, `0x6ac5c0`, called per group from `0x6a00c0`) write 0x38 bytes per visible instance into W = `[[[renderer+0x88]+8]+0x10]`.
  Pointer = `[W+0x18] + [W+0x10] + [W+8]` (`fn 0x775c50`); they add count*0x38 to `[W+8]` with no check against the size. Other users: `0x6e5790`, `0x727530`, `0x728c60`, `0x735260`, `0x7a3f40`. [read] (0057)
- W init `fn 0x775bb0(W, size)`: `[W]` = size, `[W+4]` = size/2 (the two frames alternate halves, `0x775c10`); `fn 0x75b6f0` allocates into the buffer object at `W+0x18` (u64 storage, u32 `[W+0x20]` kind 6/7, 5 = empty, GPU
  address `[W+0x28]`; `fn 0x75bc60` free). size = u32 `main+0xbf60d8` = 0x600000 (read once at `0x6dd9cc..0x6dd9d8` through the pointer at `0xbe3c30`): **3 MiB per frame = 56173 instances**. [read] (0057, 0064)
- Storage heap: above 1 KiB from the game's heap `fn 0x9bc9a0` with the id u32 `main+0xc10130` (kind 7) for sizes under u32 `main+0xbf752c` (0x4000), else id u32 `main+0xc1012c` (kind 6, 114 MiB = `mov x9,#0x7200000` at `0x75f358`, from the config built by `0x75f2d0`
  and passed to the heaps' creator `0x75b2a0`). `fn 0x770bd0` -> GPU address (ptr - pool base + `nvnMemoryPoolGetBufferAddress`) of the allocator object's kind-6 pool (`+0x5c88`, base `+0x5ca0`), made at `0x76f270..0x76f2ac` (`0x75ab80`, flags 0x24). See memory-heaps.md.
- The per-list instance total is stored u16 (`strh` at `0x6a88c8` / `0x6aa620`): over 65535 visible instances in one group wraps. u16 `[L+0x20]` of a group's list L is its count; the grid update `0x69f7c0` zeroes it through `0x69fa40` each update;
  every reader checks it first (`0x6a0198`, `0x6aa554`, `0x6a065c`, `0x6a07dc`; submit paths `0x6a0580`, `0x6a0720`). [read] (0064)
- What reads that count: zero tests (`0x6a0198`, `0x6a065c`, `0x6a07dc`, the heads of the four draws, the getter `0x6a0440`, whose only caller `0x742f0c` tests for zero) and the stream cursor's advance
  (`0x6aa754`, `0x6a8900`, `0x6a8dc4`, `0x6a9588`, `0x6a95e8`, `0x6ac724`: count x record size). The submit `0x69d4e0` draws by the per-bucket u16 counts (`[L]`, offsets `[L+8]`, buckets `[L+0x26]`). [read] (0056)
- Past 65535 the cursor is 65536 records short and the next lists overwrite the list's records: screen-filling garbage. Seen on Gaur Plain at a dense ring of 200: true count up to 82749. [measured] (0056)
- [measured] Max instances per frame: x2.5 36151 (1977 KiB), x3 38241, x4 46644 (Colony 9); Gaur Plain x2.5 max 43939 per frame (0064).
- [measured] Largest dense list / least free of the 10752 KiB pool on Gaur Plain: ring 125 36511 / 3530, 150 52371 / 128, 175 and 200 pool empty (0056). Colony 9 had 5663 KiB
  left at 200 (0064), so this limit shows only on a map full of grass. A cell node is 0x60 + 32 bytes an instance with at most 5 instances: 51.2 bytes an instance when full.
- fx_arena enlarges the stream behind `[xc1de] grass_dense` above 1.5 (issue 0056: `rules::stream_bytes(range)`, 24 MiB at every range today) (header of fx_arena.cpp rules 6-8; the config is read once when W is made).
