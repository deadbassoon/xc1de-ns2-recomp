// SPDX-License-Identifier: GPL-3.0-or-later
// No-game test of the pad the button icons follow and the per-pad face mapping (features/pad_select.h, used by features/input.cpp).
// Built with the DLL's project: cmake --build <build> --target xc1de_pad_select_test, then ctest -R xc1de_pad_select.
#include "features/pad_select.h"

#include <cstdio>

namespace {

int g_failed = 0;

#define CHECK(e)                                                                    \
    do {                                                                            \
        if (!(e)) {                                                                 \
            std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #e);              \
            ++g_failed;                                                             \
        }                                                                           \
    } while (0)

using namespace xc1de::pad_select;

constexpr int kOther = 0, kXbox = 1, kPS = 2, kSwitch = 3;   // nxrt::input::PadKind
const int kRest[6] = {};

Sample pad(uint32_t id, int kind, bool synthetic = false) {
    Sample s;
    s.id = id;
    s.kind = kind;
    s.synthetic = synthetic;
    s.polled = true;
    s.swap = kind != kSwitch;   // [prompts] style Auto, confirm south: Xbox / PlayStation swap, a Switch pad keeps the diamond
    return s;
}
Sample &press(Sample &s, Face f) {
    s.face[f] = true;
    s.buttons |= 1u << f;
    return s;
}

void fallback() {   // no input yet: the first listed pad that is not synthetic, else Xbox, else none
    State st;
    Sample p[2] = {pad(10, kXbox, true), pad(11, kPS)};
    CHECK(update(st, p, 2, kRest).icon_kind == kPS);
    State st2;
    CHECK(update(st2, p, 1, kRest).icon_kind == kXbox);   // only the synthetic pad
    Sample o = pad(12, kOther, true);
    State st3;
    CHECK(update(st3, &o, 1, kRest).icon_kind == kXbox);
    State st4;
    CHECK(update(st4, p, 0, kRest).icon_kind == -1);
}

void follows_press_same_poll() {   // the pressed pad becomes last-active in the poll of the press
    State st;
    Sample p[2] = {pad(1, kXbox), pad(2, kPS)};
    CHECK(update(st, p, 2, kRest).icon_kind == kXbox);
    press(p[1], kSouth);
    CHECK(update(st, p, 2, kRest).icon_kind == kPS);
    p[1] = pad(2, kPS);
    CHECK(update(st, p, 2, kRest).icon_kind == kPS);   // stays after the release
    press(p[0], kEast);
    CHECK(update(st, p, 2, kRest).icon_kind == kXbox);
    CHECK(update(st, p, 2, kRest).icon_kind == kXbox);   // held: no new edge, still the Xbox pad
}

void held_button_is_not_activity() {   // a button held on one pad does not keep stealing the icons from the pad in use
    State st;
    Sample p[2] = {pad(1, kXbox), pad(2, kPS)};
    press(p[0], kWest);
    CHECK(update(st, p, 2, kRest).icon_kind == kXbox);
    press(p[1], kSouth);
    CHECK(update(st, p, 2, kRest).icon_kind == kPS);
    p[1] = pad(2, kPS);
    CHECK(update(st, p, 2, kRest).icon_kind == kPS);   // the Xbox west button is still held: no edge
}

void sticks_and_triggers() {
    State st;
    Sample p[2] = {pad(1, kXbox), pad(2, kPS)};
    p[0].axes[0] = 15000;   // a drifting stick from the first sample on: never counts
    CHECK(update(st, p, 2, kRest).icon_kind == kXbox);   // fallback = first non-synthetic = the Xbox pad
    press(p[1], kSouth);
    CHECK(update(st, p, 2, kRest).icon_kind == kPS);
    p[1] = pad(2, kPS);
    for (int i = 0; i < 5; ++i) CHECK(update(st, p, 2, kRest).icon_kind == kPS);   // drift stays above: no crossing
    p[0].axes[0] = 11000;   // jitter between the re-arm level and the threshold: still no crossing
    CHECK(update(st, p, 2, kRest).icon_kind == kPS);
    p[0].axes[0] = 12500;
    CHECK(update(st, p, 2, kRest).icon_kind == kPS);
    p[0].axes[0] = 0;   // back to rest, then pushed: counts
    CHECK(update(st, p, 2, kRest).icon_kind == kPS);
    p[0].axes[0] = -20000;
    CHECK(update(st, p, 2, kRest).icon_kind == kXbox);
    p[0].axes[0] = 0;
    // the PlayStation pad's right trigger (ZR) crossing from below
    p[1].axes[5] = 9000;
    CHECK(update(st, p, 2, kRest).icon_kind == kPS);
    // the left trigger (ZL) of the Xbox pad
    p[0].axes[4] = 30000;
    CHECK(update(st, p, 2, kRest).icon_kind == kXbox);
}

void rest_offset() {   // measured from the calibrated rest: a worn stick resting at 10000 does not count when it reaches 15000
    State st;
    Sample p[2] = {pad(1, kXbox), pad(2, kPS)};
    const int rest[6] = {10000, 0, 0, 0, 0, 0};
    p[0].axes[0] = 10000;
    update(st, p, 2, rest);   // first poll: arms the pads (a first sample is never a press)
    press(p[1], kSouth);
    CHECK(update(st, p, 2, rest).icon_kind == kPS);
    p[1] = pad(2, kPS);
    p[0].axes[0] = 15000;
    CHECK(update(st, p, 2, rest).icon_kind == kPS);
    p[0].axes[0] = 30000;
    CHECK(update(st, p, 2, rest).icon_kind == kXbox);
}

void last_active_leaves() {   // the last-active pad leaves the list: back to the fallback; no pads: none
    State st;
    Sample p[3] = {pad(9, kXbox, true), pad(1, kXbox), pad(2, kPS)};
    update(st, p, 3, kRest);   // first poll arms the pads
    press(p[2], kNorth);
    CHECK(update(st, p, 3, kRest).icon_kind == kPS);
    CHECK(update(st, p, 2, kRest).icon_kind == kXbox);   // pad 2 gone: first non-synthetic = pad 1
    Sample q = pad(3, kPS);   // the PlayStation pad comes back under a new id
    Sample r[3] = {p[0], p[1], q};
    CHECK(update(st, r, 3, kRest).icon_kind == kXbox);   // still the fallback until it is used
    press(r[2], kSouth);
    CHECK(update(st, r, 3, kRest).icon_kind == kPS);
    CHECK(update(st, r, 0, kRest).icon_kind == -1);
    CHECK(!st.has_last && st.last_kind == -1 && st.n == 0);
    CHECK(update(st, p, 3, kRest).icon_kind == kXbox);   // pads back: pad 2's north is still down, but a first sample is never a press
}

void unpolled_keeps_last() {   // a pad whose poll fails this tick is still listed: it keeps being the last-active one
    State st;
    Sample p[2] = {pad(1, kXbox), pad(2, kPS)};
    update(st, p, 2, kRest);   // first poll arms the pads
    press(p[1], kSouth);
    CHECK(update(st, p, 2, kRest).icon_kind == kPS);
    p[1].polled = false;
    CHECK(update(st, p, 2, kRest).faces == 0);
    CHECK(st.last_kind == kPS);
}

void face_per_pad() {   // the mapping follows the kind of the pad pressed, not the icons' pad
    State st;
    Sample p[2] = {pad(1, kXbox), pad(2, kSwitch)};
    press(p[0], kSouth);
    CHECK(update(st, p, 2, kRest).faces == kA);   // Xbox bottom = A
    p[0] = pad(1, kXbox);
    press(p[1], kSouth);
    CHECK(update(st, p, 2, kRest).faces == kB);   // Switch bottom = B (the diamond)
    p[1] = pad(2, kSwitch);
    press(p[0], kEast);
    press(p[1], kEast);
    CHECK(update(st, p, 2, kRest).faces == (kA | kB));   // Xbox right = B, Switch right = A
    p[0] = pad(1, kXbox);
    p[1] = pad(2, kSwitch);
    press(p[0], kWest);
    press(p[0], kNorth);
    CHECK(update(st, p, 2, kRest).faces == (kX | kY));
    p[0] = pad(1, kXbox);
    press(p[1], kWest);
    CHECK(update(st, p, 2, kRest).faces == kY);   // Switch left = Y
    p[1] = pad(2, kSwitch);
    press(p[1], kNorth);
    CHECK(update(st, p, 2, kRest).faces == kX);   // Switch top = X
}

void latch_while_held() {   // the setting changes while the button is held: the press keeps its mapping until released
    State st;
    Sample p = pad(1, kXbox);
    press(p, kSouth);
    CHECK(update(st, &p, 1, kRest).faces == kA);
    p.swap = false;   // [prompts] confirm -> east mid-press
    CHECK(update(st, &p, 1, kRest).faces == kA);
    p.face[kSouth] = false;
    p.buttons = 0;
    CHECK(update(st, &p, 1, kRest).faces == 0);
    press(p, kSouth);
    CHECK(update(st, &p, 1, kRest).faces == kB);
}

void latch_per_id() {   // the latch belongs to the pad (instance id): a re-attached pad starts fresh
    State st;
    Sample p = pad(1, kXbox);
    press(p, kSouth);
    CHECK(update(st, &p, 1, kRest).faces == kA);
    Sample q = pad(2, kXbox);
    q.swap = false;
    press(q, kSouth);
    CHECK(update(st, &q, 1, kRest).faces == kB);
    // two pads hold the same face with different latches: both answers are merged
    State st2;
    Sample r[2] = {p, q};
    CHECK(update(st2, r, 2, kRest).faces == (kA | kB));
}

}  // namespace

