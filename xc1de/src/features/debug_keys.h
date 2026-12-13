// SPDX-License-Identifier: GPL-3.0-or-later
// The hotkeys of XC1 DE NS2 (features/debug_keys.cpp): F12, F4, F9 / Ctrl+F11.
#pragma once

namespace nxrt::gfx { class Renderer; }

namespace xc1de_debug_keys {

// The renderer F12 writes the next presented frame through.
void install(nxrt::gfx::Renderer *renderer);
// Called by the live input source on every poll; focused: the game window is the foreground window.
void poll(bool focused);

}  // namespace xc1de_debug_keys
