# XC1 DE NS2 recomp: working agreements

Static recompilation of **Xenoblade Chronicles: Definitive Edition, Switch 2 build 2.0.0** (`xc1de/`), running on a heavily modified fork of the fefw-recomp runtime (`third_party/fefw-recomp/runtime`, "RT").
Read this first, then the doc for the task at hand. Keep this file short; details live in `docs/`.

## Workflow: one issue, one brief, one branch, one agent, one review, one verification

1. Every bug, feature or chore is an issue file: `docs/issues/NNNN-<slug>.md` (`tools/dev/issue.ps1`, `/issue`).
   Lifecycle, severity and the **definition of done**: [docs/ISSUES.md](docs/ISSUES.md). Bigger work also gets
   `docs/plans/<topic>.md` ([template](docs/plans/_TEMPLATE.md)), linked from the issue.
2. Work happens on `feature/<topic>` in its own worktree: `powershell -File tools\dev\new-worktree.ps1 <topic>`.
   Parallel sessions never share a checkout.
3. Agents (`.claude/agents/`): `xc1de-feature` implements, `xc1de-investigator` diagnoses read-only, `xc1de-triage`
   sorts new issues. The issue file is an agent's whole brief; it keeps the issue's sections current as it works.
4. Review (`/code-review`) in the main session, merge into `dev` with `--no-ff`, the user installs and verifies.

## Git

- `main` mirrors upstream `origin/main` (`git pull --ff-only`); never commit there. `dev` integrates; playable builds
  come from dev or branches that contain it (main lacks the 120 fps load guard).
- Code reaches dev only through `git merge --no-ff feature/<topic>` after review. Issue bookkeeping (new issues,
  triage, status after install/verify) may be committed on dev directly. A conflict in the generated
  `docs/issues/README.md`: take either side and rerun `tools\dev\issue.ps1 index`.
- Commit with plain `git commit`: the author is the project account set in this repo's local git config (never
  `--global`, never a `-c user.*` override). Remotes: `origin` is upstream (pull only, **never push**); `mine` is the
  project's own GitHub repo. Push to `mine` only when the user asks; agents never push.
- Remove a worktree with `git worktree remove` only after checking `git status` in it. Never put a junction or
  symlink inside a worktree: `git worktree remove` deletes the target's contents (tested).

## Commands (`tools/dev/`, Windows PowerShell 5.1: `powershell -File tools\dev\<script>.ps1 ...`)

| Script | What |
|---|---|
| `new-worktree.ps1 <topic> [-From dev] [-Existing]` | branch + worktree + ASTC sources + plan stub |
| `build-dll.ps1` | `xc1de_rt.dll` into `<root>\build\rt` (~10 min cold, seconds warm). No re-lift needed for `xc1de/src` or RT changes |
| `agent-run.ps1 -Seconds 60 [-Set sec.key=v,...] [-Shots 600,1200] [-Script x.tt] [-Save fixture] [-DebugMode]` | timed sandboxed run of this branch's DLL; prints PASS/FAIL + summary. No window unless `-Window` (frame rates, HDR, frame generation): it opens on a temporary virtual display, so batch those runs |
| `sandbox-prune.ps1 [-WhatIf]` | bounds `work\sandbox` (old runs, unused sandboxes, low space); agent-run runs it before each run |
| `install.ps1` | **user's step** (or Claude's when asked): DLL into `F:\Games\XB`, manifest check, `INSTALLED.txt`, verify queue |
| `issue.ps1 new/list/show/set/index/queue/ingest` | the issue tracker |
| `tools/ci/check.ps1` | conventions check: run before every merge into dev |

Python is `py -3`: `python` here is the Microsoft Store stub, which prints a line and changes nothing (an edit script
run through it silently does not apply; issues 0036, 0045). Check that an edit landed (`git diff --stat`) before building.

