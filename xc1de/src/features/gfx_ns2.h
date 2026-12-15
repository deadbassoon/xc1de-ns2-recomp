// SPDX-License-Identifier: GPL-3.0-or-later
// XC1 DE NS2 graphics options beyond the console's (features/gfx_ns2.cpp): lib_nx.ini overrides, the F1 page's Graphics tab and
// its live part.
#pragma once

#include <cstdint>

namespace nxrt::play { struct GamePlay; }

namespace xc1de_gfx {

// Section 4's shader constant rules ([gfx] shadow_scale); called once from main() before the NVN back end starts.
void register_shader_rules();
// Arms every part; called once from main() after the modules are registered, before the guest runs.
void install(uint64_t main_base);
// The F1 Graphics tab's game options (the game table's play member).
const nxrt::play::GamePlay &game_play_table();

}  // namespace xc1de_gfx
