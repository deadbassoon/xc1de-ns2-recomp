// Checks xc1de/src/features/ui_lerp_state.h (run by tools/tests/test_ui_lerp_state.py). Prints "ok" and exits 0 when every case holds.
#include <cstdio>
#include <cstring>

#include "features/ui_lerp_state.h"

using namespace xc1de_ui_lerp;

static int g_fail = 0;
#define CHECK(cond)                                                      \
    do {                                                                 \
        if (!(cond)) {                                                   \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            ++g_fail;                                                    \
        }                                                                \
    } while (0)

static void set(float *v, float x) {
    for (int k = 0; k < 10; ++k) v[k] = x;
}

int main() {
    const float snap = 0.25f;
    float a[10], b[10], out[10];
    set(a, 0.0f);
    set(b, 0.1f);

    // A node whose tick value changes after 4 frames is blended; a second draw in the same frame with the same input gets
    // the same output; with another input (shadow pass) it gets that input as it is and does not disturb the first one's output.
    LerpState s2{};
    lerp_step(s2, true, 10, 0.0, a, out, snap);
    lerp_step(s2, false, 11, 0.01, a, out, snap);
    float first[10];
    const bool blended = lerp_step(s2, false, 12, 0.02, b, first, snap);   // value changed at gap 2 -> per frame: snap, no blend
    CHECK(!blended);
    // gap > 2: a new tick value after 4 frames
    LerpState s3{};
    lerp_step(s3, true, 10, 0.0, a, out, snap);
    for (uint64_t f = 11; f < 14; ++f) lerp_step(s3, false, f, 0.01 * (f - 10), a, out, snap);
    CHECK(lerp_step(s3, false, 14, 0.04, b, first, snap));   // gap 4: blended, a = 0 at the tick time
    CHECK(first[0] == 0.0f);
    float again[10];
    CHECK(lerp_step(s3, false, 14, 0.05, b, again, snap));   // same frame, same input: first draw's output
    CHECK(std::memcmp(again, first, sizeof(again)) == 0);
    float other[10], shadow[10];
    set(other, 0.7f);
    CHECK(!lerp_step(s3, false, 14, 0.05, other, shadow, snap));   // same frame, another input: as it is
    CHECK(std::memcmp(shadow, other, sizeof(shadow)) == 0);
    CHECK(lerp_step(s3, false, 14, 0.06, b, again, snap));         // the state is intact: b still gets the first output
    CHECK(std::memcmp(again, first, sizeof(again)) == 0);
    float next[10];
    CHECK(lerp_step(s3, false, 15, 0.06, b, next, snap));          // next frame continues from the tick history, not from `other`
    CHECK(next[0] > 0.0f && next[0] < 0.1f);

    // restore_unchanged: words still holding what was written go back; words written meanwhile stay.
    uint32_t mem[4] = {1, 2, 3, 4}, wrote[4] = {1, 2, 3, 4}, orig[4] = {10, 20, 30, 40};
    mem[1] = 99;   // written during the draw
    restore_unchanged(mem, wrote, orig, 4);
    CHECK(mem[0] == 10 && mem[1] == 99 && mem[2] == 30 && mem[3] == 40);

    if (g_fail == 0) std::printf("ok\n");
    return g_fail ? 1 : 0;
}
