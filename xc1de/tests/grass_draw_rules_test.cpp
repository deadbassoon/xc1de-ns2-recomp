// SPDX-License-Identifier: GPL-3.0-or-later
// No-game test of the dense grass draw's fade step and bucket bound (features/grass_draw_rules.h; used by features/grass_draw.cpp).
// Built with the DLL's project: cmake --build <build> --target xc1de_grass_draw_rules_test, then ctest -R xc1de_grass_draw_rules.
// Issue 0060 review round 1: a call whose records do not fit the buckets the caller counted must not be written by the host version.
#include "features/grass_draw_rules.h"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace {

int g_failed = 0;

#define CHECK(e)                                                                    \
    do {                                                                            \
        if (!(e)) {                                                                 \
            std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #e);              \
            ++g_failed;                                                             \
        }                                                                           \
    } while (0)

using namespace xc1de_grass_draw::rules;

uint32_t bits(float f) {
    uint32_t b;
    std::memcpy(&b, &f, 4);
    return b;
}

void fade_in() {
    Step s = classify(0.5f, 0.1f, false, true, 1.0f);
    CHECK(s.fade == 0.5f + 0.1f && s.rec == Rec::Back);            // still fading
    s = classify(0.95f, 0.1f, false, true, 1.0f);
    CHECK(s.fade == 1.0f && s.rec == Rec::Front);                  // past 1: clamped, steady
    s = classify(0.95f, 0.1f, false, true, 0.5f);
    CHECK(s.fade == 1.0f && s.rec == Rec::Back);                   // a translucent cell never goes to the front
    s = classify(0.0f, 0.1f, true, true, 1.0f);
    CHECK(s.fade == 1.0f && s.rec == Rec::Front);                  // snap: in at once
    s = classify(0.0f, 0.0f, false, true, 1.0f);
    CHECK(s.fade == 0.0f && s.rec == Rec::None);                   // a zero step leaves it invisible
    s = classify(0.0f, 0.1f, false, true, 1.0f);
    CHECK(s.rec == Rec::Back);                                     // the frame it crosses 0: a record the frame before had none
}

void fade_out() {
    Step s = classify(1.0f, 0.1f, false, false, 1.0f);
    CHECK(s.fade == 1.0f - 0.1f && s.rec == Rec::Back);            // a steady one starts fading: front -> back
    s = classify(0.05f, 0.1f, false, false, 1.0f);
    CHECK(bits(s.fade) == 0 && s.rec == Rec::None);                // below 0: stored as +0, gone
    s = classify(0.1f, 0.1f, false, false, 1.0f);
    CHECK(s.fade == 0.0f && s.rec == Rec::None);
    s = classify(1.0f, 0.1f, true, false, 1.0f);
    CHECK(bits(s.fade) == 0 && s.rec == Rec::None);                // snap: out at once
    s = classify(1.0f, 0.0f, false, false, 1.0f);
    CHECK(s.fade == 1.0f && s.rec == Rec::Front);                  // a zero step: stays steady
}

void nans() {   // the game's comparisons: a NaN fade is neither > 1 nor < 0 nor == 0, so it is stored and drawn as fading
    const float nan = std::nanf("");
    Step s = classify(nan, 0.1f, false, true, 1.0f);
    CHECK(s.fade != s.fade && s.rec == Rec::Back);
    s = classify(nan, 0.1f, false, false, 1.0f);
    CHECK(s.fade != s.fade && s.rec == Rec::Back);
    s = classify(1.0f, 0.0f, false, true, nan);
    CHECK(s.rec == Rec::Back);                                     // a NaN alpha is not >= 1
}

void bound() {
    uint16_t a[kBuckets] = {}, b[kBuckets] = {};
    Plan p;
    CHECK(fits(a, b, p));                                          // nothing to write
    a[3] = 4;
    b[3] = 2;
    p.front[3] = 4;
    p.back[3] = 2;
    CHECK(fits(a, b, p));                                          // exactly the caller's counts
    p.front[3] = 1;
    p.back[3] = 5;
    CHECK(fits(a, b, p));                                          // another split of the same space: the cursors do not cross
    p.back[3] = 6;
    CHECK(!fits(a, b, p));                                         // one record too many: it would land in the next bucket
    p.back[3] = 5;
    p.front[7] = 1;
    CHECK(!fits(a, b, p));                                         // a bucket the head did not lay out (A = B = 0): no space at all
    p.front[7] = 0;
    p.back[7] = 1;
    CHECK(!fits(a, b, p));
    p.back[7] = 0;
    a[15] = 0xffff;
    b[15] = 0xffff;
    p.front[15] = 0xffff;
    p.back[15] = 0xffff;
    CHECK(fits(a, b, p));                                          // no 16-bit wrap in the sum
    p.front[15] = 0xffffffffu;
    p.back[15] = 2;
    CHECK(!fits(a, b, p));                                         // nor a 32-bit one
}

}  // namespace

int main() {
    fade_in();
    fade_out();
    nans();
    bound();
    std::printf("%s (%d check(s) failed)\n", g_failed ? "FAIL" : "OK", g_failed);
    return g_failed ? 1 : 0;
}
