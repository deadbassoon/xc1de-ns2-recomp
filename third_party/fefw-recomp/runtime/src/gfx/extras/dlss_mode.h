// SPDX-License-Identifier: GPL-3.0-or-later
// The DLSS mode rule of temporal_dlss.cpp without Streamline types, so it can be tested without the SDK (tests/gfx/test_dlss_mode.cpp).
// A mode change re-creates the DLSS feature (slDLSSSetOptions), which costs a frame (~25-35 ms at a 2160p output): the game changes its
// render size per frame (dynamic resolution), so the mode is kept while the input stays in its range and re-chosen only when it leaves it.
#pragma once

#include <cmath>
#include <cstdint>

namespace nxrt::extras::dlss_mode {

// A mode's input sizes for one output (slDLSSGetOptimalSettings: renderWidthMin .. renderWidthMax); max_w 0: no range.
struct Range {
    uint32_t min_w = 0, min_h = 0, max_w = 0, max_h = 0;
};
inline bool in_range(const Range& r, uint32_t w, uint32_t h) {
    return r.max_w && w >= r.min_w && h >= r.min_h && w <= r.max_w && h <= r.max_h;
}

// The current mode stays (no re-create) while the output is the same and the input is in the mode's range. DLAA asked for (dlaa): the mode
// is fixed at the same output for any input, with no search (every input below the output is outside DLAA's output-only range).
inline bool keep(bool same_out, const Range& current, uint32_t in_w, uint32_t in_h, bool dlaa = false) {
    return same_out && (dlaa || in_range(current, in_w, in_h));
}

// A mode the picker may choose: its nominal scale (output / input) and its range at the current output (ok false: none known).
struct Candidate {
    double scale = 1.0;
    Range range;
    bool ok = false;
};
// The new mode: -1 for DLAA (asked for, or the input is as wide as the output: DLAA's range is the output only, so 3828x2160 is not DLAA), else the index of the candidate whose range
// holds the input and whose scale is nearest the actual ratio (a range that holds the input wins over a nearer scale), -1 if none is known.
inline int pick(const Candidate* c, int n, uint32_t out_w, uint32_t in_w, uint32_t in_h, bool dlaa) {
    const double r = static_cast<double>(out_w) / static_cast<double>(in_w ? in_w : 1);
    if (dlaa || in_w >= out_w) return -1;
    int best_i = -1;
    double best = 1e9;
    bool best_holds = false;
    for (int i = 0; i < n; ++i) {
        if (!c[i].ok) continue;
        const bool holds = in_range(c[i].range, in_w, in_h);
        const double d = std::fabs(std::log(r / c[i].scale));
        if ((holds && !best_holds) || (holds == best_holds && d < best)) {
            best = d;
            best_holds = holds;
            best_i = i;
        }
    }
    return best_i;
}

// The one-entry memo of an input the picked mode's range does not hold (a mode that is nearest in scale but stops short of the input, or
// DLAA's output-only range): a later frame at the same output and exactly the same input keeps that mode without searching again (the
// search is 5 slDLSSGetOptimalSettings calls under a watchdog). Any other size searches as before. The range stays the mode's real one.
// One entry: two unheld sizes alternating search on each change, as upstream did; that does not occur at the game's rungs (every rung is
// held by a mode's range at 2160p since the ladder lock fix), and with DLAA asked for keep() never searches.
struct Unheld {
    uint32_t out_w = 0, out_h = 0, in_w = 0, in_h = 0;
    int mode = 0;   // the caller's mode id
    Range range;    // that mode's real range
    bool set = false;
    bool hit(uint32_t ow, uint32_t oh, uint32_t iw, uint32_t ih) const {
        return set && out_w == ow && out_h == oh && in_w == iw && in_h == ih;
    }
};
// After a search: memo the result when its range does not hold the input and the range was known (known: DLAA's output range, or a
// candidate whose optimal settings were known; false when none was, e.g. a transient slDLSSGetOptimalSettings failure: no memo, the
// next frame searches again). Returns true when the entry is new.
inline bool remember(Unheld& u, bool known, uint32_t out_w, uint32_t out_h, uint32_t in_w, uint32_t in_h, int mode, const Range& r) {
    if (!known || in_range(r, in_w, in_h)) return false;
    const bool fresh = !u.hit(out_w, out_h, in_w, in_h) || u.mode != mode;
    u = Unheld{out_w, out_h, in_w, in_h, mode, r, true};
    return fresh;
}

// The out-of-range W line ("input ... is outside the range of mode ..."): once per output size and DLAA request, not per search, so
// alternating unheld sizes do not fill the log.
struct WarnOnce {
    uint32_t out_w = 0, out_h = 0;
    bool dlaa = false, done = false;
    bool should(uint32_t ow, uint32_t oh, bool dlaa_req) {
        if (ow != out_w || oh != out_h || dlaa_req != dlaa) *this = WarnOnce{ow, oh, dlaa_req, false};
        if (done) return false;
        done = true;
        return true;
    }
};

// Presets L / M are the Performance / Ultra Performance models and draw rows of black lines on a ~1:1 input (native 4K). A mode whose range
// reaches ~1:1 (max width within 1 % of the output) can get a native input later in the session without a mode change, so it keeps the
// default preset instead of L / M. No per-frame input test: that would re-create DLSS on every swing of the game's resolution.
inline bool lm_allowed(const Range& mode_range, uint32_t out_w) {
    return mode_range.max_w && static_cast<double>(mode_range.max_w) * 1.01 < static_cast<double>(out_w);
}

}  // namespace nxrt::extras::dlss_mode
