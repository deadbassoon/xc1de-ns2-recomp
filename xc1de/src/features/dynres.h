// SPDX-License-Identifier: GPL-3.0-or-later
// Holds the game's dynamic-resolution controller at its top rung (features/dynres.cpp, issue 0035).
#pragma once

#include <cstdint>

namespace xc1de_dynres {

// [xc1de] dynamic_res (auto | off | console): arms once main's build is recognised. `console` arms nothing.
void install(uint64_t main_base);

}  // namespace xc1de_dynres
