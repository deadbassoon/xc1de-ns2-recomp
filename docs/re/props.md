# Placed map props: distance tables, placement chunks, limits

Built from: issue 0137 (the glowing stalks of ma2101 follow Grass distance), 0032 (the first scaler, removed). Code: `xc1de/src/features/prop_distance.cpp`.
Conventions: [README.md](README.md). The grass is another system: [grass.md](grass.md). The chunk reader and M's slots are described there too.
Open: how a model with flag bit 6 binds its per-instance block in every pass (seen as a vertex stream of stride 0x20 on the main path: [guess] no 64 KiB
limit); the other users of the LOD tables below.

## Who owns what

- M (the map object, grass.md) has a list of prop models P: head `[M+0x1030]`, tail `[M+0x1038]`, next `[P+8]`; cross-fade pool `[M+0x1350]`. One P = one prop chunk `/seamwork/inst/out/<n>.te`. [read] (0137)
- P: `+0x20` .te buffer, `+0x28` lods section, `+0x30` prop table, `+0x38` LOD table (pointers into the chunk, **read every frame**), `+0x48` model manager (0 = not loaded), u32 `+0x6c` instances this frame,
  `+0x108` stream block B (`[B+0x18]` = buffer), `+0x118` array of 1 + u32 `[te+0x3c]` position objects Q of 0x88 bytes, `+0x120` / `+0x140` active ones / their count, `+0x1a0` u16 instance counts per model,
  `+0x1d0` camera. [read] (0137)
- Q: `+0` buffer, `+0x18` nodes, `+0x48` 40-byte state per instance, `+0x50` stream block (`[+0x18]` = buffer, u8 `[+0x24]` bit 1 = loaded), `+0x74` count. Entry 0 is the .te's own instance list, entry k + 1 the k-th
  of the .te's position chunks. [read] (0137)
- Unloading happens only inside M's vtable slots 0, 1, 2, 3 and 8: P in `0x6cc500` (called from `0x6c44c0`, `0x6c60c0`, `0x6cc920`), position chunks in `0x73d920` and `0x739e00`. So at the entry of slot 2, with none of
  those slots running, the chunks can be written. [read] (0137)

## Chunks

- `.te`: u32 `+0xc` models section m (u32 `[m+0x1c]` offset, `[m+0x20]` count; records of 0x44 bytes: mesh offset, mesh count, flags `+8`, bounds `+0xc`, near-fade radius `+0x30`, u8 `+0x34` count for flag bit 6),
  u32 `+0x18` lods section l, u32 `+0x38` / `+0x3c` offset / count of its position chunks (0x20 bytes: chunk index, first instance). [read] (0137)
- l: `+4` / `+8` prop count / offset (8 bytes: first entry & 0xfffffff, count), `+0xc` / `+0x10` LOD count / offset (12 bytes: f32 radius, f32 distance, u32 model; bit 31 = a nested set), `+0x14` the .te's own instance
  header, same layout as an .et's. Offsets are from l. [read] (0137)
- `.et` (`/seamwork/inst/pos/<n>.et`): u32 `+0` / `+4` instance count / offset, `+0x10` / `+0x14` node count / offset, `+0x18` root count (the first nodes). [read] (0137)
- Instance, 112 bytes: 4x4 matrix, translation `+0x30` (**the LOD distance is measured from the camera to this**), radius `+0x4c`, centre `+0x50`, prop index u32 `+0x5c`, condition u16 `+0x62`. [read] (0137)
- Culling node, 32 bytes: centre, radius `+0xc`, **largest draw distance squared f32 `+0x10`**, u16 child list offset `+0x14`, u32 instance list offset `+0x18`, u16 counts `+0x1c` / `+0x1e`. The baked value is about
  (radius + the furthest LOD distance below it)^2: 289.8 = 61.8 + 228 for a node with only the ma2101 stalks. [read, map data] (0137)
- The chunk names repeat on every map; size and counts tell the map. ma2101's `00001.te` has 782336 bytes in the Switch 2 add-on's map file and 839680 in the base game's, 32 props and 54 LODs in both; no other map has
  these sizes. Its `pos/00000.et` is the same in both. [map data, all 38 maps of each] (0137)
- **The add-on brings its own copy of every map file (`romfs/map/*.wismda`), and the game reads that one**: read map data from there. The distances of ma2101's prop 19 are the same in both. [measured: the hooked sizes] (0137)

## Per frame

- `0x6c5ee0` (in slot 2) calls `0x6ccb20`: for each P `0x73b3e0` (cull, build lists) -> `0x73e100` (all Q) -> `0x73e6c0` (node: left out when distance^2 from the camera > `[node+0x10]`) -> `0x73f0c0` (instances) ->
  `0x73e7c0` (first LOD entry whose distance reaches). `0x73f240` (another view) takes the LOD by view level without a distance; `0x73f660` and `0x7408e0` read the LOD distances too. [read] (0137)
- **So a larger LOD distance alone changes almost nothing: the node drops the instances first.** Both the `.te` table and the nodes (with all their parents) have to grow. This is probably why 0032's scaler of the tables
  had no visible effect in Colony 9. [read; the effect in 0032: guess] (0137) Nodes at x4 with the table at x1: 20 / 69 stalks as at x1 (run 20261224-230553); both: 99 / 209 (run 20261224-231014). [measured] (0137)
- Instance state (`[Q+0x48]` + 40 i; `0x73e7c0`): next in list `+0x10`, model u16 `+0x1c`, flags u16 `+0x1e` (0x200 drawn in the last frame, 0x100 cross-fading to another model), alpha u8 `+0x21`, LOD s8 `+0x23`. Alpha moves by
  `[P+0xf0]` a frame. A cross-fade needs a slot of the pool of 100; without one the model changes at once. u8 `[camera+0xae2]` = 1 skips fades. [read] (0137)
- The last LOD fades out over min(12.3 %, 60 units) before its distance (`0x73e9c0`): the console's stalks are gone at 200, not 228; at x4 at 852, not 912. A cross-fade that begins inside that band never ends (the
  same alpha byte goes down and up each frame): only a jump of the distances causes it, seen as 10 stalks too many after a live change from x4 to x1. The port clears 0x300 in the states after a live change. [read, measured] (0137)
- `0x73c4a0` makes the per-model instance lists, `0x6e5790` / `0x6e58a0` write the instance records (0x34 bytes) into the frame instance stream W. [read] (0137)

## Limits on the number of props (0137)

| Limit | Room | Checked by the game | ma2101's stalks, all 849 in range |
|---|---|---|---|
| Cross-fade pool `[M+0x1350]` | 100 | yes | safe |
| Pointer list of one model, `[V+0x28]` (V = `[ctx+0x40]`, ctor `0x7242a0`) | 8192 | **no** | 849 |
| V's per-frame constants: u32 `[V+8]` blocks, u32 `[V+0xc]` bytes, reset by `0x7243c0` | 768 blocks, 512 KiB | **no** | 1 block a model, 96 bytes an instance: 80 KiB |
| Frame instance stream W (shared with the grass, renderer-fx-arena.md) | half of its size a frame | **no** | 0x34 bytes: 44 KiB |
| Instance count of a model / draw | u16 | **no** | 849 |

[read] for the sizes. The probe `[xc1de] grass_probe` prints V's largest use, and W's when the port reserved it (`grass_dense` above 1.5). At the save in ma2101 at x4 (99 full + 209 far stalks): V 13 blocks, 28 KiB.
[measured, run 20261224-232133] (0137) So x4 reaches none of the limits; a prop with several thousand placements would have to be checked against the 8192 pointers and V's 512 KiB first.
