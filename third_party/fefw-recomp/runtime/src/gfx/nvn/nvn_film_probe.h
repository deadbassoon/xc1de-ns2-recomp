// SPDX-License-Identifier: GPL-3.0-or-later
// [nvn] film_slot_trace (debug key; issue 0027, XC1 DE NS2 film flicker; read by tools/dev/film_slots.py, the issue's regression check).
// Logs, on the "nvn.film" channel, where the game binds its 4K NV12 film picture (a storage buffer of 3840 x 2160 x 1.5 bytes)
// when it records the bind (game thread), when the replay resolves it (render thread), and each picture the decoder hands out,
// each with a hash of 64 samples of the Y plane, so the three can be matched picture by picture.
#pragma once
#include <cstdint>

#include "nxrt/config.h"

namespace nxrt::nvn::film_probe {
constexpr uint64_t kNv12Bytes = 3840ull * 2160 * 3 / 2;   // 12441600: one 4K NV12 picture
constexpr uint64_t kYBytes = 3840ull * 2160;
inline bool on() {
    static const bool v = nxrt::config_get_bool("nvn", "film_slot_trace", false);
    return v;
}
inline uint64_t hash_y(const uint8_t* y) {
    uint64_t h = 1469598103934665603ull;
    for (uint64_t i = 0; i < 64; ++i) {
        uint64_t w = 0;
        for (int b = 0; b < 8; ++b) w |= static_cast<uint64_t>(y[i * (kYBytes / 64) + kYBytes / 128 + b]) << (8 * b);
        h = (h ^ w) * 1099511628211ull;
    }
    return h;
}
uint64_t present_now();   // api_cmd_state.cpp: counters().presents
}  // namespace nxrt::nvn::film_probe
