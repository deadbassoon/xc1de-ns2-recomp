// SPDX-License-Identifier: GPL-3.0-or-later
// The dense grass group's per-frame draw (main+0x6aa520) in host code (features/grass_draw.cpp,
// issue 0060).
#pragma once

#include <cstdint>

namespace xc1de_grass_draw {

// [xc1de] native_grass_draw (default on) and the debug key [xc1de] grass_draw_ab. Checks main's code and the processor (FMA) first;
// needs `entryhook 71006aa520` in xc1de/sites/sites-main.txt (a re-lift of main): on an exe without the site the game's own code runs.
void install(uint64_t main_base);

// The host draw has run its first call and the game gets its results (issue 0056: the dense grass range past 2.5x needs it). Any thread.
bool active();

// [xc1de] grass_probe (debug): the largest 32-bit sum of a list's bucket counts seen by the entry hook since the last call (0 if none,
// or the hook is not armed). The game's own count of the list is a u16 (issue 0056).
uint32_t take_max_list_sum();

}  // namespace xc1de_grass_draw
