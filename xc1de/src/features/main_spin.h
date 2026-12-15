// SPDX-License-Identifier: GPL-3.0-or-later
// The main thread's busy waits, made real waits (features/main_spin.cpp, issue 0053).
#pragma once

#include <cstdint>

#include "nxrt/abi.h"

namespace xc1de_main_spin {

// [xc1de] job_wait, limiter_wait (both default 0) and the debug key [xc1de] main_probe. Arms nothing when all three are off.
void install(uint64_t main_base);

// Called by the frame-rate feature's period hook (main+0x98ba00) when its caller is the game's limiter loop (main+0x979680):
// `target_s` is what the loop compares the elapsed time with (period x interval x 0.997), the elapsed time is in the loop's v8.
// With [xc1de] limiter_wait on it sleeps while the deadline is far, so the loop spins only for the last stretch.
void limiter_poll(::Ctx* c, float target_s);

}  // namespace xc1de_main_spin
