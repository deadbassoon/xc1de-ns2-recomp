# Grass and foliage

Built from: issues 0032, 0037 (both rounds), 0039, 0057 (c83c5b2), 0060, 0064, 0106, headers of `xc1de/src/features/{gfx_ns2,grass_draw,fx_arena}.cpp`. Conventions: [README.md](README.md).
Pool and stream memory: [renderer-fx-arena.md](renderer-fx-arena.md). Open: a list split is not needed (0056: the count is only used for "is it zero" and the stream position, both fixed in host code).

## Map data: the foliage chunk (xc3_lib layouts, checked on every map with `work/gfx/maps_survey.py`)

- A map's `.wismda` foliage chunk (`/seamwork/mpfmap/<map>/bin`) reaches the game through one chunk reader: the xbc1 header is read, then `main+0x982c40` (zlib) or `0x982de0` (the other codec) decompresses it
  into its buffer (x3 = xbc1 header, name at +0x14, decompressed size at +8; x4 = buffer; w0 = 0 on success). Both are direct-call-only: entry-hook sites in `sites-main.txt`. [read] (0032)
- The game never copies the chunk: every frame `0x69f7c0` reads each layer's fade distance and `0x69fc60` each group's radius straight from the buffer (`[grid+8] = T + G[4]`, pointer into the chunk;
  radius `ldr s8,[rec,#8]` at `0x69fdf0`), so a live write applies the next time the camera enters another cell. Also set by `0x6a0a80 / 0x69e940`. [read] (0032)
- Chunk header: u32 offsets at +0 / +4 / +0xc / +0x10 to four sub-tables; +8 = T (the grid setup); +4 = the grass **material table** MT. [read] (0037)
- Grid group record (8 bytes at the grid): level, kind, cell select (+5), ... and f32 radius at +8 (e.g. Colony 9 group 0 = `07 03 02 00 00 00 00 00`, radius 10; groups 1-3 radius 30, level 4). Group radii run 10..300. [read] (0037, 0032)
- Layers: a table of 0x18-byte entries, each model's fade distance at +0xc; it is a BVH cull distance (`0x6a6d80`: node sphere vs (r+dist)^2), not the ring. Per-area counts (0032): ma0000 2 radii / 5 distances, ma0101 4 / 8, ma0201 5 / 12. [read]
- Material table MT = buffer + [buffer+4]: records at MT + [MT+0x10], count `[MT+0x14]`, 0x34 bytes each; fade start f32 at +0x18, **end at +0x1c** (defaults 7000 / 8000 when both are 0); other fields: rec+0 (2 f32), +8, +0xc, u16 +0x24 << 4, +0x10 (2 f32), +0x20. [read]
  Data: every map's materials are (start, end) = (2, 20 / 40 / 50 / 80), a few (1,50), (10,80), (0,0). [measured on chunk dumps] (0037)
- Load path of the chunk: map streaming object M (vtable `0xbbaef8`; made in `0x6c43e0` from `0x67ced0`); per-frame update = vtable slot 2 `0x6c5a00` -> `0x6c6200` -> `blr x8` at `0x6c62cc` through the member-function table `0xbf5580`
  (16 bytes per entry, GOT `0xbe3b90`), entry 3 = `0x6d0e50` = foliage load-complete callback (x0 = M, x1 = request, F = `[x1+8]`, w2 bit 0 = success, buffer = `[[F+0x18]+0x18]`) -> `0x742660(F, [M+0x38], .., buffer)` (stores the buffer at `[F+0x30]`) and `0x6d0e50`
  passes MT to `0x69e080` (allocates `[M+0x38]`, stores x1 at `[[M+0x38]+0x10]`; `0x6ced60` copies `[F+0x70]` back). [read] (0032, 0037)
