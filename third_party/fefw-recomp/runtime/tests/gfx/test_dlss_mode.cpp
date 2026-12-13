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

// What a sequence of input sizes at a fixed output does through keep() / Unheld / pick() / remember(), as temporal_dlss.cpp plays it.
struct Run {
    int recreates = 0;   // mode changes after the first choice
    int searches = 0;    // candidate searches (each a round of slDLSSGetOptimalSettings calls under a watchdog)
    int warnings = 0;    // out-of-range W lines
};
Run play(const std::vector<Size>& inputs, uint32_t out_w, uint32_t out_h, const std::vector<dm::Candidate>& c, bool dlaa = false) {
    Run run;
    int mode = -2;   // -2: none yet, -1: DLAA
    dm::Range cur;
    dm::Unheld unheld;
    dm::WarnOnce warn;
    bool have_out = false;
    for (const Size& in : inputs) {
        if (dm::keep(have_out, cur, in.w, in.h, dlaa)) continue;
        const bool memo = have_out && unheld.hit(out_w, out_h, in.w, in.h);
        if (memo && unheld.mode == mode) continue;
        int m;
        dm::Range rg;
        if (memo) {
            m = unheld.mode;
            rg = unheld.range;
        } else {
            const bool upscale = !dlaa && in.w < out_w;
            if (upscale) ++run.searches;
            m = dm::pick(c.data(), upscale ? static_cast<int>(c.size()) : 0, out_w, in.w, in.h, dlaa);
            rg = m >= 0 ? c[static_cast<size_t>(m)].range : dm::Range{out_w, out_h, out_w, out_h};
            dm::remember(unheld, !upscale || m >= 0, out_w, out_h, in.w, in.h, m, rg);
        }
        if (!dm::in_range(rg, in.w, in.h) && warn.should(out_w, out_h, dlaa)) ++run.warnings;
        if (mode != -2 && m != mode) ++run.recreates;
        mode = m;
        cur = rg;
        have_out = true;
    }
    return run;
}
int recreates(const std::vector<Size>& inputs, uint32_t out_w, uint32_t out_h) { return play(inputs, out_w, out_h, candidates_2160p()).recreates; }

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
    std::vector<Size> from_632 = seq;
    from_632.insert(from_632.begin(), Size{3828, 2160});
    CHECK(recreates(from_632, 3840, 2160) == 0);
    // Starting on the 960x540 rung: Performance holds every locked rung.
    std::vector<Size> from_540 = seq;
    from_540.insert(from_540.begin(), Size{1920, 1080});
    CHECK(recreates(from_540, 3840, 2160) == 0);
    // The two rungs the review named, alternating, from either start.
    std::vector<Size> alt;
    for (int i = 0; i < 50; ++i) {
        alt.push_back({3828, 2160});
        alt.push_back({1920, 1080});
    }
    CHECK(recreates(alt, 3840, 2160) <= 1);
    alt.insert(alt.begin(), Size{1920, 1080});
    CHECK(recreates(alt, 3840, 2160) <= 1);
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

