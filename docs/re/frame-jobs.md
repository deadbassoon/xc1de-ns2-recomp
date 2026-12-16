# Frame structure and the job system (main's frame, the render job, the worker update passes)

Built from: issue 0077 (lift read of `0x9c7ec0`, `0x9b4950`, `0x9b4fc0`, `0x9b3be0`..`0x9b4860`, the job-system calls; vtable and
function-pointer values read from the relocated image), 0053 / main_spin.cpp (the wait `0x9b1ba0`), 0054 (guest-83 = frame builder).
Conventions: [README.md](README.md). Related: [app-components.md](app-components.md) "Main loop, timing, job system", [framerate.md](framerate.md).
Open: (the assignment of objects to worker lists is now read: see "How objects get onto a worker's list");
what exactly the pass-C objects write that the render job reads (the data dependency is inferred from the classes, not traced).

## The job/frame system object G

- `main+0xbfb4a8` holds G (also reached as `[[main+0xbce620]]`). [read] (0077)
- `u32 [G+444]` worker count; `[G+0x2448 + i*8]` worker object i (`+416` u32 its index, `+424` its thread handle, `+456/+464` time stamps,
  `+480` a lock-owning object). `job::CurrentWorkerIndex` `0x9b08c0` finds the caller's index by thread handle. [read] (0077)
- Per-worker 64-byte slots at `G+448 + i*64`; `[slot+8]` (= `G+456 + i*64`) is the head of worker i's **update list** (intrusive, node
  `+0` next, `+16` the object). `[G+832 + i*8]` is where pass B stopped in that list (pass C resumes there). [read] (0077)
- Job ids (u32, -1 = none): `[G+0x2478]` the render job, `[G+0x247c]` pass A, `[G+0x2480]` pass B, `[G+0x2484]` pass C; made once by
  `0x9b3be0..` with `job::Create` `0x9b3460` (n entries) and `job::AddEntry` `0x9b2840` (x1 = function, x3 = argument, x5 = worker,
  1-based). The function pointers are read from `main+0xbe6a20/28/30/38`: `0x9b41e0`, `0x9b42a0`, `0x9b4320`, `0x9b4400`. [read] (0077)
- The render job has one entry on worker `job::RenderWorkerIndex` `0x9b1070` (3 when there are more than 2 workers). Passes A, B and C
  have one entry per worker i (x3 = i, x5 = i + 1): each entry walks **that worker's** update list. [read] (0077)
- `[G+0x248c]` flips 0/1 every call of `0x9b4950` (a double-buffer index; `0x9b4b60` clears `[G+0x2f90 + idx*4]`). `u8 [G+424..428]`:
  frame-phase counters (mod 3 at a nominal 60 fps, mod 2 at 30) handed to the passes. [read] (0077)
- `u32 [G+432]` flags: bit 1 = paused (no render job), bit 4 = the render job waits at its start (spins up to 0.1 s) until bit 5,
  bit 5 = set by `0x9b4cd0` ("release the render job"), cleared at the end of `0x9b4fc0`. [read] (0077)

## The job calls

- `job::Post` `0x9b1340` (job id): queues the job and signals the workers' events (indirect call at `0x9b16d8`). [read] (0077)
- `job::WaitJobDone` `0x9b1ba0` (job id, 0): the busy wait of 0053; runs queued jobs itself through `job::RunQueuedJobs` `0x9b5ee0`. [read] (0053)
- `job::RunOnWorkerAndWait` `0x9b31a0` (worker, fn, arg, ...): makes a one-entry job on that worker, posts it and waits (the limiter
  uses it, below). [read] (0077)

## Main's frame (`app::FrameFunction` `0x9c7ec0`), in the mode the game runs

`frame::SetParallelRender` `0x9c77b0` (called once at boot from `0x5a00` with 1) sets byte `main+0x1344770`; `0x9c7ec0` copies it to
`main+0x1344771` at its end and `frame::ParallelRender` `0x9c77d0` returns that copy. With it set (the normal case) the frame is: [read] (0077)

