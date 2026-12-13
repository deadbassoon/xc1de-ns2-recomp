---
id: 0004
title: xc1de switches and logging through config and NXLOG
type: chore
status: triaged
severity: S3
area: tooling
found_in: dev@8a37830
branch:
plan:
reports: []
soak:
---

## Summary
Wave 3, **after 0003** (works in the split modules). The live `XC1DE_*` / raw `NXRT_*` env switches in `xc1de/src`
become config keys (or fold into the one tool for their job), `XC1DE_301_*` become plain keys with honest names, and
every `fprintf(stderr)`/`printf` becomes `NXLOG_*` with a channel. At the end, `tools/ci/check.ps1`'s allowlist for
`xc1de/src` is empty. Rules: [docs/DIAGNOSTICS.md](../DIAGNOSTICS.md).

## Repro
`grep -n "getenv\|fprintf(stderr\|printf(" xc1de/src -r`.

## Expected / Actual
- Expected: no raw env reads or stderr prints in `xc1de/src`.
- Actual (survey 2026-12-11): ~20 live raw env switches, ~60 stderr prints.

## Evidence
| Today | Becomes |
|---|---|
| `XC1DE_NO_SDL_PUMP`, `XC1DE_NO_INPUT`, `XC1DE_NO_TOUCH` | `[input] sdl_pump`, `enabled`, `touch` |
| `XC1DE_MOUSE_DEBUG`, `XC1DE_PAD_DEBUG`, `XC1DE_PAD_ALL`, `XC1DE_PAD_SWAP` | `[input] debug` (one debug key, shared with 0002's pad/hid change); `PAD_ALL`/`PAD_SWAP` experiments deleted unless still needed |
| `NXRT_SHOT_BURST`, `NXRT_SHOT_RAW` | `[shot] burst`, `[shot] raw` |
| `NXRT_TRACE_SPAN` (also read in the runtime) | the `[nvn] trace_span` key from 0002 |
| `NXRT_NVN_TRACE_DUMP_TEX` raw override | the existing `[nvn] trace_dump_tex` key only |
| `XC1DE_FS_TRACE` | `[fs] trace` debug key (or the runtime's `[fs] trace_reads` if it covers it) |
| `XC1DE_PRESS`, `XC1DE_ROUTE_OUT`, `XC1DE_ROUTE`, `XC1DE_ROUTE_DELAY` | testtools (`[test] script` / `record` / `replay`): port what PRESS/ROUTE do that testtools cannot, then delete them (they are wall-clock, not frame-locked) |
| `XC1DE_301_BOOTPARAM`, `_VAMM`, `_OPUS`, `_AUDIO` | plain non-debug `[xc1de]` keys named for what they fix, default on; update `GAME_ENV` in `tools/setup/xc1de_setup.py`, `launch.env` handling, `play.ps1`, the launcher; rename `opus301.cpp`/`audio301.cpp` (TODO-XC1DE roadmap item) |
| `_putenv_s("NXRT_TITLE_SUPPORTED_LANGUAGES", ...)` unconditional overwrite; `config_set("system","language","AmericanEnglish")` | decide one source (GAME_ENV/launcher) and remove the override, or document why it must stay |
| `NXRT_XC1DE_FPS` fallback of 30 Hz in code vs 60 in GAME_ENV/ini | one default, documented |
| ~60 `fprintf(stderr)`: `die()`, route, model probe, shader-prepare progress, heap/rtld/bootparam hooks (one prints a literal `\n`) | `NXLOG_*` with channels (`xc1de.boot`, `xc1de.input`, ...); fatal paths still also reach stderr through NXLOG_E |
The launch-switch log line (`xc1de_boot.cpp` ~1670-1690) lists `NXRT_*` only; after this nothing else should matter.

## Root cause
Switches and prints added per investigation without a shared mechanism.

## Fix
As in the table; keep backward compatibility only where a shipped launcher or `launch.env` sets the old name (then read
the old name once, log a deprecation warning, and note it here).

## Regression check
- `tools/ci/check.ps1` passes with an empty `xc1de/src` allowlist.
- `agent-run.ps1 -Seconds 90 -Set xc1de.fps=120` PASS, `stderr.txt` of the run empty or only NXLOG_E/W lines.
- A testtools script replaces one PRESS use (e.g. title screen: press A, wait, `@shot`) and passes.

## Diagnostics added
None.

## Verify steps
1. Install (after a launcher rebuild if the 301 keys changed); play 10 minutes including the intro film (sound) and a
   save load; launcher settings still apply.

## History
- 2026-12-11 10:50: new (foundation plan, wave 3; after 0003); triaged
