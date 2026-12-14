---
id: 0042
title: Merge upstream 0dd8e91 (Xbox/PlayStation button icons) into dev
type: chore
status: fix-ready
severity: S3
area: input
found_in: dev@ec43153
branch: feature/upstream-icons
plan:
reports: []
soak:
---

<!--
type:     bug | feature | chore
status:   new | triaged | in-progress | fix-ready | verifying | resolved | wontfix | duplicate | cant-repro | reopened
severity: S1 crash, softlock or save risk | S2 wrong in normal play | S3 minor | S4 polish
area:     gfx | fps | ui | input | audio | media | load | launcher | setup | tooling | runtime
found_in: the commit in F:\Games\XB\INSTALLED.txt when it was seen
reports:  F:\Games\XB\work\reports\<stamp> folders (evidence stays there, never committed: it is game content)
soak:     intermittent issues only: how long without a recurrence before it can be resolved ("3 sessions", "2 h")
The lifecycle and the definition of done: docs/ISSUES.md.
-->

## Summary
Upstream origin/main 0dd8e91 "Draw the Xbox and PlayStation button icons and follow the confirm button" is not in dev.
It touches xc1de/src/xc1de_boot.cpp, xc1de_noop_features.cpp, xc1de_prompts.cpp, a new xc1de_prompts_live.h (681 lines),
xc1de/release/CMakeLists.txt and the runtime's tex_patch (nvn_tex_patch.cpp, include/nxrt/tex_patch.h, MODIFICATIONS.md).
dev split xc1de_boot.cpp into boot.cpp + features/* and removed the XC2-era code (issue 0028, upstream issue #14), so a plain
merge conflicts. The user verified upstream's glyph swap in the PR #16 test build (2026-12-13).

## Repro
1.

## Expected / Actual
- Expected:
- Actual:

## Evidence

## Root cause
<!-- what is actually wrong, with file:line. "Seems fixed" is not a root cause; a workaround says so and links its follow-up issue. -->
Upstream 0dd8e91 (button icons, `confirm` following) was not in dev; dev had split xc1de_boot.cpp (issue 0028) so it could not merge as is.

## Fix
Real merge of origin/main. Upstream prompt code lives in the new module `xc1de/src/features/prompts.{h,cpp}` + `prompts_live.h` (watcher thread started by `xc1de::prompts::install()` in boot.cpp after `play::start`, window mode only; dev has no HUD callback to tick from). `features/input.cpp` takes upstream's `swap_confirm_active()` mapping. CMake lists prompts.cpp; MODIFICATIONS.md rows merged (tex_patch as is).
Next: fix (xc1de-feature). Merge origin/main into feature/upstream-icons (from dev) with a real merge commit (history stays
mergeable with upstream). Resolve: upstream's prompt code goes where dev keeps the equivalent (find dev's prompt/glyph code first;
a new features/prompts.cpp module if there is none, registered like the other modules in boot.cpp); keep dev's structure, take
upstream's behaviour. Runtime tex_patch changes merge as they are (check MODIFICATIONS.md). Proof: build-dll, check.ps1,
unit-tests.ps1 -NoBuild is not needed unless runtime tests are touched; one agent-run smoke with -UserIni and a short
tt or log check that the icon patch arms (log lines from upstream's code). Verify step for the user: Xbox/PlayStation icons in
menus and prompts, confirm button follows [prompts] confirm.

## Upstream bugs found
Found in review of the port; all are in origin/main 0dd8e91 (not reported yet). Fixed here (commit after 13a408c):
1. `xc1de/src/xc1de_prompts_live.h:377` resolve_style passes the loop index to `gamepad_kind_of()`, which takes an SDL instance id: Auto always resolved to Xbox. Now `gamepad_list()` and `info[i].kind`.
2. `xc1de/src/xc1de_boot.cpp:800` swap_confirm_active() is decided once (first pad) and applied to every pad. Now per pad from its own kind (`prompts::swap_confirm_for`, features/input.cpp).
3. (port, not upstream) boot.cpp: the detached watcher was never stopped. Now joinable, `prompts::shutdown()` joins it before the runtime shuts down.
4. `xc1de/src/xc1de_prompts_live.h:673` (tracked list, only `fails >= 3` drops a copy): copies stay tracked after the game frees them. Now `nxrt::gfx::texture_exists()` is checked on each scan, before any write.
5. `third_party/fefw-recomp/runtime/src/gfx/nvn/nvn_tex_patch.cpp:525` texture_write_bc7_mip_blocks `break`s on a short buffer and returns true. Now ok = false (MODIFICATIONS.md).
Proof: build-dll ok, check.ps1 ok, smoke -UserIni PASS 0 errors (F:\Games\XB\work\sandbox\upstream-icons\runs\20261214-004705), icons still patched. tex_patch unit tests not run (test file untouched).

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->
No automated check: it needs the game window. Smoke `agent-run.ps1 -Seconds 60 -UserIni`: PASS, errors 0, run F:\Games\XB\work\sandbox\upstream-icons\runs\20261214-004112; nxrt.log shows `xc1de.prompts: active prompt style -> Xbox`, `tracked/patched icon_button.wilay (tex 2222/2256 ...) -> Xbox`. build-dll ok, check.ps1 ok. Before the merge those lines cannot appear.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->
None.

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
1. Xbox/PlayStation pad: menus and prompts show Xbox/PlayStation glyphs; F1 > Controller style Switch puts the Switch ones back.
2. Pad bottom button confirms by default; F1 "Confirm button" East gives the Switch layout.
1.

## History
- 2026-12-14 00:38: new
- 2026-12-14 00:38: status triaged -> in-progress; branch  -> feature/upstream-icons
- 2026-12-14 00:42: status in-progress -> fix-ready