1. `0x9b2090` / `0x9b4860` (pause loop), dt `0x9b1020`, fixed 30 Hz tick `0x9735e0`, `0x9b4b60` (frame begin: worker stamps),
   `0x9c6aa0`, app walks `0x9c7ce0`, `0x9c7a80`.
2. `frame::PostRenderJob` `0x9b4d40` (at `0x9c7f44`): posts the render job unless paused.
3. `frame::PostFrameJobs` `0x9b4c60` (the list at `G+0x24c8`, 12-byte records, `+9` next index), app walk `0x9c7b80`,
   `frame::ReleaseRenderJob` `0x9b4cd0` (sets bit 5; with ParallelRender it returns here, otherwise it waits for the render job and
   tail-calls `0x9b4950`).
4. `frame::WaitRenderJob` `0x9b4d80`: waits for the render job (the 6 ms wait, return address `0x9b4ddc`), then the frame jobs
   (`0x9b4e1c`), then a per-worker loop.
5. `0x9c7c40`, then `timing::FrameTick` `0x9b4fc0`: stamps, **`frame::RunWorkerPasses` `0x9b4950` (at `0x9b50c4`)**, then
   `timing::LimiterCall` `0x972b50` -> the limiter `0x979680`, clear bit 5, the dt write `0x9b5118`, `0x9b5180`.
6. Callbacks at `main+0x1344778` (16-byte records), return; the engine run loops.

So the render job of frame N runs during steps 3-4 of frame N; the worker passes and the limiter run **after** it has ended and
before the next render job is posted: they are on the builder chain. Without ParallelRender (not used) `0x9b4950` runs from step 3
and the render job is posted after it (`0x9c7f60`).

## The worker update passes (`frame::RunWorkerPasses` `0x9b4950`)

- Pass A `0x9b42a0` (job `[G+0x247c]`, return address of the wait `0x9b4a38`): for each object in the worker's list, vtable +16
  (obj, `[G+424]`, `[G+425]`). [read] (0077)
- Pass B `0x9b4320` (`0x9b4abc`): for each object while vtable +48 returns 0: `0x9736b0`, then vtable +24 (obj, `[G+426]`, `[G+427]`,
  `[G+428]`); remembers where it stopped in `[G+832 + i*8]`. [read] (0077)
- Pass C `0x9b4400` (`0x9b4ad8`): from that point, for each object while vtable +48 returns 1: the same vtable +24 call. [read] (0077)
- B and C are skipped when the nominal rate (`0x973560`) is 30. Each pass is posted and waited for at once: main waits until every
  worker has walked its list, so the slowest worker's list bounds the pass. [read] (0077)
- The update-list objects are classes with this vtable shape (+0 / +8 destructors, +16 pass A, +24 pass B/C, +48 the pass number; no
  RTTI). Seen in the sampler under the passes (75edcb6, perf_rotate, 120 fps unpinned) [measured] (0077), vtables read from the image [read]:

| vtable | +16 (pass A) | +24 (pass B/C) | share of pass C CPU | what |
|---|---|---|---|---|
| `0xb82628` | `0x19980` | `0x19b80` | 63 % (the pose blend `0x19e20` under it) | animation: pose evaluation (0075) |
| `0xbba278` | `0x67e820` | `0x67ea20` (-> `0x6d53a0`) | 13 % | renderer-side model object [guess] |
| `0xbb96c8` | `0x654880` | `0x654a80` (-> `0x9a2de0`) | 5 % | fx [guess] (fx_arena area) |
| `0xbbce08` | `0x7b4290` | `0x7b4490`, +40 `0x7b4580` | 5 % | ? |
| `0xbbb4d0` | `0x711900` | `0x711b10` | 1-4 % | ? |
| `0xbbbde0` | `0x748510` | `0x7486f0` | <1 % | ? |
| `0xbaf010` | `0x4cc5d0` | `0x4cc7d0` | <1 % | ? |
| `0xbcc770` | `0x9a21c0` | `0x9a23c0` | pass B | ? |

- Pass C CPU, 75edcb6 unpinned 120 fps, per frame (sampler, busy samples): guest-84 0.67 ms, guest-86 0.60, guest-82 0.36, guest-85 0.27,
  main 0.24, guest-83 0.19; total 2.33 ms (pass A 0.15, pass B 0.03). The lists are unbalanced: the slowest is 1.7x the mean. [measured] (0077)

