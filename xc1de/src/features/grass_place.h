// SPDX-License-Identifier: GPL-3.0-or-later
// Grass placement in host code (features/grass_place.cpp, issue 0110): the ground test of one sample against one terrain triangle
// (main+0x6a11c0) and the per-sample loop of the kind-3 cell walk (main+0x6a3ba0), the bulk of a camera cut's grass rebuild.
#pragma once

#include <cstdint>

namespace xc1de_grass_place {

// [xc1de] native_grass_place (default on) and the debug key [xc1de] grass_place_ab. Checks main's code and the processor (FMA)
// first; needs `entryhook 71006a11c0` and `midhook 71006a3fcc / 71006a4394 / 71006a43a4` in xc1de/sites/sites-main.txt (a re-lift
// of main): on an exe without the sites the game's own code runs.
void install(uint64_t main_base);

}  // namespace xc1de_grass_place
