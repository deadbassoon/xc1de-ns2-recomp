# XC1 DE NS2: textures that turn to garbage now and then (plan)

Branch `feature/xc1de-tex-garble` (off `dev`). Opened 2026-12-09.

## Symptoms

- Save-slot pictures on the save/load screen sometimes show random colours and noise; sometimes the bottom rows are right.
  Happens with the `-O1` exe too (not the optimiser), and is unrelated to the 120 fps load guard (that only acts at area
  changes and never touches images).
- Rarely, a model's clothes texture garbles for a moment (seen at 120 fps in a cutscene, and in town). No repro.

## What is known

- The saved pictures are fine: `bfsgame00.tmb` / `bfsgame00a.tmb` (172800 bytes, raw 320x180 RGB, no header) decode
  cleanly. The garbage is in what the screen draws, not in the save.
- The game's GPU pools are all MapPhysicalMemory pages in the alias window (`0x21..`, `0x22..`), flags `0x24` (CPU cached,
  GPU cached): textures there are not "coherent", so the runtime learns of CPU writes only from
  `nvnMemoryPoolFlushMappedRange` / `nvnBufferFlushMappedRange` (`textures_cpu_wrote`). The heap-only texture write-watch
  (`tex_ww`, `0x7800000000`+) never covers them.
- Upload paths read the game's memory directly (`gpu_untile` via `resolve_buffer` imports the pool, not the mirror copy;
  the CPU path reads `t->mem`); the background prep job checks a hash before and after. No race found by reading.
- Picture pattern (garbage on top, right rows at the bottom) fits an upload taken while the game was still writing the
  picture, with the rest of the writes never reported: the image keeps the half-written state.

## Diagnostic (this branch)

`[nvn] trace_tex_size = 320x180,240x180,256x144` traces textures of those sizes (`nvn.tev` lines: init, CPU writes,
upload path `upload_untile` / `upload_job` / `upload_cpu`, hash of the storage each upload starts from) and at every use
re-hashes the storage: a Warning "its memory changed since the upload with no write reported" means a missed write.
`[nvn] trace_tex_heal = 1` uploads such a texture again (tests whether that fixes the picture).

## Next

1. User: play with the trace on, open the save/load screen a few times (after loads, after autosaves) until a picture garbles;
   note the time. Then read the `nvn.tev` lines for that texture.
2. If the warning fires: find which write path the game uses for the picture (no flush? a flush of another range? a
   `nvnTextureWriteTexels`?) and report it properly; then `trace_tex_heal` as a stopgap check.
3. If it does not fire (memory was already garbage at upload and never changed): the game drew before writing, or the upload
   read the wrong place (layout / offset); compare the storage with the `.tmb`.

## Result (2026-12-14, investigator)

Save pictures: cause found, see issue 0011 "Root cause": the pictures' draw-once gate (vertex-stage storage write,
`vs 1c5c6103b8077dba`) stays in the pool copy under `mirror_capture` + `mirror_gfx_storage_writeback = 0`. The CPU-write
theory above (missed flush) is ruled out: the `.tmb` bytes are in memory before the first draw. Clothes flash: not covered.
