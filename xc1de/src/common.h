// SPDX-License-Identifier: GPL-3.0-or-later
// Helpers more than one module of xc1de/src uses.
#pragma once

#include <windows.h>

namespace xc1de {

// The key is down now (Win32 GetAsyncKeyState: thread safe, needs no SDL).
inline bool key_down(int vk) { return (::GetAsyncKeyState(vk) & 0x8000) != 0; }
// A hotkey is polled once per presented frame, so a quick tap can fall between two polls (20-30 fps in the port). The low
// bit is set when the key went down since the previous call and is cleared by it, which catches that tap.
inline bool key_tapped(int vk) { return (::GetAsyncKeyState(vk) & 0x0001) != 0; }

}  // namespace xc1de
