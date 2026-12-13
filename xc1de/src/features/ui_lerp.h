// SPDX-License-Identifier: GPL-3.0-or-later
// The UI interpolation of XC1 DE NS2 above 60 fps (features/ui_lerp.cpp).
#pragma once

#include <cstdint>

namespace xc1de_ui_lerp {

// [xc1de] ui_lerp (on by default): wraps the UI's per-frame commit and the draw of its node types, once main's build is recognised.
void install(uint64_t main_base);

// F10 in debug mode (features/debug_keys.cpp; carried, not offered): turns the interpolation off and on again for an A/B look. Does
// nothing (one log line) when it is not armed.
void toggle_lerp();

}  // namespace xc1de_ui_lerp
