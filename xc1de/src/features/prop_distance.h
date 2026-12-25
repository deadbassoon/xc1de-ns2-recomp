// SPDX-License-Identifier: GPL-3.0-or-later
// [xc1de] grass_distance for the few map props that look like grass (features/prop_distance.cpp; issue 0137).
#pragma once

#include <cstdint>

namespace xc1de_prop_distance {

// Checks the game code the module relies on. False (another build): nothing is ever recorded or written.
bool install(uint64_t main_base);

// The chunk hook (gfx_ns2.cpp section 3) asks this before a chunk is decompressed: is it one of a listed prop's (name + size)?
bool listed(const char *name, uint64_t size);
// ... and calls this once a listed chunk is decompressed at dest, before the game reads it: writes the distances for factor f (1 .. 4).
void loaded(const char *name, uint64_t dest, uint64_t size, float f);
// Another chunk is about to be decompressed over [dest, dest + size).
void forget(uint64_t dest, uint64_t size);

// The map object m is torn down (before and after the game's part of it): its chunks are gone.
void drop(uint64_t m);

// The map object m's update, before the game's (nothing of m can be unloaded there: gfx_ns2.cpp section 3): brings m's chunks to factor f.
void apply(uint64_t m, float f);

}  // namespace xc1de_prop_distance
