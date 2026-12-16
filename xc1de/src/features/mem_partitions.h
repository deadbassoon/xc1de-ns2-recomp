// SPDX-License-Identifier: GPL-3.0-or-later
// Heap probe (debug key [memory] heap_probe, issue 0066): high-water marks of the game's heap manager (features/mem_partitions.cpp).
#pragma once

#include <cstdint>

namespace xc1de_mem {

// Reads [memory] heap_probe (seconds between samples, 0 = off; debug key). Cheap when off.
void install(uint64_t main_base);

// Call on the game thread at a frame begin (features/fx_arena.cpp's draw wrap). Samples every heap_probe seconds; does nothing when off.
void frame();

}  // namespace xc1de_mem
