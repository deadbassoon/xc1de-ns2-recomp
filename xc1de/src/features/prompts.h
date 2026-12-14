// SPDX-License-Identifier: GPL-3.0-or-later
// The Xbox / PlayStation / Switch button icons (features/prompts.cpp, features/prompts_live.h) and the confirm button they share with the pad mapping.
#pragma once

namespace xc1de::prompts {

// Starts the watcher thread that patches the game's button textures to [prompts] style (every 250 ms; once). Window mode only.
void install();

// The pad the icons and the face mapping follow (features/input.cpp: the pad that last sent input): an nxrt::input::PadKind, -1 for no pad.
void note_pad_kind(int pad_kind);

// One answer for the pad mapping (features/input.cpp) and the icons: true when a Xbox or PlayStation pad (or the keyboard style) confirms
// with its bottom button ([prompts] confirm = south, the default).
bool swap_confirm_active();

// Stops the watcher thread and waits for it.
void shutdown();

}  // namespace xc1de::prompts
