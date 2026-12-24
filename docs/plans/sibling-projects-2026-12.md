# What similar projects do, and what we take from them (read 2026-12-23)

Background for [program-2026-12.md](program-2026-12.md). Read from their repositories and documents; **their numbers are theirs**, nothing here was measured in our game.
Downloaded copies were scratch and are gone; the revisions are named so that they can be found again.

| Project | What it is | Read at |
|---|---|---|
| Longshot (continuation of Hookshot) | Ocarina of Time remake, Switch 2, static recompilation; GPL-3.0 | `git.magicbean.dev/MagicBeanDev/Longshot`, b665b34 (2026-12-23) |
| HeyListen | fork in the same family; its triage of Longshot 3.1 says where each gain came from | documents `ls31`, `perfstat`, `pgo`, `native`, `hot` |
| mooki000/ls-workbench | test and measuring scripts around Longshot | its skill and compare documents |
| Duck912/xcde-ns2-recomp | another recompilation of **this game**, same version 2.0.0, with a renderer of its own | v0.1.4 (2026-11-29) |
| zortos293/Lichii | Switch 2 emulator, boots this game; GPL-3.0 | build-731 (2026-12-20) |
| Dolphin FifoCI | replays recorded graphics commands per change | https://dolphin-emu.org/blog/1X |

The GitHub repository `longshot-hookshot/Longshot-Ocarina-Recomp` is not the real Longshot. NX2navi's newer code is all rights reserved: ideas only.

## Testing

| They | We | Where |
|---|---|---|
| "Parity gates": play main, the branch, main again; the difference between the two main runs is the noise. The gate must fail on a build broken on purpose | adopt | 0007 |
| Runs without a window by default; a queue so that timing runs are alone on the machine | done (0116, 0127); one run at a time already | docs/TESTING.md |
| Speed: alternating A/B/A/B with a warm-up and the same settings; a verdict "within the spread"; no gain, no merge | adopt | 0067, 0113 |
| Never compare speeds of a windowed and a windowless run; repeat runs of one side within 5 % | adopt | docs/TESTING.md |
| A fix is two commits: a test that fails without the game, then the fix | adopt where possible | program page, rules |
| Recorded graphics commands replayed per change (Dolphin) | later, a spike | 0131 |
| Volunteers' machines as a test farm | not now; upstream measures on an RTX 2000 Ada laptop, which shows costs that this PC hides | 0067 |
| Pull request text: summary, tested, still to test, measurements with a verdict, risks | adopt | [upstream-pr-texts.md](upstream-pr-texts.md) |

## Settings

A switch exists only to compare two sides or to turn something off in an emergency. It ships with the right default, taken from measurements, and is removed once settled. No player
setting for something the team can measure and decide. Taken over for 0113, 0125 and 0126.

## Speed

- **Translator first:** Longshot's game code got faster mainly because guest registers became local variables, with better vector and float code: 0123, checked by 0122.
- **Stutter:** image frees on another thread, a memory floor, controllers read off the game thread: 0130.
- **Not worth it:** `-O3` and profile-guided builds gave no change outside the spread in HeyListen; our own measurement agrees for `-O3` (0079).
- **Native replacements:** each behind a switch with a check mode that must report no difference before it goes on by default; we already work this way (`native_blend_check`, `grass_*_ab`).

## Other renderers to compare with

- **Lichii** (0117) and **Duck912's port** both have faults of their own in this game (Lichii: BC7 textures, blocky temporal anti-aliasing; Duck912: exploding vertices after a teleport).
  Two of three that agree are a hint; a disagreement needs a person or console footage.
- Duck912's port has the same ancestor for translator and services as ours, so it says nothing about CPU accuracy. The original ARM code does (0122).
