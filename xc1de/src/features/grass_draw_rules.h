// SPDX-License-Identifier: GPL-3.0-or-later
// The dense grass draw's per-instance fade step and the bucket bound (features/grass_draw.cpp, issue 0060). Header-only, no runtime,
// no game: xc1de/tests/grass_draw_rules_test.cpp.
#pragma once

#include <cstdint>

#ifdef __clang__
#pragma clang fp contract(off)
#endif

namespace xc1de_grass_draw::rules {

constexpr unsigned kBuckets = 32;   // entries of L's arrays (16 are used: the bucket hash is 4 bits)

enum class Rec : uint8_t { None, Front, Back };
struct Step {
    float fade;   // the value the function stores back into the instance (+0x1c)
    Rec rec;      // the record it writes: none, the next at the bucket's front (steady), the next down from its back (fading)
};

// main+0x6abcd8..0x6abdd8: an instance in range fades in by `step` (to 1 at once when `snap`), another fades out (to 0 at once);
// nothing is drawn at 0; a fully faded-in instance of an opaque cell (alpha >= 1) is steady, any other fades. The comparisons are
// the game's, NaNs included (a NaN fade is stored and drawn as fading).
inline Step classify(float fade, float step, bool snap, bool in_range, float alpha) {
    if (in_range) {
        if (!snap) fade = fade + step;
        if (snap || fade > 1.0f) fade = 1.0f;
        else if (fade == 0.0f) return {fade, Rec::None};
    } else {
        if (!snap) fade = fade - step;
        if (snap || fade < 0.0f) return {0.0f, Rec::None};
        if (fade == 0.0f) return {fade, Rec::None};
    }
    return {fade, fade >= 1.0f && alpha >= 1.0f ? Rec::Front : Rec::Back};
}

// The records one call is going to write, per bucket.
struct Plan {
    uint32_t front[kBuckets] = {}, back[kBuckets] = {};
};

// True when every bucket the plan writes into was laid out by the head (a bucket with A = B = 0 gets no space at all) and holds its
// records: fronts grow up from the bucket's start, backs down from its end, A + B records apart. The lifted function checks neither
// (it loads the bucket's pointers from its stack at 0x6abd40 / 0x6abdec whether or not 0x6aa6ac / 0x6aa6e8 stored them, and never
// compares the two cursors); the host version runs only calls that pass.
inline bool fits(const uint16_t *a, const uint16_t *b, const Plan &p) {
    for (unsigned i = 0; i < kBuckets; ++i)
        if (static_cast<uint64_t>(p.front[i]) + p.back[i] > static_cast<uint32_t>(a[i]) + b[i]) return false;
    return true;
}

}  // namespace xc1de_grass_draw::rules
