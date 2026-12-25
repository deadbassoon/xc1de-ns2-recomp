// SPDX-License-Identifier: GPL-3.0-or-later
// The grass's per-frame cull in host code (features/grass_cull.cpp, issue 0108): the node-list cull grass::NodeListCull
// (main+0x6a6700) and the layer BVH cull grass::LayerCull (main+0x6a6ec0, with grass::BvhNodeCull 0x6a6f60 and
// grass::BvhLeafAppend 0x6a73c0 inside it).
#pragma once

#include <cstdint>

namespace xc1de_grass_cull {

// [xc1de] native_grass_cull (default off) and the debug key [xc1de] grass_cull_ab. Checks main's code first; needs
// `entryhook 71006a6700` and `entryhook 71006a6ec0` in xc1de/sites/sites-main.txt (a re-lift of main): on an exe without the sites
// the game's own code runs.
void install(uint64_t main_base);

// Both culls have run in host code and the game got their results (issue 0056: the dense grass range past 2.5x needs it). Any thread.
bool active();

}  // namespace xc1de_grass_cull
