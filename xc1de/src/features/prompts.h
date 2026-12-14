// SPDX-License-Identifier: GPL-3.0-or-later
// The Xbox / PlayStation / Switch button icons (features/prompts.cpp, features/prompts_live.h) and the confirm button they share with the pad mapping.
#pragma once

#include <nxrt/input.h>

namespace xc1de::prompts {

// Starts the watcher thread that patches the game's button textures to [prompts] style (every 250 ms; once). Window mode only.
void install();

// One answer for the pad mapping (features/input.cpp, per pad) and the icons: true when a Xbox or PlayStation pad (or the keyboard style) confirms
// with its bottom button ([prompts] confirm = south, the default).
// The same for one pad of the given kind (features/input.cpp decides per pad).
bool swap_confirm_for(nxrt::input::PadKind kind);

// Stops the watcher thread and waits for it.
void shutdown();

}  // namespace xc1de::prompts