// A nearest-scale pick whose range stops short of the input: the same size again keeps the mode without a search, another size searches.
NXTEST(unheld_input_is_memoed_for_the_same_size_only) {
    auto c = candidates_2160p();
    for (auto& k : c) k.range = dm::Range{1920, 1080, 2560, 1440};   // no range reaches 3000x1700
    const int n = static_cast<int>(c.size());
    dm::Unheld u;
    const int m = dm::pick(c.data(), n, 3840, 3000, 1700, false);
    CHECK(m >= 0);
    CHECK(!dm::in_range(c[static_cast<size_t>(m)].range, 3000, 1700));
    CHECK(dm::remember(u, true, 3840, 2160, 3000, 1700, m, c[static_cast<size_t>(m)].range));    // new entry: logged once
    CHECK(!dm::remember(u, true, 3840, 2160, 3000, 1700, m, c[static_cast<size_t>(m)].range));   // the same entry: not again
    CHECK(u.hit(3840, 2160, 3000, 1700));
    CHECK(u.range.max_w == 2560 && u.range.max_h == 1440);   // the real range, not stretched over the input
    CHECK(!u.hit(3840, 2160, 3000, 1701));
    CHECK(!u.hit(2560, 1440, 3000, 1700));   // another output
    // A held input is never memoed.
    dm::Unheld h;
    CHECK(!dm::remember(h, true, 3840, 2160, 2000, 1100, m, c[static_cast<size_t>(m)].range));
    CHECK(!h.set);

    std::vector<Size> same(20, Size{3000, 1700});
    CHECK_EQ(play(same, 3840, 2160, c).searches, 1);
    std::vector<Size> other = same;
    other.push_back({3000, 1702});
    CHECK_EQ(play(other, 3840, 2160, c).searches, 2);
    // Two unheld sizes alternating: one entry, so each change searches (as upstream); the mode does not change.
    std::vector<Size> two;
    for (int i = 0; i < 10; ++i) {
        two.push_back({3000, 1700});
        two.push_back({3000, 1702});
    }
    const Run r = play(two, 3840, 2160, c);
    CHECK_EQ(r.searches, 20);
    CHECK_EQ(r.recreates, 0);
    CHECK_EQ(r.warnings, 1);   // the W line once for the output, not per search
}

// No candidate's optimal settings known (a transient slDLSSGetOptimalSettings failure): nothing is memoed, every frame searches again.
NXTEST(unheld_input_not_memoed_when_no_range_is_known) {
    auto c = candidates_2160p();
    for (auto& k : c) k.ok = false;
    dm::Unheld u;
    CHECK(!dm::remember(u, false, 3840, 2160, 1920, 1080, -1, dm::Range{3840, 2160, 3840, 2160}));
    CHECK(!u.set);
    std::vector<Size> same(10, Size{1920, 1080});
    CHECK_EQ(play(same, 3840, 2160, c).searches, 10);
    // Once the settings are known again, the search finds a range that holds the input.
    std::vector<Size> back(10, Size{1920, 1080});
    CHECK_EQ(play(back, 3840, 2160, candidates_2160p()).searches, 1);
}

// DLAA's range is the output only and is always known: an input as wide as the output but taller (3840x2167) is memoed as DLAA.
NXTEST(unheld_dlaa_input_is_memoed) {
    std::vector<Size> same(10, Size{3840, 2167});
    const Run r = play(same, 3840, 2160, candidates_2160p());
    CHECK_EQ(r.searches, 0);   // DLAA needs no candidates
    CHECK_EQ(r.recreates, 0);
    CHECK_EQ(r.warnings, 1);
}

// DLAA asked for (render quality DLAA): the mode is fixed; the game's 3828x2160 / 1920x1080 swing, both below the output and so outside
// DLAA's range, neither searches nor re-creates, and the out-of-range line is logged once.
NXTEST(dlaa_requested_never_searches) {
    std::vector<Size> alt;
    for (int i = 0; i < 50; ++i) {
        alt.push_back({3828, 2160});
        alt.push_back({1920, 1080});
    }
    const Run r = play(alt, 3840, 2160, candidates_2160p(), true);
    CHECK_EQ(r.searches, 0);
    CHECK_EQ(r.recreates, 0);
    CHECK_EQ(r.warnings, 1);
    CHECK(dm::keep(true, dm::Range{}, 1920, 1080, true));
    CHECK(!dm::keep(false, dm::Range{}, 1920, 1080, true));   // another output: chosen again
}

NXTEST(out_of_range_line_once_per_output_and_dlaa_request) {
    dm::WarnOnce w;
    CHECK(w.should(3840, 2160, false));
    CHECK(!w.should(3840, 2160, false));
    CHECK(w.should(2560, 1440, false));   // another output
    CHECK(!w.should(2560, 1440, false));
    CHECK(w.should(2560, 1440, true));    // DLAA request changed
    CHECK(!w.should(2560, 1440, true));
}
