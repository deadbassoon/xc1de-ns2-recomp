// SPDX-License-Identifier: GPL-3.0-or-later
// The per-node state of the UI interpolation (features/ui_lerp.cpp) as pure functions of the draw's values and a time: no guest memory,
// no clock, so tools/tests/ui_lerp_state_check.cpp runs it without the game.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

namespace xc1de_ui_lerp {

struct LerpState {
    float prev[10], cur[10], out[10];
    float in[10];   // the input of the draw that produced out (a later draw of the frame reuses out only for the same input)
    double t_cur = 0.0;
    uint64_t frame_seen = 0, frame_changed = 0;
    bool per_frame = false, have_out = false;
};

constexpr double kTickSeconds = 1.0 / 30.0;

// One draw of a node in frame `frame` at host time `now` (seconds) with input v[10] (matrix 2x3, colour rgba). Fills out[] and returns
// true when the node is to be drawn with something other than v. `fresh`: the state was just created.
inline bool lerp_step(LerpState &st, bool fresh, uint64_t frame, double now, const float *v, float *out, float snap) {
    if (!fresh && st.frame_seen == frame && st.have_out) {
        // Drawn again in the same frame. With the first draw's input: the same result. With another input (a shadow pass next to the
        // main pass, say) the first draw's output would be wrong for it, and feeding it into the tick history would corrupt that: it is
        // drawn as it is, the state untouched.
        if (std::memcmp(st.in, v, sizeof(st.in)) == 0) {
            std::memcpy(out, st.out, sizeof(st.out));
            return std::memcmp(out, v, sizeof(st.out)) != 0;
        }
        std::memcpy(out, v, sizeof(st.out));
        return false;
    }
    if (fresh || st.frame_seen + 1 < frame) {   // new, or not drawn last frame: start from what is there
        std::memcpy(st.prev, v, sizeof(st.prev));
        std::memcpy(st.cur, v, sizeof(st.cur));
        st.t_cur = now;
        st.frame_changed = frame;
        st.per_frame = false;
    } else if (std::memcmp(st.cur, v, sizeof(st.cur)) != 0) {
        const uint64_t gap = frame - st.frame_changed;
        st.per_frame = gap <= 2;
        bool do_snap = st.per_frame;
        for (int k = 0; k < 6 && !do_snap; ++k) do_snap = std::fabs(v[k] - st.cur[k]) > snap;
        if (do_snap) std::memcpy(st.prev, v, sizeof(st.prev));
        else std::memcpy(st.prev, st.cur, sizeof(st.prev));
        std::memcpy(st.cur, v, sizeof(st.cur));
        st.t_cur = now;
        st.frame_changed = frame;
    }
    st.frame_seen = frame;
    const double t = (now - st.t_cur) / kTickSeconds;
    bool blended = false;
    if (t < 1.0 && std::memcmp(st.prev, st.cur, sizeof(st.cur)) != 0) {
        const float a = static_cast<float>(t < 0.0 ? 0.0 : t);
        for (int k = 0; k < 10; ++k) out[k] = st.prev[k] + (st.cur[k] - st.prev[k]) * a;
        blended = true;
    } else {
        std::memcpy(out, v, sizeof(st.out));
    }
    std::memcpy(st.in, v, sizeof(st.in));
    std::memcpy(st.out, out, sizeof(st.out));
    st.have_out = true;
    return blended;
}

// After the original draw: put back the original word v[k] at dst[k] only where the memory still holds the value written for the draw
// (out[k]). A word the draw (or another thread, the 30 Hz tick) wrote meanwhile holds something else and is left alone. Word by word, as
// the interpolated and original values are 32-bit floats compared by bits.
inline void restore_unchanged(uint32_t *dst, const uint32_t *wrote, const uint32_t *orig, int n) {
    for (int k = 0; k < n; ++k)
        if (dst[k] == wrote[k]) dst[k] = orig[k];
}

}  // namespace xc1de_ui_lerp
