# Diagnostics: switches, logging, probes

The rules every diagnostic follows, so a new one does not become another way of doing the same thing. `tools/ci/check.ps1`
enforces the mechanical parts. Status: the code does not follow all of this yet; issues 0001-0004 bring it in line,
and until then `check.ps1` carries an allowlist of what is left (it may only shrink).

## 1. One switch mechanism: config keys

- Every switch is a `[section] key` read with `nxrt::config_get_bool/int/double/str` (`RT/include/nxrt/config.h`).
  That one call gives: the `nxrt.ini` entry, the environment override `NXRT_<SECTION>_<KEY>` (env > ini > default),
  and a line in the log's effective-config dump (`config: [sec] key = v (env|ini|default)`), so every log says which
  switches its run had.
- **No raw `getenv`** for a switch, in `xc1de/src` or the runtime. Raw reads never show in the config dump, which is
  how a run ends up with a switch nobody can see.
- Every key is in `config/keys.tsv`, generated from the code by `tools/ci/config_table.py`. A new key gets its
  description in `config/key-docs.tsv`, then `py -3 tools/ci/config_table.py`; `check.ps1` fails on a key without one.
- A key read once at start is fine for settings. A debugging key that should work live reads through `DebugFlag`
  (issue 0005): it follows `config_set` from the dev panel without a restart.

## 2. Debug mode: investigation-only keys

- `[debug] enabled = 1` (launcher: Settings > Debug mode) turns debug mode on. Off, every key in `kDebugKeys`
  (`RT/src/diag/config.cpp`) reads as its default no matter what the ini or environment says, so a forgotten probe
  costs nothing in normal play.
- A key belongs in `kDebugKeys` if it only observes or experiments: traces, dumps, probes, A/B toggles, profilers.
  It does **not** if it changes what the player gets (frame rate, upscaler, `ui_lerp`, workarounds).
- Debug hotkeys (F9 trace, F10 UI interpolation, ...) are active only in debug mode.

## 3. One log path

- `NXLOG_E/W/I/D/T(channel, fmt, ...)` (`RT/include/nxrt/log.h`) to `nxrt.log`; Warnings and Errors also reach stderr.
- No `fprintf(stderr)` / `printf`: those never reach the log (the ones left in `xc1de/src` are counted in `tools/ci/allow-stderr.txt`, issue 0004).
- Channels are dotted subsystem names: `xc1de.fps`, `xc1de.ui`, `xc1de.gfx`, `xc1de.input`, `nvn.tex`, `media`, ...
  A new feature gets its own channel instead of a new verbosity switch.
- Levels: E = wrong and the user will see it; W = unexpected, handled; I = state changes worth having in every log
  (rate-limit anything periodic); D/T = detail, off at the default level.
- Periodic lines (once a second or more) only behind a debug key, except the hitch summary.

## 4. One tool per job

