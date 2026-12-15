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

// Issues 0057 / 0064 (rules 6-8 in fx_arena.cpp). True when the grass cell pool can be extended: [xc1de] grass_pool, [xc1de]
// grass_dense_max above kDenseConsolePool, the code check passed, the frame instance stream was enlarged at install and the entry hooks on X's constructor and teardown are registered (they
// run only with the sites 71006d8920 / 71006d9470 in the exe). Call after install().
bool dense_extended();
// Rule 8: dense_extended(), the count guard armed (xc1de_grass_draw::armed()), X's constructor hook has run, every X alive holds a
// block set, the instance stream drawn is ours (its room and storage) and no grass list came near the u16 count (list_count_high). The
// dense ring passes 1.5x only while this holds (features/gfx_ns2.cpp); dense_epoch() changes with every change of the answer, so the
// loaded rings are re-capped live. False with an exe without the sites. Any thread.
bool dense_ring_ok();
uint64_t dense_epoch();

// The most the game's own cell pool and instance stream hold (issues 0037, 0057); gfx_ns2.cpp's kGrassDenseConsolePool. At or below
// it ([xc1de] grass_dense_max) install() leaves the pool and the stream as the game has them.
constexpr float kDenseConsolePool = 1.5f;
// Issue 0064 review 2.3: the dense draw (main+0x6aa520) counts a list's instances in a u16. features/grass_draw.cpp sees each list
// and calls list_count_high() once one holds this many (any thread): the dense ring falls back to kDenseConsolePool for the session,
// and a call at or over it is not drawn (rules::count_draws).
constexpr uint32_t kListCountGuard = 60000;
void list_count_high(uint32_t n);

// For the grass probe (any thread, checked loads only): the frame instance stream W of the latest frame begin (0: none; u32 [W+4] is
// a frame's room, u32 [W+8] the bytes written this frame); whether [addr, addr + len) lies in one of our pool blocks; and the cell
// pool's size for X in bytes (the game's 0x380000 plus the blocks of the set X holds).
uint64_t last_stream();
bool pool_block_has(uint64_t addr, uint64_t len);
uint64_t pool_bytes(uint64_t x);

}  // namespace xc1de_fx_arena
