// SPDX-License-Identifier: GPL-3.0-or-later
// Input of XC1 DE NS2 (features/input.cpp): the factory controls, the live input source and scripted input.
#pragma once

namespace nxrt::play { struct GameDefaults; }

namespace xc1de_input {

// The keyboard/mouse scheme the game starts with (controls.ini's factory text, its later additions and changes, the F1
// page's labels): the game table's play_defaults.
const nxrt::play::GameDefaults &play_defaults();
// Sets the hid service's input source (live keyboard, mouse and gamepads) and arms XC1DE_PRESS / XC1DE_ROUTE on top of it.
// After play::start, which installs its own source.
void install();

}  // namespace xc1de_input
