// SPDX-License-Identifier: GPL-3.0-or-later
// The frame rate of XC1 DE NS2 above 60 fps, the cutscene cap and the load guard (features/framerate.cpp).
#pragma once

#include <cstdint>

namespace xc1de_framerate {

// [xc1de] fps, cutscene_fps, fps_load_guard ...: arms on its own thread once main's build is recognised.
void install(uint64_t main_base);

}  // namespace xc1de_framerate