## The limiter's job on the render worker

- The limiter `0x979680` first calls `job::RunOnWorkerAndWait(RenderWorkerIndex, 0x9797c0, device)` (call at `0x9796f4`, fn from
  `main+0xbe6508`): `0x9797c0` runs on guest-83 and calls `0x75f520` (object `[main+0xc0fd40]`), which ends in `nvnSyncWait` (a GPU
  fence wait), then `0x9736d0(2)`. Main waits for it at return address `0x9b33d4`. [read] [measured: nvnSyncWait under it] (0077)
- It makes two more render-worker jobs later in the limiter: `0x979aa0` (-> `0x979bd0`, call at `0x979a6c`, fn from `main+0xbe6510`) and
  `0x979ba0` (-> `0x75f3e0`, call at `0x979b70`, fn from `main+0xbe6518`, only when a global object pointer (read at +0x8c0) is non-null). [read] (0077)
- Probe run of 75edcb6 (perf_rotate, 120 fps unpinned): main waits 0.15-0.31 ms a frame at `0x9b33d4`; pass C 0.76 ms; the render gap
  1.40-1.56 ms. [measured] (0077)

## How objects get onto a worker's list, and the measured balance (0077 leg 2)

- `frame::RegisterUpdateObject` `0x9b3820` (x0 = object; `0x9b3a80` is its sibling and also touches the slot lists, not read) [read, 0077]:
  picks the worker with the **fewest objects** (`u32 [G+448+i*64+52]` is each list's count; strict-less scan, so ties go to the lowest
  index), calls obj vtable +40 (obj, chosen index), then inserts the object into that list **sorted by vtable +48 (pass number)**:
  it walks the list while `node.vt+48(node.obj) < obj.vt+48(obj)`. Nodes are 24-byte records taken from the slot's pool (`[slot+40]`,
  `[slot+48]` entries, first with next == 0), linked circularly through the sentinel `[slot+8]`; it bumps the count. So the balance
  is by **object count at registration time, not by cost**, and it is never redone (objects added later land on whichever list is
  then shortest).
- Probe B (`[xc1de] pass_probe`, issue 0077) on `perf_rotate`, `ma0101`, 120 fps unpinned, DLL a9c8178, per frame, pass C
  [measured] (run `main-gap\runs\20261216-042335` native_blend=0, `20261216-041718` native_blend=1): about 300 `0xbbce08`
  objects sit on **every** list (+ ~90 `0xbaf010`, 20-40 each of `0xbba278`, `0xbb96c8`, `0xbaefc8`, `0xbb9680`...), so counts are
  equal by construction; the cost differs only with the animation objects (`0xb82628` blend, `0xb82698`):
  | worker (w0 = main) | w0 | w1 | w2 | w3 | w4 | w5 | sum |
  |---|---|---|---|---|---|---|---|
  | native_blend=0, pass C ms | 0.255 | 0.439 | 0.216 | **0.854** | 0.597 | 0.266 | 2.63 |
  | `0xb82628` objects on the list | 0 | 17 | 8 | 37 | 19 | 5 | |
  | native_blend=1, pass C ms | 0.245 | 0.254 | 0.177 | 0.314 | 0.235 | 0.252 | 1.48 |
  Slowest / mean: 1.95x with the scalar blend, **1.27x with the native blend**. Start latency of an entry after the first entry of the
  pass is 0.00-0.01 ms (max 0.03-0.08): the workers wake promptly; the pass wait is all work imbalance. Pass A 0.07-0.09 ms per
  worker (0.13 summed), pass B 0.004. Entry i runs on a fixed thread (w0 = main itself).
- Main's wait at `0x9b4ad8`: 0.61 ms (native_blend=0) vs **0.08 ms** (native_blend=1); render gap mean 1.43 vs 0.94-1.08 ms. What is left
  in the 1.0 ms gap with the native blend: limiter spin 0.44-0.60, main's other work 0.38, limiter job wait `0x9b33d4` 0.2-0.28
  (counted outside the gap by the probe's rule), pass C 0.08.
