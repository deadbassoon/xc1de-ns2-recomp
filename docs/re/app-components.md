# App / component object model, the renderer chain and the frame loop

Built from: issue 0064 Evidence 8 (the W-bound proof, the most complete chain), 0026, 0032 (6b), 0035, 0066, and the header
comments of `xc1de/src/features/{framerate,main_spin,gfx_ns2,fx_arena}.cpp`. Conventions: [README.md](README.md).
Open: the job system's queues and worker threads (0047 / 0054 hold the profiles, not a structure map); what the other component
slots of the app table do.

## Process, framework, app (one of each per process, read 0064 ev. 8)

- Root process object, 0x1b0 bytes, vtable `main+0xbcd3e0`, constructed by `main+0x9b6f00` (ctor `0x9b6bb0`), whose only caller is `0x9c6a00` in the
  engine run `0x9c6760` (only caller `0x9b69e0`, from game main `main+0x71c0` at `0x7314`), before the frame loop `0x9c6a0c..0x9c6a2c`. [read] (0064)
- Parent process object, 0x1a8, vtable `0xbccc38`, made by `0x9a8d20` (ctor `0x9a8b40`) from the root's init handler `0x9b6da0` (vtable slot +0x70). [read] (0064)
- Framework, 0x278, vtable `0xbccad8`, made by `0x9a8c48` (a call site inside `0x9a8c30`) (ctor `0x9a7040`), from the parent's init slot `0x9a8c30` (data `0xbccca8`). [read] (0064)
- App "title", 0x680 bytes, class vtable `0xb81830` (base ctor `0x4980`), creator `main+0x500`. Registry at `0xbf0010` = {"title", 0x500}, {"title_melia", 0x5d0}, {0};
  `0x9a7de0` copies each into a 0x70-byte entry (creator at +0x50) in `[fw+0x208]`; entries are called only from the framework's init slot `0x9a76e0`
  (entry[0] when bit 3 of `[main+0xc25c50]` is set, else the next). Only one app runs; the `-app` host-arg path (two apps) is not reachable here. [read] (0064)
- App states: u32 `[app+0x200]`, only forward: 0 -> 1 (component table built, `0x4c20`) -> 2 (owner `+0x38 != 0`, `0x56a0`) -> 3 -> 4 (`0x5480`, running) -> 5 ... 10 (shutdown, `0x5180`). App update is `0x5480`. [read] (0064)
- Component table: vector at `[app+0x238]`, built by `0x7bc0` from `0x4c20` (called only from `0x55c0` = the app update in state 0). Lifecycle loops over the table: init `0x7d20`
  (slot +0x18), `0x7e20` (+0x38), `0x7ea0` (+0x40), teardown `0x7da0` (state 7, slot +0x30). [read] (0064)

## Components H and owner O, the renderer chain

All made once; the chain is the proof that one renderer / ctx / W exists per process. [read] (0064 ev. 8; the table there has the call sites)

| object | size / vtable | made by | held at |
|---|---|---|---|
| H = component 0 | 0x1a0, vtable `0xb83af8`; ctor `0x38cf0`, factory `0x47be0` (class id u32 `0xbf0078`) | `0x47be0` | `table[0]`; init slot `0x39350` (+0x18), `0x39470` (+0x38), `0x39640` (+0x40, also `0x39774` calls the dynres setter, 0035), `0x397b0` (+0x48), `0x39410` (+0x30 teardown) |
| owner O | 0xe50, vtable `0xbcc108`; ctor `0x99b120`, factory `0x99ce50`; refcount u32 `[O+0x10]`; `this` in global `main+0xbfb4a0` | `0x99ce50` at `0x393b8` in H init | `[H+8]`; `[O+0x38]` = the renderer handle |
| renderer handle | 0x18, vtable `0xbb9458` (deleting dtor `0x653b80` -> `0x653b20`) | job `0x653d50` (fn ptr only at `0xbe3500`; `0x653d10` from `0x393f4`) | `[O+0x38]`; returns at once if already set |
| renderer | 0x3b40, vtable `0xbb9f58`; ctor `0x675c50`, dtor `0x6768e0`, deleting `0x676e70`. Singleton pointer `[main+0xc0fd10]`, getter `0x675bb0` | `0x653ab0` | `[handle+0x10]` |
| render ctx | 0x3b8; ctor `0x67c320`, teardown `0x67c570` | `0x675c50` at `0x676648` | `[renderer+0x88]`; `[ctx+0x20]` = X (see renderer-fx-arena.md) |
| S | 0x18; maker `0x6dd980`, free `0x6dda00` | `0x67c320` at `0x67c3c0` | `[ctx+8]`; `[S+0x10]` = W |
| W (frame instance writer) | 0x30; ctor `0x775b70`, storage init `0x775bb0` | `0x6dd980` at `0x6dd9c4` | `[S+0x10]` |

