// SPDX-License-Identifier: GPL-3.0-or-later
// The effect renderer's per-frame render-list arena (features/fx_arena.cpp).
#pragma once

#include <cstdint>

namespace xc1de_fx_arena {

// [xc1de] fx_arena_kb (enlarged arena, default on). Checks main's code first; another build of main leaves the game's arena alone.
void install(uint64_t main_base);

// True once install() hooked the effect renderer ([xc1de] fx_arena_kb > 0 and the code check passed): enlarged arenas can be made. Call
// after install(). features/gfx_ns2.cpp clamps grass_distance to 1 without it (the game's own arena overflows, issue 0026).
bool armed();

// True while grass above the console's may be loaded (rule 5 in fx_arena.cpp): armed, the whole block pool reserved at install, a block
// ready for the next X, and no X drawing on the game's 128 KiB arena. Any thread; it changes at the effect renderer's frame begins.
// features/gfx_ns2.cpp raises grass (as an area loads, or live) only while it holds, and checks again when it changes.
bool enlarged();

// True when enlarged() can ever hold: armed and the whole block pool reserved at install (rule 5's fixed parts). Call after install().
// features/gfx_ns2.cpp converts a map's dense grass group only then (issue 0037: else the console's grass is what was promised).
bool can_enlarge();

// The arena size each X gets ([xc1de] fx_arena_kb in bytes) once armed, else 0. features/gfx_ns2.cpp caps the grass factor by it
// (issue 0039: f^2 x 128 KiB).
uint64_t size();

// The render object X of the latest frame begin (0 before the first). It also holds the grass grid's cell pool ([X+0x120]):
// features/gfx_ns2.cpp's grass probe reads it. Any thread; X may be deleted soon after, so read it only through checked loads.
uint64_t last_x();

}  // namespace xc1de_fx_arena
