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

// The current mode stays (no re-create) while the output is the same and the input is in the mode's range.
inline bool keep(bool same_out, const Range& current, uint32_t in_w, uint32_t in_h) { return same_out && in_range(current, in_w, in_h); }

// A mode the picker may choose: its nominal scale (output / input) and its range at the current output (ok false: none known).
struct Candidate {
    double scale = 1.0;
    Range range;
    bool ok = false;
};
// The new mode: -1 for DLAA (asked for, or the input is within 1 % of the output's width), else the index of the candidate whose range
// holds the input and whose scale is nearest the actual ratio (a range that holds the input wins over a nearer scale), -1 if none is known.
inline int pick(const Candidate* c, int n, uint32_t out_w, uint32_t in_w, uint32_t in_h, bool dlaa) {
    const double r = static_cast<double>(out_w) / static_cast<double>(in_w ? in_w : 1);
    if (dlaa || r < 1.01) return -1;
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

}  // namespace nxrt::extras::dlss_mode
