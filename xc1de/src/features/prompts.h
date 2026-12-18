// SPDX-License-Identifier: GPL-3.0-or-later
// The Xbox / PlayStation / Switch button icons (features/prompts.cpp, features/prompts_live.h) and the confirm button they share with the pad mapping.
#pragma once

namespace nxrt::play {
struct LivePadConfig;
}

namespace xc1de::prompts {

// Starts the watcher thread that patches the game's button textures to [prompts] style (every 250 ms; once). Window mode only.
void install();

// The pad the icons and the face mapping follow (features/input.cpp: the pad that last sent input): an nxrt::input::PadKind, -1 for no pad.
void note_pad_kind(int pad_kind);

// The kind a pad is treated as: SDL's PadKind, except that a pad SDL could not type (Other) whose name is a Nintendo pad's ("Pro
// Controller", "Joy-Con": over Bluetooth Windows often hides the USB ids) counts as a Switch pad (upstream PR #17).
int pad_kind_with_name(int sdl_kind, const char *name);

// The face mapping for a pad of this kind (features/input.cpp, latched per press): true when a Xbox or PlayStation pad (or the keyboard
// style) confirms with its bottom button ([prompts] confirm = south, the default). The icons ask the same for the last-active pad.
bool swap_confirm_for(const nxrt::play::LivePadConfig &pcfg, int pad_kind);

// Stops the watcher thread and waits for it.
void shutdown();

}  // namespace xc1de::prompts
