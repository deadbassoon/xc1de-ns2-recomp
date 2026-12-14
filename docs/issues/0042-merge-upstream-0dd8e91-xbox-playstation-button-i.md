---
id: 0042
title: Merge upstream 0dd8e91 (Xbox/PlayStation button icons) into dev
type: chore
status: verifying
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
Found in review of the port; 1, 2, 4, 5 are in origin/main 0dd8e91 (not reported yet). All fixed here:
1. `xc1de/src/xc1de_prompts_live.h:377` resolve_style passes the loop index to `gamepad_kind_of()`, which takes an SDL instance id: Auto always resolved to Xbox. Now Auto follows the pad in use (`prompts::note_pad_kind`, fed by features/input.cpp).
2. `xc1de/src/xc1de_boot.cpp:800` swap_confirm_active() looked at the first listed pad only. Now (review 3, `xc1de/src/features/pad_select.h`, pure, used by features/input.cpp): the face mapping is latched per pad (instance id) and per face button on its rising edge, from the kind of the pad pressed (`prompts::swap_confirm_for(pcfg, kind)`); the icons follow the last-active pad (a new button edge, or a stick/trigger incl. ZL/ZR crossing its threshold from the calibrated rest with hysteresis, so drift never counts), which becomes last-active in the poll of the press; it resets when that pad leaves the list or no pad remains, then the first listed non-synthetic/virtual pad, else Xbox, else none.
3. (port) the detached watcher was never stopped. Now `prompts::shutdown()` joins it; the thread object is a never-destroyed `*new std::thread` (runtime pattern, nvn_pipeline.cpp) so a missed shutdown cannot terminate in DLL detach.
4. `xc1de/src/xc1de_prompts_live.h:673`: freed copies stayed tracked. Now `nxrt::gfx::texture_exists()` on each scan.
5. `third_party/fefw-recomp/runtime/src/gfx/nvn/nvn_tex_patch.cpp:525` texture_write_bc7_mip_blocks `break`s on a short buffer and returned true; now it checks that `size` covers the whole mip chain before writing any level and returns false with nothing written (MODIFICATIONS.md). `texture_put_bc7_blocks` (:178) is left as it was.
Proof: build-dll ok, check.ps1 ok, smoke -UserIni PASS (see History).

## Regression check
<!-- the automated check that failed before the fix and passes after (unit test, tests/tt script, agent-run assertion,
golden compare), with both run results; or why it cannot be automated + its entry in docs/testing/manual-checklist.md -->
No-game unit test `xc1de/tests/pad_select_test.cpp` (target `xc1de_pad_select_test`, ctest `xc1de_pad_select`; EXCLUDE_FROM_ALL like fx_arena_rules): fallback skips synthetic pads, icons follow a press in the same poll, a held button / drifting stick / jitter below the re-arm level / a stick within the calibrated rest do not count, ZL/ZR crossings do, last-active resets when its pad leaves or no pad remains, face mapping per pad kind (Xbox and Switch pads side by side), latch kept while held across a setting change, latch per instance id. Passes on 0b84006 (`pad_select: ok`, ctest 1/1). Before: the logic was inline in input.cpp and not testable; 69ce218's code fails the per-pad mapping (one shared latch from the last-active kind), the reset (last_active_kind never cleared) and drift (any |axis| > 12000 every poll counted). Earlier smoke `agent-run.ps1 -Seconds 60 -UserIni`: PASS, errors 0, run F:\Games\XB\work\sandbox\upstream-icons\runs\20261214-004112; nxrt.log shows `xc1de.prompts: active prompt style -> Xbox`, `tracked/patched icon_button.wilay (tex 2222/2256 ...) -> Xbox`. build-dll ok, check.ps1 ok. Before the merge those lines cannot appear.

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
- 2026-12-14: review round 2 (51d81ae..): one pad answer for icons and mapping, put_bc7 revert, never-destroyed thread; smoke PASS runs\20261214-005333 (-UserIni, Auto -> PlayStation on the attached pad)
- 2026-12-14 (main session): third review (51d81ae..69ce218), four findings; next leg on Opus (third round with real bugs). Decisions:
  1. Face mapping is decided per press from the kind of the pad that made the edge (per-pad latch keyed by instance id, as 51d81ae had); icons follow the last-active pad. With one pad in use they always agree; the pad being pressed becomes last-active in the same poll, so icons follow within a frame. No one-tick lag on the mapping.
  2. Reset last_active (kind and id) when that pad leaves the list or no pads remain; fall back to the first non-synthetic pad.
  3. "Active" = a new button edge, or a stick/trigger crossing the threshold from below (relative to rest, so a drifting stick does not count); include ZL/ZR (axes 4/5).
  4. nvn_tex_patch.cpp texture_write_bc7_mip_blocks: check that `size` covers the whole mip chain before writing any level (return false with nothing written); no partial writes.
- 2026-12-14: review 3 leg (Opus) 0b84006: decisions 1-4 done (features/pad_select.h + xc1de_pad_select test pass, bc7 whole-chain check). build-dll ok, check.ps1 ok. Smoke NOT run yet: agent-run refused (another agent's sandbox game paused-shimmer running; this branch's agent-run.ps1 predates dev's -Wait). Next: agent-run.ps1 -Seconds 60 -UserIni, expect 'active prompt style -> PlayStation' with the attached pad.
- 2026-12-14 (main session): review of 69ce218..0b84006: a pad's first sample counted its always-set bits as a press (a re-listed synthetic pad could take the icons). Fixed: a first sample only arms buttons as well as axes; tests updated (a first poll arms) plus first_sample_bits_are_not_a_press; pad_select: ok.
- 2026-12-14 (main session): review of d8accb7: a pad first listed with a failed poll stored empty prev masks, so its next (first real) sample could still read as a press. Fixed with an armed flag set only after a polled sample; test extended; pad_select: ok.
- 2026-12-14 (main session): smoke F:/Games/XB/work/sandbox/upstream-icons/runs/20261214-011214 PASS (0 errors, PlayStation style and icon patch logged); pad_select: ok. Merged into dev.
- 2026-12-14 01:16: status fix-ready -> verifying