- F = one foliage model of M (pooled: free list `[M+0x1058/0x1060]`, loaded `[M+0x1068/0x1070]`); B = F's block in M's stream pool (coalescing free list `[pool+0x18]`, block size +0x20, used flag +0x24). Unload of one F: `0x6ce890(M,F)` clears F's bit in
  `[M+0x18c8]`, `[M+0x1984] -= [F+0xe8]`, `0x6cea00(M,[F+0x70])`, `0x742a40(F,M)` (grass teardown), `[M+0x193e]--`, then tail call `0x72fb40(M+0x1418, B)` frees B into the pool (not unmapped). Callers: `0x6c60c0`, `0x6ceba0`, `0x6c44c0` (unload all, from dtor
  `0x6c4450` slot 0, deleting dtor `0x6c45e0` slot 1, thunk `0x6c47e0` slot 8). Slot 3 `0x6c6520` can also stream out. Area change: M's teardown unloads every F, M's pool goes back to the allocator (VAMM) and its pages may be unmapped (measured: buffer 0x23a2588000 faulted after a map move, run 20261213-135647). [read, unmap [measured]] (0032 6b)
- Per-frame grass chain: `0x6c5a00` -> `0x6ced60` -> `0x742de0(F,..)` (returns `[F+0x48]`, cleared at entry `0x742dfc`, set when any layer of F is visible, `0x742f14..0x742f1c`) -> `0x69fc60([F+0xc8],..,[F+0xc0],[F+0x20])`; `0x6ced60` calls the material builder `0x69f8e0`
  (at `0x6cee54`) whenever `0x742de0` is nonzero: 12 floats per material, copied (`0x76c5a0`) into the parameter block `[[[M+0x38]+0x90]] + i*0x38`: the shader's fade (start, 1/(end - start + 1e-6)). [read] (0037)
- Grass level object: `0x675bb0` returns `[main+0xc0fd10]` (= the renderer); `0x69fc60` adds its `[+0x3b18]` to each group's level. [read] (0032)

## Grid, cell walks, the dense ring (0037 round 2)

- One group is walked per frame: `0x69fc60` round-robin on `[grid+0x80]` (`0x69fde0..0x69fdec`) unless the first-frame flag `[grid+0x78]`; a walk returns at once while the camera stays in its cell (`0x6a3c98..0x6a3cc4`). Group kind 3 -> `0x6a3ba0`
  (`0x69fe28..0x69fe60`: level + bias capped at 60 in w3, +5 in w5); a walk places at most 26 cells (`cmp w22,#0x19` at `0x6a45c8 / 0x6a4628`). Kind 2 -> `0x6a2fc0` (`0x6a3000..0x6a3090`). The cell test is |cell - camera| <= radius on X and Z separately (a square). [read]
- Cell size by cell select (+5) in `0x6a3ba0`: 1 -> 10-unit cells, 2 -> 20-unit, **anything else -> 5-unit cells with the radius replaced by 50.0** (`0x6a3c6c`: `mov w13,#0x42480000; mov w12,#5; fmov s8,w13`). The dense group (group 0 on Colony 9, ma0102, ma0201, ma0301, ma0401, ma0801, ma1001, ma1101, ma1601, ...) is level 7, kind 3, select 0: **the console's dense ring is a hard-coded radius 50**. [read, then poked live and seen in shots] (0037)
- Samples per cell side^2 (loop `0x6a3fcc..0x6a3fe0`, spacing cell / side, jitter by `0x99ab00`): kind 3: side = level (7) on 5-unit cells = one sample per 0.71 units; kind 2: level <= 2 -> 40-unit cells, side level+1; 3..5 -> 20-unit cells, side 2*level-4; >= 6 -> 10-unit, side level-2. Groups 1-3 (level 4) = 20-unit, 4x4: 1/49 of group 0's density = the "sparse far tufts". [read]
  Instances are binned per cell by height (<= 5 bins, `0x6a2d54..`) and flushed into pool nodes of count*32 + 0x60 bytes. The cell bitmap (0x2000 bytes at X0+0) holds fn `0x6a46e0`'s grid below radius 570; fine path jitter 5/10/30 (`0x6a4818..`); coordinate offset 15000. [read]