Launcher: `cd launcher; $env:RUSTUP_TOOLCHAIN='1.100.1'; npm ci; npm run tauri build -- --no-bundle` (the default
1.69 toolchain cannot read the lockfile). Replace `F:\Games\XB\xc1de-launcher.exe` only while the launcher is closed.
Runtime unit tests: `third_party/fefw-recomp/runtime/README.md`.

## Invariants ([docs/INVARIANTS.md](docs/INVARIANTS.md))

- **The game**: agents start it only through `agent-run.ps1` (sandbox, timed, one at a time) and never stop or start
  the user's game. Nothing but the user and `install.ps1` writes into `F:\Games\XB` outside `work\`.
- The shader cache (`F:\Games\XB\shader_cache\spirv`) is append-only.
- No game data, lifted code, shader cache, keys, screenshots or footage are committed.
- The install keeps no backup copies (`backup-pre-*`, `*.bak`): git is the backup. Never touch `save_backups\`.

## Diagnostics ([docs/DIAGNOSTICS.md](docs/DIAGNOSTICS.md))

- Every switch is a `[section] key` read through `nxrt::config_get_*` (also reachable as `NXRT_<SECTION>_<KEY>`, and
  listed in the log's config dump). No new raw `getenv`.
- Investigation-only keys go into `kDebugKeys` (`RT/src/diag/config.cpp`): off unless `[debug] enabled = 1`.
- Log through `NXLOG_E/W/I/D(channel, ...)`, never `fprintf(stderr)`.
- One tool per job (frame trace, screenshot, scripted input, perf): see the doc before adding another.
- A probe added for an issue is listed in its "Diagnostics added" and removed or promoted before it is resolved.

## Reverse engineering ([docs/re](docs/re/README.md))

What we have worked out about the game's code (addresses, struct layouts, behaviour) is recorded per subsystem in `docs/re/` and, as names for
dumps and profiles, in `xc1de/re/symbols.tsv` (merged into the names sidecar by `tools/build/guest-symbols.ps1`). Look there before the lift;
add to it in the same branch as the work that confirms a fact (docs/ISSUES.md, definition of done 8). No game bytes.

## Token economy ([issue 0019](docs/issues/0019-token-efficient-context-sharing-for-agents.md); `py -3 tools\dev\agent-cost.py`)

Cost is ~97% context re-read per turn, so it scales with turns x context size, not with files read.
- Fewer turns: chain commands in one call, cap output (`| tail -n 40`, `rg -m`), run long jobs in the background and
  wait once; never poll.
- Keep context small: no whole-file reads of big files (use `rg -n` + `Read` with offset/limit), no raw logs
  (`summary.json`, filtered lines); read the brief's pointers before searching.
- Briefs name file:line and what is out of bounds; the issue file is the hand-off, not the conversation.
- Long work splits at ~100 turns: fresh agent from the issue file; do not stretch one agent past it.
- Exploration is a cheap side job (Explore agents: 0.3-1.2M eq each); the expensive part is the implementing agent.

## Testing ([docs/TESTING.md](docs/TESTING.md))

Tiers 0-2 (build + `check.ps1`, unit tests, `agent-run.ps1` smoke) before any branch is reviewed; a fix also brings
the regression check that failed before it. Reference footage of the Switch 2 is a review aid, never a pass/fail.

## Layout

- `xc1de/src/`: game-specific hooks and fixes: `boot.cpp` (loader, module table, `xc1de_rt_main`) and one module per feature
  in `features/` (input, debug_keys, framerate, ui_lerp, gfx_ns2, shader_prepare). New code goes into a feature, not `boot.cpp`.
- `third_party/fefw-recomp/runtime/`: the runtime (our fork; changes logged in `MODIFICATIONS.md`).
- `launcher/` (Tauri), `tools/` (setup, build, shader, run, dev, ci), `config/keys.tsv` (setting registry), `docs/`.
- `work/` is ignored scratch; the install's `F:\Games\XB\work\` holds logs, reports, sandboxes, fixtures and captures.