Teardown (app shutdown only): state 7 -> `0x7da0` -> H slot `0x39410` -> `--[O+0x10]` -> O's deleting dtor -> `0x99b500` -> `0x99b560` queues job
`0x99bac0` (fn ptr `0xbe6760`), which deletes `[O+0x38]` and clears it -> handle dtor -> renderer dtor `0x6768e0` -> ctx teardown `0x67c570` -> `0x6dda00` frees W. Nothing
re-makes the renderer afterwards. [read] (0064). Unproven: the queued job runs once per queueing; nothing but the `0x7d20` loop reaches H's +0x18 slot; `-app` path.
[measured] one distinct W over a title return and 3 area changes (run 20261215-182128, 0064).

## Renderer fields seen so far

- `[renderer+0x88]` ctx; `[renderer+0x9d8]` dynamic-resolution controller D (0035); `+0x12ac/0x12b0` red_scl X/Y, `+0x12c0/0x12c4` red_hdscl X/Y (lib_nx.ini, 0035);
  `+0x39e8` render mode; `+0x3944` "force lowest rung" flag; `+0x3a6a` byte (1 = NS2 rung table); `+0x3a6c` bit 0; `+0x38f4` f32 grass fade rate; `+0x3b18` grass level bias;
  `+0x3b1c` u8 switch (the last four: read by the grass draw, `grass_draw.cpp`, 0060 / 0032). [read]
- Frame, as far as the grass and fx work needs it: `f_710067a040` (the frame, wrapped by fx_arena via fn_register on `0x653c10`) -> `0x67a1f0` -> `0x67a284` -> `f_71006d94f0`
  (writes X's arena offset 0 = the per-frame reset) then the draw `f_710067a2c0` -> `0x67a550` -> `0x67a640`. Game thread = guest thread 83 in profiles. [read] (0026, 0032)
- Frame builder `0x6a00c0` runs from the grid update `0x69f7c0` (call at `0x69f75c`) every frame and calls the grass draws per group (0057).

## Main loop, timing, job system

- Engine run `0x9c6760` -> frame function `0x9c7ec0`. dt = `0x9b1020` = `[*(main+0xbfb4a8) + 0x2f9c]`, written by `0x9b5118` (inside `0x9b4fc0`) each frame from `GetSystemTick()` (timer vtable `0xbcad30`,
  slots +0x88 / +0x98 / +0xa0), clamped to 1/30, driving the fixed 30 Hz tick `0x9735e0`. [read] (framerate.cpp header, 0053)
- Device vtable `0xbcae08`: slot +0xc8 = `0x98ba00` (period, constant 1/60), +0xe0 = limiter `0x979680`, +0x108 = load meter `0x9790d0`. See framerate.md.
- Job system: "wait until this job is done" `0x9b1ba0` (from `0x9c7ec0` through `0x9b4d80`, `0x9b4950`, the limiter's `0x9b31a0`); takes the job mutex, tests the job (`0x9b10e0`), runs
  jobs itself (`0x9b5ee0`), calls `nn::os::YieldThread` at lr `0x9b1cd4 / 0x9b1d48 / 0x9b1fac`. Job-system code range `0x9b1000..0x9b6200`. Main's long wait for the render job: caller `0x9b4ddc`. [read] (0053 / main_spin.cpp)
- Frame order, the render job, the worker update passes (`0x9b4950`) and the job ids in G: [frame-jobs.md](frame-jobs.md). (0077)
- Heap manager and allocators: memory-heaps.md. Allocator `malloc` = `main+0x76f0`, free `0x7760` -> `0x967170`; VAMM page alloc `0x969a40..0x96a400` (0032 6b).