- Some groups switch cell routine when their radius crosses 40 (held at the line on a live change; 0032).
- Per-frame cost: the dense draw `0x6aa520` is ~1.0 ms at radius 50, ~2.3 ms at 75, 4.2-5 ms at 100 lifted [measured] (0037 ev. 5, 0057, 0060); 0.58 ms native at x2.5 (0064). Other per-frame lists: `0x6a00c0 -> 0x6a79a0 -> 0x6a87e0`, `0x742de0 -> 0x6a6d80 -> 0x6a6ec0 -> 0x6a6f60 -> 0x6a73c0` (per-instance append of the layer path, `0x6a70a0`); cell walks `0x6a3ba0 / 0x6a2fc0` take 2-7 samples in a 42 s walk (0037 ev. 16) [measured].

## The dense group draw `main+0x6aa520` (0060, `grass_draw.cpp`)

- Function `0x6aa520..0x6ac5a4` (pacibsp .. retab, 2088 instructions, FNV-1a 64 of its code 0x2524972a7a2edb03, which the host replacement checks); direct calls only (`bl` at `0x6a0170`, tail `b` at `0x6a04ac`, both in `0x6a00c0`, itself from `0x69f75c`) -> entry hook `71006aa520`.
- Arguments: x0 grid, x1 the group's list L, x2 camera object, x3 stream writer W, x4 list 1 (nodes {s32 n; cells*; next +0x10}), x5 list 2 (same, next +0x18), s0 scale term. u16 `[L+0x22]` bit 2 = the stream region is split (0x80-byte header + 16 buckets chosen by a hash of the instance address).
- Cell: u16 count +0, f32 radius +0x10, f32 alpha +0x20, instances at +0x58; instance 0x20 bytes {pos xyz, u32 tag, normal xyz, f32 fade}. Output record 0x38 bytes: 3x3 rotation (ground normal against the global axis `[main+0xbce538]` -> 4 floats; then a turn by an angle hashed from the instance address, 256 values) times a hashed scale, plus position.
- Four loops (list 1, list 2, each unsplit or split). In practice every call is split and **all instances are in list 2** (8395 of 8395 calls in Colony 9): list 2 is every visible cell, not only fading ones (0060 corrects 0057's wording). List 2's loop is the fade state machine: fade in while the camera distance is inside the cell radius, out otherwise; a fully faded-in instance of an opaque cell goes to the front of its bucket, a fading one to the back with alpha in the tag. Step = `[G+0x38f4]` x 0.1 with G = renderer; u8 `[G+0x3b1c]` is a switch. Records' 12 floats at `0x6abd30..0x6ac2e0` (copy `0x6abddc..0x6ac4dc`); pass 1 `0x6abc38..0x6abdd8`, head `0x6aa564..0x6aa7ac`, pass 2 `0x6abb58..0x6ac4f8`.
- Imports it calls: `sinf` `0x9d1360`, `cosf` `0x9d1370` (import stubs). Cost lifted: 0.77-1.06 ms for 5100-6900 instances at the console ring, ~150 ns an instance (float ops through the guest register file, guest sinf/cosf). Cost follows the grass in view: 0.06 ms in town, 1.0 ms in a grass field (0060 step 1).
- Siblings: `0x6a87e0`, `0x6a9240`, `0x6ac5c0` (other grass draws) and `0x6a88c8 / 0x6aa620` (the u16 count stores).

## Per-frame cull, its cost at grass distance 4, and camera cuts (0106)

- `0x659f90` (`cull::SphereInPlanes5`): x0 = 5 planes (xyz at +16+32i, w at +32+32i), x1 = centre, s0 = bound; per plane
  d = dot(xyz, centre) + w, `fcmp d, s0`, next plane on `le` (unordered: return 0), else return 0; 1 after the fifth. Shared by
  ~15 cullers (0x688d14, 0x69501c, 0x6b5c64, 0x72b9c4, ...). [read] (0106)
- `0x6a6700` (`grass::NodeListCull`, tail-called from `0x69fc60`): calls `0x657f50` and `0x675bb0` x2, walks a node list (`next` +40,
  u16 flags +0: bit 8 skip, bit 7 / bits 5-6 select a fade write at +32 / one of three sphere tests), appends each visible node's
  u16 instance indices (unrolled by 8) to the list at `[x19+32]`. [read] (0106)
- `0x742de0` calls `0x6a6ec0` (`grass::LayerCull`) directly at `0x742e98`: per layer (`[x3+24]`) `0x6a6f60` (`grass::BvhNodeCull`,
  recursive, node test `0x657f50` / `0x659f90`), whose leaves (u16 counts +24 / +26) tail-call `0x6a73c0` (`grass::BvhLeafAppend`:
  per item `0x659f90`, index appends, calls `0x72b660` / `0x72b740`). Seen in the sampler as 0x742de0 -> 0x6a6ec0 (0037's
  chain names `0x6a6d80` between them; both may hold). [read + measured] (0106)
- Cost, Gaur Plain `ma0301`, perf_rotate turns, the user's ini (grass distance 4, dense max 2.5), 120 fps, dev c2a45aa: `0x742de0`
  2.50 ms/frame on the builder (45 % of it) = `0x6aa520` 0.76 (host: `emit` 0.51) + `0x6a6700` 0.67 + `0x6a6ec0` 0.46 + `0x6a87e0` 0.32
  (half in the guest's `sinf`/`cosf`) + `0x69fc60` 0.22; `0x659f90` alone 0.55. Colony 9 `ma0101`: 0.29 ms. [measured] (0106 R1/R2)
- Camera cut in the Gaur Plain cutscene: the builder spends ~52 ms in one frame in `0x69fc60` -> `0x6a0cc0` (cell release with the
  pool free inline) / `0x6a3ba0` at grass distance 4; the same cut is a 15 ms frame at distance 1. [measured] (0106 R5/R6, issue 0110)
- Camera-cut mode: the caller passes a cut byte as w1 (`ldrb w1,[x3,#0xae3]` at `0x742eb8` and `0x69f884`). With bit 0, `0x69fc60`
  sets `[grid+0x78] = 15`, `[grid+0x6c]` bit 7 (bit 5 cleared), then runs one pass per group (count `[[grid]+0]`; 10 at ma0301),
  each pass walking **every** group (not the round-robin one) and calling `0x6a0cc0(grid, mask)` once (mask = groups whose walk
  returned 1). Without it: `[grid+0x78] = 0`, one pass, one group. [read] (0110)
- `0x6a3ba0` skips its 26-cells-per-walk cap while `[grid+0x78] != 0` (`0x6a45d0`; else `0x6a46b0` writes -10000 to the group's
  last-cell record `[x1]`, `[x1+8]` and returns 0: walked again on a later frame). Old cells outside the square get u16 +2 bit 8
  (`0x100`, released by the next `0x6a0cc0` without a fade) when `[grid+0x6c]` bit 7, else they fade. New cells are placed in
  raster order (outer loop over columns `x20`, then rows), not nearest first. Per sample: jitter `0x99ab00`, a walk over the
  terrain meshes `[grid+0x60]` (count `[grid+0x68]`) and their BVH (`0x6a40c0..`), leaf triangles tested by `0x6a11c0`
  (`0x6a41ac..`), height bins `0x6a2d40`. [read] (0110)
- `0x6a0cc0` (`grass::GridCellRelease`): walks every cell of every group's list (`[grid+0x158][g]`, next +0x28) on each call; per cell
  a state step in u16 +2 (bit 8: unlink + free inline with neighbour merge; bit 0 clear: new; alpha +0x20 <= 0: unlink +
  `0x6a0970`). Runs while `[grid+0x84]` < 29 frames since the last change (reset by `[grid+0x6c]` bit 5 or a change). [read] (0110)
- `0x6a11c0` (`grass::GroundTriTest`, 0x6a11c0..0x6a1790): one ground sample (`[x0+0xd0]`, `[x0+0xd8]`) against one triangle
  (x1: u32 vertex indices +0/+4/+8, u32 mask +0x20 tested against `[x0+0x70]`; vertices 8 bytes at `[[x0+0x58]+0x18]`), w0 bit 0 =
  hit; callers `0x6a41c4` (kind 3), `0x6a202c` (`0x6a1ee0`, kind 2), and four sites `0x6a5368..0x6a5fc8`. [read, outputs beyond w0
  not read] (0110)
- Cost of the cut (Gaur Plain cutscene, x4 / dense x2.5, run 20261218-175347): placement (`0x6a3ba0` + `0x6a11c0`) ~60-70 % of
  ~57 ms, `0x6a0cc0` passes ~15-40 %, pool split/free and jitter < 5 %. Dense ring radius 125 = 132k samples, 75 = 50k (cut 29.8 ms,
  run 20261218-175931), console 50 = 21.6k (15.2 ms at distance 1): ~0.36 us per sample lifted. [measured] (0110)

## Ground placement, read for the host versions (0110, `grass_place.cpp`)

- `0x6a11c0` outputs [read] (0110): after the mask test (`[T+0x20] & [G+0x70]`, else w0 = 0) the three edge cross products of the
  sample against the triangle's xz (vertices `[[G+0x58]+0x18] + 8*[T+0/4/8]`); any product pair < 0 (or unordered): w0 = 0, nothing
  written. Inside: height `[G+0xd4]` from the plane `[[G+0x58]+0x20] + 12*[T+0x18]` (`p0*(A.x-x) + p2`, then `+ p1*(A.z-z)`, fused),
  normal `[G+0xe0..0xe8]` = (-n0, n1, -n2) of `[[G+0x58]+0x28] + 12*[T+0x1c]`, both written before the colour test. Colour: vertex
  RGBA bytes at `[[G+0x58]+0x30] + 4*[T+0xc/0x10/0x14]`; interpolated along the two edges whose x straddles the sample (|product| >
  0.001; the crossings go to stack slots `x29-8` alpha, `x29-48` RGB vectors, `x29-56` z with x29 = sp - 64), then between the
  crossings by z; near a vertex (product within 0.001) only that edge is used, exactly on it the vertex colour. Kept when the
  interpolated alpha >= 250, else when `rand % 250` (`0x99a9c0`) <= alpha: RGB to `[G+0xdc..0xde]`, w0 = 1; else w0 = 0. (0110)
- Mesh `M` (`[G+0x58]`, the list `[G+0x60]` count `[G+0x68]`) [read] (0110): box max x/z at +0/+4, min x/z at +8/+0xc; triangles
  `[M+0x10]` (0x24 bytes: 3 vertex indices, 3 colour indices, plane index +0x18, normal index +0x1c, mask +0x20); grid BVH root
  `[M+0x38]` (12-byte nodes: u32 table offset +0, u16 origin / inverse-size indices +6 / +4 into the 8-byte pairs at `[M+0x50]`,
  u16 mask +8, u8 cells x / z +0xa / +0xb); cell table `[M+0x48]` (u32: 0 empty, bit 31 = leaf: index into `[M+0x40]` = {count,
  triangle indices}, else a child node index); instances `[M+0x58]` (0xc0 bytes; none: skipped), their BVH nodes `[M+0x60]` (32
  bytes, walked from the first by `0x6a2260`) and index list `[M+0x68]`: the sample is moved into each instance it falls in and
  its model tested by `0x6a2460` (which calls `0x6a1790`), `[G+0xd0..0xd8]` put back after.
- Sample loop of `0x6a3ba0` (`0x6a3fe4..0x6a43a4`) [read] (0110): sample i of side^2 (`[x29-88]`, side `[x29-76]`): x = (i % side) *
  step + x0 - step * rand01, z = (i / side) * step + z0 - step * rand01 (`0x99ab00` twice; step v13, x0 `[x29-80]`, z0 v11) to
  `[G+0xd0]` / `[G+0xd8]`; heights found go to the list `[G+0xf0]` (8 bytes: f32 height, RGBA), count `[G+0xf8]` <= 10, a height
  within 2.0 (v10) of a listed one replaces it only if higher; then per height: colour variation if u8 `[[G+0x48]+2]` = v != 0
  (each channel + 4 * (rand31 % 2v) - 4v, clamped 0..511, halved; `0x99a8e0` x3), `0x6a2d40` bins it (5 height bins `[G+0x130]`,
  buffers `[G+0x108..0x128]`, a bin of 5 is flushed into a pool node), w0 bit 0 = no node left (ends the cell). Between samples
  the loop passes `0x6a3fcc` (after one with ground) or `0x6a4394` (after one without); x23 holds the bins' result only at the
  first. Registers live at the exit `0x6a43a4`: x19, x29, sp, d8, d10, d14, d15 (all else reloaded). (0110)
- Random numbers [read] (0110): one MT19937 at main+0xc245e8 (624 words), count `+0xc24fa8` (decremented; refill `0x652b00` when it
  was <= 1), pointer `+0xc24fb0`; `0x99ab00` = tempered word * (1 / (2^32 - 1)) in double (the constant 0x3df0000000100000, genrand_real1; not 2^-32, which rounds ties differently: 0110 AB runs), then to float, `0x99a8e0` = tempered >> 1 (31 bits), `0x99a9c0(n)` =
  that % n. Shared by the whole game, so grass jitter differs run to run.

## The per-frame culls, read for the host versions (0108, `grass_cull.cpp`)

- `0x659f90` unordered [read] (0108): `fcmp d, s0` then `b.le` to the next plane: an unordered compare sets NZCV = 0011, which is
  `le`, so a NaN distance **passes** the plane (the 0106 line above says "unordered: return 0"; the lift's `cond(13)` says pass).
  Products and sums: d = w + ((x*px + y*py) + z*pz) (fmul .4s, faddp, ext, fadd, fadd), no fused ops. (0108)
- `0x657f50(camera, w1)` with w1 & 0xffff = 0 returns camera + 1168 (the camera position, 16 bytes) and writes nothing; `0x6a6700`,
  `0x6a6f60` and `0x6a6d80` call it with 0 only for that. [read] (0108)
- `0x6a6700` (`grass::NodeListCull`) [read] (0108): x0 = grid G, x1 = camera, x2 = R (layer records `[R+32]`, 64 bytes per layer).
  Step = `[[main+0xc0fd10]+0x38f4]` x 1/15 (`0x3d888889`). For each group g < `[[G]+0]` (signed >= 1) and each node of its list
  `[[G+344]+8g]` (next +40), layer = u8 `[[G+8] + 12g + 4]`: skip count u16 +0 = 0 or flags u16 +2 bit 8. Bit 7 (fading): bits 2-3 = 1
  -> fade out (alpha f32 +32 -= step, 0 when <= 0; 0 at once when the camera's cut byte `[camera+0xae2]` bit 0), else fade in (alpha
  = step + alpha; at >= 1.0 or the cut byte: alpha = 1.0, bit 7 cleared, flags written). Sphere test (planes camera + 1392, centre
  node + 4) with bound by flags: bit 6 56.57, bit 5 28.28, bit 9 14.14, else 7.07 (cell half-diagonals). Visible: `[Q+32]` u16 +=
  count (Q = `[R+32]` + 64 x layer), the histogram u16[16] at `[Q+16]` gets +1 per instance (instance i at node + 88 + 32i, bucket =
  ((a >> 8) + (a >> 16) + (a >> 24)) & 15 of its address: the 16 split stream regions of the draw `0x6aa520`), then one call through
  the member-function pointer `{[[Q+56]+32], adj [[Q+56]+40]}` (this = R + adj >> 1; adj bit 0 = virtual) with x1 = `[Q+56]`, x2 =
  node, w3 = layer. The two copies of the unrolled histogram loop (flags bit 7 set / clear) are the same code. [read] (0108)
- `0x6a6ec0` (`grass::LayerCull`) [read] (0108): x0 = O, x1 = camera, x2 = P, x3 = T; returns at once when u32 `[T+24]` = 0, else
  writes `[O+8]` = P, `[O+16]` = T, then for each root i < `[T+24]` (node array `[T+8]`, 32 bytes a node) calls `0x6a6f60(O, root,
  camera, s0 = f32 [[O+0] + 24 x u16 [root+28] + 12])` (the layer's fade distance; the root itself is not sphere-tested).
- `0x6a6f60` (`grass::BvhNodeCull`) [read] (0108): node N = {centre xyz, radius +12, u32 leaf list offset +16, u32 child list offset +20,
  u16 leaf count +24, u16 child count +26, u16 layer +28}; on when (radius + s0)^2 >= |N - camera position|^2 (`b.ge`, unordered
  out). Leaf count != 0: tail call `0x6a73c0(O, layer, [[O+16]+16] + [N+16], count, camera)` (children not visited); else each child
  (u16 indices at `[[O+16]+16] + [N+20]`, node `[[O+16]+8] + 32 x index`) that passes the sphere test with its own radius recurses.
  `0x6a6d80` is the same function with `0x6a70a0` as its leaf. [read] (0108)
- `0x6a73c0` (`grass::BvhLeafAppend`) [read] (0108): layer record rec = `[O+0] + 24k` (f32 +8 = r8, +12 = r12); per item (u32 index
  into the 16-byte items `[[O+16]+0]`, distance squared to `[[O+8]+80]`): skip unless r12^2 >= d2; sphere test with bound r8; then
  bands of d2 against (3.3 r8)^2, (2.5 r8)^2, (1.7 r8)^2 and (0.95 r12)^2 decide between: append type A (count `[Q+32]`, histogram
  `[Q+0]`, member `{[[Q+48]+24], +32}`), append type B (count, histogram `[Q+16]`, member `{[[Q+56]+32], +40}` with s0 = the fade
  alpha: 1 - (sqrt(d2) - 0.95 r12) / (0.05 r12), or `0x72b660`'s), or no append; Q = `[[O+8]+32]` + 64k, bucket = u8 [item+15] & 15.
  The fade tracker `[[O+8]+40]` (`0x72b660` / `0x72b740`, item in x1, w2 = in / out; `[camera+0xae8]` != 0 snaps it) and sqrtf
  (`0x9d1380`, only for a NaN root) are the only other callees. [read] (0108)
- `0x72b660` (`grass::FadeTrackGet`) / `0x72b740` (`grass::FadeTrackSnap`) [read] (0108): a tracker {entries 16 bytes `[+0]` (u32
  flags bit 0 = used, f32 alpha +4, item +8), count u32 +16; active list `[+8]` of entry pointers, count u32 +20}. Both find the
  item's entry in the active list or take a free one (appending it); Get returns its alpha in s0 (1.0 with no free entry) and marks
  it fading in or out (flags bits 1-2), Snap sets alpha to 1.0 / 0.0 at once. [read] (0108)
- The member calls of both culls are list builders [read] (0108; seen as targets in run 20261218-204812): the object at `[Q+48]`
  (leaf type A) / `[Q+56]` (node list, leaf type B) is the current block of a per-layer list {u32 count +0, entries pointer +8, next
  block +16, member pointer +24 = the list's next state}; this = the layer records' owner, whose `[+48]` holds the list arena (base
  `+0x7150`, u32 cursor `+0x7160`). Type A: `0x6a8700` (first block: 512 bytes from the arena, entries 8 bytes, state -> `0x6ad6f0`),
  `0x6ad6f0` (append the item pointer; at 64 entries state -> `0x6ad720`), `0x6ad720` (new 552-byte block, linked at `[old+16]`, stored
  at `[Q+48]`); arena exhausted: `[Q+32]` - 1 and count 0. Type B (`0x6a8760` / `0x6ad850` / `0x6ad8a0`) and the node list's
  (`0x6a86a0` / `0x6ad940` / `0x6ad970`) are the same machine; type B also stores s0 (the fade alpha). So a call writes its own member
  pointer: a recorder patched into it is overwritten, and an A/B has to run them for real and restore the arena cursor. [read]
- Callers after both culls read no scratch register: `0x742de0` (after `0x742e98` and `0x742ec0`) and `0x69f89c` set x0..x18 and the
  flags before use and read no v register; the callee-saved d8-d15 are kept in their low 64 bits only (AAPCS64; the game's `ldp d`
  zeroes the upper halves). [read] (0108)

## Distance options, what the port does (gfx_ns2.cpp section 3)

- [xc1de] grass_distance scales (sparse groups' radii and layer fade distances at most x4 `kGrassSparseMax`, material fade ends at the full factor up to x8, grid radii capped 300 < bitmap 570). The dense group is converted at chunk load when d > 1, d = the ring factor (`[xc1de] grass_dense`, issue 0056: `auto` = min(f, 1.5), else its number up to the reserved range, 4 at most; past 2.5 only while the host draw and cull run):
  10-unit cells (+5 = 1), level doubled (same 0.71 spacing), radius 50 x d; live, only the radius changes (a live cell-size change would leave 5-unit cells outside the bitmap). Limits: lifted draw time (before 0060), cell pool 0x380000 (fixed by fx_arena sets), the 3 MiB instance stream, the u16 count (below). [read, measured] (0037, 0057, 0064)
- Draw / LOD distance (prop `.te` tables) was removed in 0032: far props 6060..90060 / 2060..5060 are never reached; only 91 small props have usable distances; the far scenery is terrain and map models they do not touch. [measured on layouts]
- ma2101: the white tendrils are the dense group (group 4, layer 4), the red-topped stalks other grass layers; the **glowing stalks are props**, prop 19 of `inst/out/00001.te` (849 placed in `inst/pos/00000.et`): full model to
  57 units, a single triangle to 228. The game's grass data does not reach them; the port scales their own tables with Grass distance: [props.md](props.md). [read + measured] (0137)
- Placed props: `inst/pos/*.et` = u32 count, u32 offset, records of 112 bytes: 4x4 matrix, position +64, radius +76, centre +80, prop index u32 +92. [read] (0137) The LOD distance is measured to the matrix translation at +48, and the culling nodes in the same chunk limit it too: [props.md](props.md). [read] (0137)
- Conflicts: 0037's first round said the material fade end (+0x1c) was the dense ring (poke at ma0101 materials, run 20261213-215656, softened the edge); the reopened round (user: ring unchanged at x8) found the ring is the hard-coded 50 (`0x6a3c6c`), the material ends only soften
  what lies inside and beyond. Both observations hold; the second is the cause of the ring. 0057 described list 2 as "the fading cells"; 0060 measured all instances sit in list 2.

## The 16-bit instance count of a list and the dense range (0056)

- The layer record's u16 instance count (`[Q+32]`, Q = `[R+32] + layer*64`; the draw's `[L+0x20]`) is added to by the cull (`0x6a6700`: the node's count; `0x6a73c0`: one per item) and wraps at 65536 with no check. The draw `0x6aa520`
  uses it for two things only: "is it zero" (a count of exactly 65536 reads as empty: the grass vanishes for a frame) and how far the stream position `[W+8]` moves on after the list (`0x6aa754`: header 0x80 + count x 0x38). The records themselves
  and the 16 per-bucket u16 counts (`[L]`, `[L+0x10]`) hold the full number. After a wrap the position is 65536 records short, so the next lists overwrite this list's records: screen-filling triangles, white areas. [read, measured] (0056)
- Gaur Plain `ma0301`, `[xc1de] grass_distance` 4: dense ring x2.5 / 3 / 4 = at most 36511 / 52371 / 82749 instances in one list; a full flat floor in one view (computed): 33908 / 49588 / 82124 (about 82000 x (d / 4)^2). ma2101: 40472 at x4. The
  cell pool in use on a full floor is about 16.1 MiB at x4 (51.2 bytes an instance) plus 1.5 MiB for the other groups, so the game's 3.5 MiB node and our blocks must hold `16.1 x (d / 4)^2 + 2` MiB. [measured] (0056)
- Fix in host code (`grass_cull.cpp` `sat16`: the count stops at 65535; `grass_draw.cpp`: the position moves on by the 32-bit sum of the bucket counts when it passes 65535). With the host cull and draw on, x4 on Gaur Plain runs: largest list 86267, pool never
  empty (least free 4708 of 21504 KiB), stream 93695 records of 224694 a frame. [measured, run 20261224-195146] (0056)