void first_sample_bits_are_not_a_press() {   // a pad listed again under a new id with a bit always set does not take the icons
    State st;
    Sample p[2] = {pad(1, kPS), pad(2, kXbox, true)};
    press(p[0], kSouth);
    CHECK(update(st, p, 2, kRest).icon_kind == kPS);
    p[0] = pad(1, kPS);
    CHECK(update(st, p, 2, kRest).icon_kind == kPS);   // the PlayStation pad was pressed: it is last-active
    Sample q[2] = {pad(1, kPS), pad(7, kXbox, true)};   // the synthetic pad re-listed under id 7, a raw bit stuck on
    q[1].raw_buttons = 0x10;
    CHECK(update(st, q, 2, kRest).icon_kind == kPS);
    CHECK(update(st, q, 2, kRest).icon_kind == kPS);   // still no edge on later polls
    q[1].raw_buttons = 0x30;                            // a real new bit: that is a press
    CHECK(update(st, q, 2, kRest).icon_kind == kXbox);

    State s2;   // first listed with a failed poll, then polled with the stuck bit: still only arming
    Sample r[2] = {pad(1, kPS), pad(8, kXbox, true)};
    press(r[0], kSouth);
    update(s2, r, 2, kRest);
    r[0] = pad(1, kPS);
    CHECK(update(s2, r, 2, kRest).icon_kind == kPS);
    Sample u[2] = {pad(1, kPS), pad(9, kXbox, true)};
    u[1].polled = false;
    CHECK(update(s2, u, 2, kRest).icon_kind == kPS);
    u[1].polled = true;
    u[1].raw_buttons = 0x10;
    u[1].axes[0] = 20000;
    CHECK(update(s2, u, 2, kRest).icon_kind == kPS);
}

int main() {
    fallback();
    follows_press_same_poll();
    held_button_is_not_activity();
    sticks_and_triggers();
    rest_offset();
    last_active_leaves();
    unpolled_keeps_last();
    face_per_pad();
    latch_while_held();
    latch_per_id();
    first_sample_bits_are_not_a_press();
    if (g_failed) {
        std::printf("%d check(s) failed\n", g_failed);
        return 1;
    }
    std::printf("pad_select: ok\n");
    return 0;
}
