---
id: 0011
title: Save-slot pictures and textures sometimes garble
type: bug
status: in-progress
severity: S2
area: gfx
found_in: dev@2b8dbda
branch: feature/save-pictures
plan: docs/plans/xc1de-tex-garble.md
reports: []
soak: 3 sessions
---

## Summary
Save-slot pictures on the save/load screen sometimes show random colours and noise (sometimes only the top part; the
bottom rows are right). Rarely, a model's clothes texture garbles for a moment (seen at 120 fps in a cutscene and in
town). The diagnostic trace is merged into dev; the cause is unknown. Details: the plan.

## Repro
1. Load and save a few times (after loads, after autosaves), open the save/load screen: now and then a picture garbles.
No reliable repro yet; per the user (2026-12-14, Evidence) the pictures load wrong each time, so opening the save/load
screen from a fixture with several saves may be enough.

## Expected / Actual
- Expected: the pictures as saved (the `.tmb` files decode cleanly: 320x180 RGB).
- Actual: noise in what the screen draws.

## Evidence
Plan "What is known": the game's GPU pools are MapPhysicalMemory alias pages, CPU cached; the runtime learns of CPU
writes only from flush calls. The picture pattern fits an upload taken while the game was still writing.

User observation (2026-12-14, dev@55194a0) [reported, not measured]: the pictures seem to load wrong every time, not now and
then; saving sometimes fixes them, and then **all** slots' pictures are right, not only the slot just saved (user, same day).
[guess] The CPU copies of every picture are right; what goes wrong is when the GPU copies are taken. Something on the save
path (a flush or invalidate covering the whole picture memory, a re-creation of all slot textures, or the screen reloading
every `.tmb` through another path) makes the runtime upload them all again, while the path that fills them when the screen
first opens writes memory the runtime is never told about (or tells it before the writes finish). Check with the trace: the
init / CPU-write / flush / upload lines of every slot texture, on opening the screen vs right after a save.

## Root cause
Unknown. Leading guess: a CPU write the runtime is never told about (no flush, or a flush of another range).

## Fix

## Regression check
To decide with the cause: a unit test of the write-tracking path, and/or a testtools scenario opening the load screen
N times with a pixel check of the slot pictures.

## Diagnostics added
- `[nvn] trace_tex_size = 320x180,240x180,256x144`: `nvn.tev` lines per texture of those sizes (init, CPU writes,
  upload path, hash), and a Warning "its memory changed since the upload with no write reported" at use (debug key).
- `[nvn] trace_tex_heal = 1`: re-upload such a texture (stopgap test; debug key).

## Verify steps
1. With debug mode and the trace on, open the save/load screen after loads and autosaves until a picture garbles; note
   the time (or press Report once 0006 exists).

## History
- 2026-12-09: plan opened on feature/xc1de-tex-garble; diagnostic merged into dev (WIP)
- 2026-12-11 10:50: converted to an issue (triaged); next action: needs-info (a garbled picture with the trace on)
- 2026-12-14 (main session): the user reports the pictures load wrong each time and a save sometimes fixes them (Evidence).
  Next action: xc1de-investigator tries the repro in a sandbox (agent-run, a fixture with several saves, debug mode,
  `nvn.trace_tex_size`), comparing the open-screen path with the after-save path; the user's capture is no longer needed first.
- 2026-12-14 10:29: status triaged -> in-progress; branch feature/xc1de-tex-garble -> feature/save-pictures
