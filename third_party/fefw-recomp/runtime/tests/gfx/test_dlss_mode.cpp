// SPDX-License-Identifier: GPL-3.0-or-later
// The DLSS mode rule (extras/dlss_mode.h, used by temporal_dlss.cpp): a mode is kept while the input stays in its range, so the game's
// dynamic resolution does not re-create the DLSS feature (a ~30 ms frame) on every change of render size.
#include <cstdint>
#include <vector>

#include "test_framework.h"

#include "extras/dlss_mode.h"

NXTEST_GROUP(dlss_mode)

namespace dm = nxrt::extras::dlss_mode;

namespace {

struct Size {
    uint32_t w, h;
};

// The ranges Streamline reported at a 3840x2160 output (RTX 5090, issue 0031's log): every upscaling mode takes 1920x1080 .. 3840x2160.
// Candidate order as in temporal_dlss.cpp: Ultra Quality, Quality, Balanced, Performance, Ultra Performance.
std::vector<dm::Candidate> candidates_2160p() {
    const double scales[] = {1.3, 1.5, 1.0 / 0.58, 2.0, 3.0};
    std::vector<dm::Candidate> c;
    for (double s : scales) c.push_back({s, dm::Range{1920, 1080, 3840, 2160}, true});
    c[4].range = dm::Range{1280, 720, 3840, 2160};
    return c;
}

// Plays a sequence of input sizes at a fixed output through keep() / pick() as temporal_dlss.cpp does; returns the mode changes
// (re-creates) after the first choice.
int recreates(const std::vector<Size>& inputs, uint32_t out_w, uint32_t out_h) {
    const auto c = candidates_2160p();
    int mode = -2, changes = 0;   // -2: none yet, -1: DLAA
    dm::Range cur;
    bool have_out = false;
    for (const Size& in : inputs) {
        if (dm::keep(have_out, cur, in.w, in.h)) continue;
        const int m = dm::pick(c.data(), static_cast<int>(c.size()), out_w, in.w, in.h, false);
        if (mode != -2 && m != mode) ++changes;
        mode = m;
        cur = m >= 0 ? c[static_cast<size_t>(m)].range : dm::Range{out_w, out_h, out_w, out_h};
        have_out = true;
    }
    return changes;
}

}  // namespace

NXTEST(range_is_inclusive_and_empty_range_holds_nothing) {
    const dm::Range r{1920, 1080, 3840, 2160};
    CHECK(dm::in_range(r, 1920, 1080));
    CHECK(dm::in_range(r, 3840, 2160));
    CHECK(dm::in_range(r, 3828, 2160));
    CHECK(!dm::in_range(r, 3840, 2167));
    CHECK(!dm::in_range(r, 1919, 1080));
    CHECK(!dm::in_range(dm::Range{}, 0, 0));
}

NXTEST(input_within_the_current_mode_range_keeps_the_mode) {
    const dm::Range perf{1920, 1080, 3840, 2160};
    CHECK(dm::keep(true, perf, 3840, 2160));
    CHECK(dm::keep(true, perf, 3828, 2160));
    CHECK(dm::keep(true, perf, 2880, 1620));
    CHECK(!dm::keep(false, perf, 3840, 2160));   // another output: always re-chosen
    CHECK(!dm::keep(true, perf, 1280, 720));
}

NXTEST(pick_prefers_a_range_that_holds_the_input) {
    const auto c = candidates_2160p();
    const int n = static_cast<int>(c.size());
    CHECK_EQ(dm::pick(c.data(), n, 3840, 1920, 1080, false), 3);   // Performance (2.0)
    CHECK_EQ(dm::pick(c.data(), n, 3840, 2560, 1440, false), 1);   // Quality (1.5)
    CHECK_EQ(dm::pick(c.data(), n, 3840, 1280, 720, false), 4);    // only Ultra Performance holds 1280x720
    CHECK_EQ(dm::pick(c.data(), n, 3840, 3840, 2160, false), -1);  // native: DLAA
    CHECK_EQ(dm::pick(c.data(), n, 3840, 3828, 2160, false), 0);   // 1120x632 rung: DLAA's range is the output only; nearest scale among the ranges that hold it (Ultra Quality)
    CHECK_EQ(dm::pick(c.data(), n, 3840, 1920, 1080, true), -1);   // DLAA asked for
}

// XC1 DE NS2 at render quality native, 2160p output, ladder lock on: the locked rungs (3840x2160, 3828x2160 for 1120x632) and the
// unlocked 960x540 rung (1920x1080) alternate every ~0.5 s in a busy scene. One re-create (DLAA -> Performance) at most.
NXTEST(rung_changes_do_not_recreate) {
    std::vector<Size> seq;
    for (int i = 0; i < 50; ++i) {
        seq.push_back({3840, 2160});
        seq.push_back({3828, 2160});
        seq.push_back({1920, 1080});
        seq.push_back({3828, 2160});
    }
    CHECK(recreates(seq, 3840, 2160) <= 1);
    // Starting on the 1120x632 rung picks a mode at once whose range holds 3828x2160, no DLAA first.
    seq.insert(seq.begin(), Size{3828, 2160});
    CHECK(recreates(seq, 3840, 2160) == 0);
    // Before the ladder fix 1120x632 was 3840x2167, outside every range: each change of rung was a re-create (issue 0031).
    std::vector<Size> old;
    for (int i = 0; i < 50; ++i) {
        old.push_back({3840, 2167});
        old.push_back({1920, 1080});
    }
    CHECK(recreates(old, 3840, 2160) >= 99);
}

NXTEST(preset_l_m_not_used_where_the_range_reaches_native_input) {
    CHECK(!dm::lm_allowed(dm::Range{1920, 1080, 3840, 2160}, 3840));   // Performance at 2160p: a native input is possible -> default preset
    CHECK(!dm::lm_allowed(dm::Range{1920, 1080, 3810, 2140}, 3840));   // within 1 % of 1:1
    CHECK(dm::lm_allowed(dm::Range{960, 540, 2560, 1440}, 3840));      // a range that stops at 1.5x: L / M fine
    CHECK(!dm::lm_allowed(dm::Range{}, 3840));
}

NXTEST(widen_keeps_an_input_no_range_holds) {
    const dm::Range dlaa{3840, 2160, 3840, 2160};
    const dm::Range w = dm::widen(dlaa, 3828, 2160);   // DLAA's range does not hold 3828x2160
    CHECK(dm::in_range(w, 3828, 2160));
    CHECK(dm::in_range(w, 3840, 2160));
    CHECK(!dm::in_range(w, 3000, 2160));
    const dm::Range same = dm::widen(dm::Range{1920, 1080, 3840, 2160}, 2560, 1440);   // held: unchanged
    CHECK(same.min_w == 1920 && same.max_w == 3840 && same.min_h == 1080 && same.max_h == 2160);
    const dm::Range none = dm::widen(dm::Range{}, 3828, 2160);   // no range known
    CHECK(dm::in_range(none, 3828, 2160));
    // The search runs once: after widening, every frame of the same size is kept.
    CHECK(dm::keep(true, w, 3828, 2160));
    CHECK(dm::keep(true, w, 3840, 2160));
}
