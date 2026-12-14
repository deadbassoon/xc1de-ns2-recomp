// SPDX-License-Identifier: GPL-3.0-or-later
// Which pad the button icons follow, and the face-button mapping per pad (features/input.cpp; issue 0042). Header-only and pure: no
// runtime, no SDL, so xc1de/tests/pad_select_test.cpp checks it without the game.
//
// - Icons follow the last-active pad: the pad that made a new button edge, or moved a stick or trigger across the threshold from below
//   (relative to its rest, with hysteresis, so a drifting stick or a silent "XBOX Synthetic Gamepad" never counts). It becomes
//   last-active in the same poll as the press. When it leaves the list (or no pad remains) the choice falls back to the first listed
//   pad that is not synthetic or virtual, else Xbox while any pad is listed, else none (-1).
// - Face mapping is decided per press, from the kind of the pad that made the edge: each pad (keyed by SDL instance id) latches, on a
//   face button's rising edge, the confirm swap its kind asks for, and keeps it while the button is held. With one pad in use the icons
//   and the mapping always agree.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdlib>

namespace xc1de::pad_select {

constexpr size_t kMaxPads = 8;
constexpr int kKindXbox = 1;   // nxrt::input::PadKind::Xbox (the answer when only synthetic pads are listed)

// Activity thresholds (SDL axis units): a stick counts past kStickOn and re-arms below kStickOff; a trigger past kTrigOn / below kTrigOff.
constexpr int kStickOn = 12000, kStickOff = 8000;
constexpr int kTrigOn = 8000, kTrigOff = 4000;

enum Face : uint8_t { kSouth = 0, kEast, kWest, kNorth };
// Switch face buttons out of map(): bit set = pressed.
enum SwitchFace : uint8_t { kA = 1, kB = 2, kX = 4, kY = 8 };

struct Sample {               // one listed pad, this poll (filled by the caller)
    uint32_t id = 0;          // SDL instance id
    int kind = 0;             // nxrt::input::PadKind
    bool synthetic = false;   // "Synthetic" / "Virtual" in its name: never the fallback
    bool polled = false;      // the poll answered; an unpolled pad contributes nothing and keeps its memory
    uint32_t buttons = 0;     // SDL's mapped mask
    uint32_t raw_buttons = 0; // the device's own mask
    int axes[6] = {};         // LX LY RX RY (SDL: y down-positive), LT RT (0..32767)
    bool face[4] = {};        // south east west north pressed (after the caller's mapped/raw choice)
    bool swap = false;        // the confirm swap this pad's kind asks for now (prompts::swap_confirm_for): bottom = A
};

struct PadMemory {
    uint32_t id = 0;
    uint32_t prev_buttons = 0, prev_raw = 0;
    uint8_t axis_hot = 0;    // bit per axis: past the threshold, not yet back below the re-arm level
    uint8_t face_held = 0;   // bit per Face
    uint8_t face_swap = 0;   // bit per Face: the swap latched on that button's rising edge
    bool armed = false;      // a polled sample has been stored: prev_* and axis_hot are real
};

struct State {
    PadMemory pads[kMaxPads];
    size_t n = 0;
    bool has_last = false;
    uint32_t last_id = 0;
    int last_kind = -1;
};

struct Result {
    int icon_kind = -1;   // PadKind the icons follow, -1 = no pad
    uint8_t faces = 0;    // SwitchFace bits, merged over every pad
};

// rest[6]: each axis' rest position in SDL units (the F1 calibration's centre; 0 for triggers).
inline Result update(State &st, const Sample *s, size_t n, const int rest[6]) {
    if (n > kMaxPads) n = kMaxPads;
    PadMemory next[kMaxPads];
    Result out;
    bool any_active = false;
    uint32_t active_id = 0;
    int active_kind = -1;
    for (size_t i = 0; i < n; ++i) {
        const Sample &p = s[i];
        // This pad's memory from the last poll, by instance id; a new id (a new or re-attached pad) starts fresh.
        bool known = false;
        PadMemory m;
        for (size_t j = 0; j < st.n; ++j)
            if (st.pads[j].id == p.id) { m = st.pads[j]; known = true; break; }
        m.id = p.id;
        if (!p.polled) { next[i] = m; continue; }
        // Activity: a new button edge, or an axis crossing its threshold from below. A fresh pad's first sample only arms its
        // buttons and axes: a bit that is always set (a neutral hat bit, a synthetic pad) must not count as a press when a pad is
        // listed again under a new instance id.
        const bool armed = known && m.armed;   // a pad first listed unpolled has no real previous sample yet
        bool active = armed && ((p.buttons & ~m.prev_buttons) | (p.raw_buttons & ~m.prev_raw)) != 0;
        for (int a = 0; a < 6; ++a) {
            const int on = a < 4 ? kStickOn : kTrigOn, off = a < 4 ? kStickOff : kTrigOff;
            const int d = std::abs(p.axes[a] - rest[a]);
            const uint8_t bit = static_cast<uint8_t>(1u << a);
            if (d > on) {
                if (!(m.axis_hot & bit) && armed) active = true;
                m.axis_hot |= bit;
            } else if (d < off) {
                m.axis_hot &= static_cast<uint8_t>(~bit);
            }
        }
        m.prev_buttons = p.buttons;
        m.prev_raw = p.raw_buttons;
        m.armed = true;
        if (active) { any_active = true; active_id = p.id; active_kind = p.kind; }   // several in one poll: the last listed wins
        // Faces: latch the pad's swap on each rising edge, keep it while held.
        for (int f = 0; f < 4; ++f) {
            const uint8_t bit = static_cast<uint8_t>(1u << f);
            if (!p.face[f]) { m.face_held &= static_cast<uint8_t>(~bit); continue; }
            if (!(m.face_held & bit)) m.face_swap = static_cast<uint8_t>(p.swap ? (m.face_swap | bit) : (m.face_swap & ~bit));
            m.face_held |= bit;
            const bool sw = (m.face_swap & bit) != 0;
            // swap (Xbox / PlayStation labels): South=A East=B West=X North=Y; else the console's diamond: South=B East=A West=Y North=X.
            static constexpr uint8_t kSwapped[4] = {kA, kB, kX, kY}, kDiamond[4] = {kB, kA, kY, kX};
            out.faces |= sw ? kSwapped[f] : kDiamond[f];
        }
        next[i] = m;
    }
    for (size_t i = 0; i < n; ++i) st.pads[i] = next[i];
    st.n = n;
    if (any_active) {
        st.has_last = true;
        st.last_id = active_id;
        st.last_kind = active_kind;
    } else if (st.has_last) {
        bool listed = false;
        for (size_t i = 0; i < n; ++i) listed = listed || s[i].id == st.last_id;
        if (!listed) { st.has_last = false; st.last_id = 0; st.last_kind = -1; }
    }
    if (st.has_last) {
        out.icon_kind = st.last_kind;
    } else if (n > 0) {
        out.icon_kind = kKindXbox;
        for (size_t i = 0; i < n; ++i)
            if (!s[i].synthetic) { out.icon_kind = s[i].kind; break; }
    }
    return out;
}

}  // namespace xc1de::pad_select