| Job | The tool | Deprecated (removed by issues 0001-0004) |
|---|---|---|
| Trace a frame (every draw, targets) | F9 in debug mode; `[nvn] trace_frame` / `trace_sec` for a timed one | `NXRT_TRACE_SPAN` raw env (now `[nvn] trace_span`), Ctrl+F11 |
| Screenshot | F12 (`shots_manual\`); `[nvn] shot_frames` + `shot_dir` for chosen frames; `@shot` in scripts | `NXRT_SHOT_BURST`/`RAW` raw env (become `[shot] burst/raw`), `[gfx] screenshot*` (standalone shell only) |
| Scripted input | testtools: `[test] script` (`RT/include/nxrt/tt_script.h`), `[test] record` / `replay` | `XC1DE_PRESS`, `XC1DE_ROUTE*` (wall-clock, not frame-locked) |
| Frame time / perf | F10 HUD; `hitch:` summary lines (on by default); `[prof] sample_hz` sampler; `[prof] trace` | overlap of `[gfx] log_fps`, `[nvn] replay_stats`, `frame_csv`, `[time] csv`, `[latency] log_timings` (issue 0010 decides) |
| Input debugging | `[input] debug` (debug key; the runtime's checks since issue 0002, xc1de's in issue 0004) | `XC1DE_PAD_DEBUG`, `XC1DE_MOUSE_DEBUG` (`[nvn] pad_dbg`, `[nvn] hid_dbg` are gone) |
| Film / media | `[media] movie_trace`, `movie_log`; debug keys `[media] film_trace`, `film_dump`; picture order on the GPU: debug key `[nvn] film_slot_trace` + `tools/dev/film_slots.py` | (`NXRT_FILM_TRACE/DUMP` became those keys; `NXRT_FILM_HASH` did nothing and is gone) |
| GPU/CPU ordering of pool writes (`[nvn] mirror_capture`) | debug key `[nvn] trace_gfx_wb`: the graphics storage writes (shader, size, written back or not) once each, and every CPU-side change of a written-back gate (16-64 B) with the serials (`IN FLIGHT`: the last GPU write was not complete); the rules: `RT/src/gfx/nvn/nvn_capture_order.h` (issue 0011) | |
| Game memory: how full the game's heaps run | debug key `[memory] heap_probe` = seconds between samples (issue 0066; sampled at the effect renderer's frame begin, so needs `[xc1de] fx_arena_kb` > 0). Channel `xc1de.mem`: the whole heap table at the first sample, `peak grew:` lines (>= 1 MiB), and a summary every 60 s, fullest first. Line: `heap N type T parent P size S count C used U peak K (pct%)`. **Type 1** = hard partition (dlmalloc over a fixed block): `used` = size - top free space, `peak` its maximum; a full heap returns NULL silently, so peak/size near 100% is the warning. A parent (G0 = heap 12, R_b = heap 3) reads full because its children are carved from it: read the children. **Type 3** = soft budget over the SDK malloc: size is a label, peak may exceed it; size 0 = no budget. The summary header gives the SDK malloc's live bytes (main+0xbfb248) and the MiB it mapped at boot (main+0xc1b6c0, in bytes: ~10.7 GiB on S2; a type-3 value above it is a torn read and is not trusted). A heap that cannot be read for one sample keeps its peak; only a cleared table bit forgets it. Pair with `[diag] soak_csv` for the host `mem.physical_bytes`. Reading of a real run: issue 0066 Evidence | (none) |
| Live A/B of a setting | dev panel A/B pin (issue 0005); `[dlss] hot_file` for the upscaler | one-off F-key toggles per feature |
| Vulkan stream equality (mt-replay, issue 0076) | debug key `[nvn] rec_hash` = N: `nvn.rechash` lines (sub, frame, calls, `full` / `shape` / `pro` hashes) every N-th submission and at each script `@hash`; `vk calls/frame` every 10 s. `full` = every argument, handles by first-seen index; `shape` also drops buffer offsets. Compare two runs at the same marks; `RT/src/gfx/nvn/nvn_rec_hash.{h,cpp}` | |
| Recorder equality (mt-replay A1/A2, issues 0078, 0081) | debug keys `[nvn] replay_backend = loopback` (or `thread`: the back-end thread) + `[nvn] rec_hash` = N: every 10 s `nvn.rechash: loopback: S submissions compared, M mismatches, U unsynced direct calls`; a mismatch (records hashed at Rec's API vs as played) or an unsynced call (a direct `vkCmd*` while Rec held records: a site that bypassed `Frame::cmd()`) is logged with its submission / function. Want 0 / 0; `RT/src/gfx/nvn/nvn_rec.{h,cpp}`. With `thread` and `[nvn] replay_stats`, `nvn.rstats: backend thread:` gives syncs/frame, the front's wait ms, the back end's busy ms and the submissions ended on the back end per frame (issue 0083; debug key `[nvn] rec_async_end = false` keeps A2's synced end for an A/B; with `rec_hash` on every submission ends synced, so the compare sees whole streams) | |
| Frame strip: one-frame glitches (vertex explosions, black flicker) over a whole scene (issue 0091) | debug keys `[shot] strip` = N (every Nth presented frame, 1/8 size, read back at the slot's next reuse: no GPU wait) + `[shot] strip_dir`; `agent-run.ps1 -Strip N` runs `tools/dev/strip_scan.py` (frames that differ from both neighbours while those agree) and puts the verdict in `summary.json`; its `--singles` mode (always on in agent-run) counts isolated one-frame flags down to 400 px, the small explosions of issue 0073, as `strip_singles` with triplets in `strip\singles` (false singles from dust or particles: look at each); its `--peaks` mode (always on in agent-run) counts bursts too (a frame >= 300 px and >= 2x both neighbours' counts) as `strip_peaks`, per-frame counts in `strip\peaks\counts.csv`, triplets beside it (dust, particles and a 60 fps walk cycle peak too: look at each); `strip_scan_exit` is 1 only when frames reach the min-px flag threshold; singles and peaks never fail the scan, they are counted and looked at (`--single-gap` and `--peak-gap` both count strip entries); `@shot` stays for full-size evidence | |
| Does a setting change the picture or the GPU's work? (issue 0115) | a live session: `agent-run.ps1 -Headless -Script tests\tt\live_slot.tt` with `[test] live` = a command file (and `[diag] watchdog_seconds = 0`), lines sent with `tools/test/live.py` (`@config`, `@shot`, `@shot nvntrace_<name>` for a traced frame, `@peek` / `@poke`); `tools/test/compare.py` compares pictures against the scene's own noise, `tools/test/trace_diff.py` the passes of two traced frames | two screenshots side by side by eye |
| Evidence for an issue | dev panel Report (issue 0006): `F:\Games\XB\work\reports\<stamp>\` | ad-hoc screenshots + log searches |

Before adding a diagnostic, check this table. If the job is here, extend its tool; if it is not, add a row.

## 5. Probes are temporary

A probe (a hook, scan, counter or log added to answer one question) is:
- a debug key in `kDebugKeys`, off by default;
- in the feature's own module (`xc1de/src/features/<feature>.cpp`), not appended to `boot.cpp`;
- listed in its issue's "Diagnostics added" with what it answers;
- removed when the question is answered, or promoted (documented in `keys.tsv` and here) when it stays useful.
  An issue is not resolved while its probes are unaccounted for.

## 6. Where evidence lands

| What | Where |
|---|---|
| Session logs | `F:\Games\XB\work\logs\play-<unix time>.log` (+ `.err.txt`: stderr) |
| Crash / freeze / fatal / device-lost | `F:\Games\XB\xc1de_boot_crash.txt` / `_freeze.txt` / `_fatal.txt` / `_devicelost.txt` (thread dump on demand: create `dump_threads` beside the exe) |
| Screenshots | `shots_manual\` (F12), `[nvn] shot_dir` |
| Frame traces | `trace_t*.png`, `snap_*.png`, `texdump_f11\` |
| Profiles | `work\prof\*.folded` |
| Clips | `tools/dev/uicap/capture.cmd <name> [s]` -> `work\caps\<name>.mkv` (`uicap.py cadence|slowmo`) |
| Reports | `work\reports\<stamp>\` (issue 0006) |
| Agent runs | `work\sandbox\<topic>\runs\<stamp>\` (`summary.json`, `nxrt.log`) |
