# Pre-rendered film (0027) and the cutscene effect crash (0026)

Built from: issue 0027's Evidence, `xc1de/src/features/film_slot.cpp` header, issue 0026 (the crash itself is in [renderer-fx-arena.md](renderer-fx-arena.md)). Conventions: [README.md](README.md).
Open: the film's audio/picture offset (1 s, `movie: audio gate`) was not traced to code; how the game reads the player's picture state beyond the two copy functions.

## Film playback [read + measured] (0027, film_slot.cpp)

- The film (AV1 via nn::codec, software decode dav1d, Vorbis) is drawn by a layout node: vtable `main+0xbbc998`, draw virtual `0x7ac890` -> `0x7ac570`. The picture lives in a ring of 4K NV12 storage buffers, one descriptor per UI ring slot at `node+0x910 + i*0x28` (+0x08 size s32, +0x10 address; read by `0x76e2e0`; 3840 x 2160 x 3/2 bytes).
  The draw binds the slot of the UI write index `main+0xc10360` (GOT `0xbe4ab0`), advancing on the 30 Hz tick: 0/1 at 30 fps, 0/1/2 otherwise. The node's other per-slot descriptor `node+0x988` is read at the read index `0xbf7c18` (`0x7ac6a0..0x7ac6bc`); the draw reloads the index at `0x7ac59c`.
- The copy: the player thread decodes into one of two picture buffers (player +0x348 / +0x350, index +0x340, ready flag +0x358 + index; `0x640220..0x64024c`); the node's picture source virtual `0x6367e0` (pointer at `0xbb8300`; x1 = dest slot, w2 pitch, w3 rows, w4 mode, w5 bit 0 = do it) copies the newest row by row, reading the player through `0x63c580 / 0x63c5a0`, on a thread other than the draw's, at the end of a slot's tick.
- **Judder cause**: the game copies each picture into the write slot near the end of its tick; at 60 / 120 fps the draw shows slots the copy has not refilled for 3 ticks, so the film alternates between the current picture and one three ticks old (measured by reading back the bound buffer: pictures B365 B365 B365 B368 C366 ...). [measured] The fix in film_slot.cpp remaps the bound slot per picture.
- The GPU path: the NV12 buffer (one buffer, destination uv `0x23e0599000`, stride 3840) is converted by a fragment draw (fs 2041ee5c, ubo {3840, 2160, 1920, 1080}) into a 3840 x 2160 RGBA8 texture, then composited onto the swapchain image. Decode itself is clean (every picture decoded, placed and read once). [measured] (0027)
- The film is 307.46-341 s in the user's session; the sandbox's new-game opening has no film (save fixture film-0027 exists). `[xc1de] cutscene_fps` is 0 on 2.0.0.
- `[xc1de] ui_lerp` was a suspect (colour not checked against the snap) and ruled out by the slot finding.
