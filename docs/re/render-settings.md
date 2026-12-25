# Render settings: lib_nx.ini, the settings object S and the post-effect slots P

Built from: issues 0012, 0033 (the live switches), 0115 (which switch does what), 0136 (tone map, HDR). Code: `xc1de/src/features/gfx_ns2.cpp` sections 1 and 2.
Conventions: [README.md](README.md). Open: which scene asks for light shafts, which area has a cloud texture, the seam in 0118.

## The file

- The game reads `monolib/shader/lib_nx.ini` from the **Switch 2 add-on's** RomFS (title 0100ff500e34b001), which carries a full asset set of its
  own, not from the base game's copy; a layer over the base RomFS alone changes nothing. [measured: seven switches set to off, all seven bytes of S
  still 1 with the base layer, all 0 with the add-on layer] (0115)
- The two copies differ in a few values (red_hdscl, red_AtMin, red_AtRate, shadowHalf). [read] (0115)
- Parser `main+0x672540`: 217 names (table `main+0xbf4738`), each stored at a fixed offset, through two bases: S and S+0xc18. [read] (0012, 0115)

## S and P

- R = `[main+0xc0fd10]`, S = `[R+0x70]`, P(i) = `[R+0x1a0+8*i]` for 8 slots, current slot `u32 [R+0x393c]`, mode `u32 [R+0x39e8]`. [read] (0012)
- **P has S's layout from S+0xce0 on**: P offset = S offset - 0xce0. [measured: values of both compared] (0115)
- `main+0x70ae20` copies S to P only when the mode changes, so a live change has to write both. [read] (0012)

| key | S | P | what the byte does |
|---|---|---|---|
| bloom | 0xd1c | 0x3c | works live: about 10 passes go. [measured] (0115) |
| tssao | 0xe5c | 0x17c | works live: 5 passes go. [measured] (0115) |
| ssr | 0x1172 | 0x492 | overwritten with 1 every frame by `main+0x67a2c0`; asked only through `main+0x70b5d0` (x0 = P, w0 = drawn?), by the passes `main+0x715d90` and the frame constants `main+0x74f2f0`. Answering 0 there: 3 passes go, only the water changes. [measured] (0115) |
| godray | 0xdcc | 0xec | `main+0x6f29b0` draws shafts when it is set and byte 2 of the per-view flags `[[R+0x88]+0x3a0]` (rebuilt each frame from the objects in view) is too; that byte was 0 in every scene tried. [read; scenes measured] (0115) |
| AntiAliasing | 0xddc | 0xfc | no effect: the main view always takes the DLSS path, whose switch `u8 [R+0x3970]` is set again every frame (`main+0x6edb20` -> `main+0x67c190`). [measured] (0115) |
| shadowCloud | 0x108d | 0x3ad | `main+0x6eb3f0` uses it only with a cloud texture, taken by `main+0x6dd920` from the area's list `[[[R+0x88]+0x10]+0x18]`; the list is empty in Colony 9 and on Gaur Plain. [read; lists measured] (0115) |
| TransReduction | 0x12a8 | 0x5c8 | `main+0x6ef280`: which buffer is bound, not its size. Off alone changes nothing visible. [measured] (0115) |
| trans_red_sclX / Y | 0x12c8 / 0x12cc | 0x5e8 / 0x5ec | the effects' target size as a part of the render size (0.5: 640x360), read each frame by `main+0x70b040`, live. At 1.0 the targets are 1280x720, but the haze is missing in the top left quarter of the picture. [measured] (0118) |

## End of the frame: tone map, formats, HDR (0136)

Names are shader hashes; the texture numbers of a trace differ between runs.

- Scene colour: R11G11B10F at render size, linear light, values above 1 kept (up to 11.8 in Satorl Marsh). [measured] (0136)
- Sky: one full-screen pass (fs `36f8c944`): gradient, sun glow and distance fog from constants, no sky texture. [read; measured: covers the sky] (0136)
- Grading volumes: two 16x16x16 RGBA8 targets, drawn every frame slice by slice (fs `4dc5fbdd`), each a blend of two source volumes: near and far. [measured] (0136)
- Tone map (fs `3b9a6b82`, `20e11eb8` with two volumes; `b3bd5ba0`, `3c0820b1` with one): colour / exposure (1x1 R16F), clamp to 0..1, power c3[2].x (1/2.2), volume lookup, mix by c3[2].w (1).
  Far volume weight = clamp((distance - c3[1].x) * c3[1].y)^c3[1].z * c3[1].w; 1 at the sky. No dither. Recomputed from copied inputs, it matches the target. [read; measured] (0136)
- Its target is **R11G11B10F and holds display-encoded colour**: steps of 2 / 2 / 4 codes of 255 from 0.5 to 1. It is the DLSS input. [measured] (0136)
- DLSS is created with the LDR flag and writes RGBA8; a compute pass (cs `0794aaf8`) copies that to the window, then the UI is drawn. [measured] (0136)
- HDR output: none. `main` imports no `nn::vi` HDR function (only Initialize, OpenDefaultDisplay, CreateLayer, GetNativeWindow, DestroyLayer, CloseDisplay, Finalize), and no run logged an NVN2 HDR window call. [measured: import list, logs] (0136)
