// SPDX-License-Identifier: GPL-3.0-or-later
// The counters of [nvn] replay_stats (src/gfx/nvn/nvn_replay_stats.h, issue 0052).
#include "nvn_replay_stats.h"
#include "test_framework.h"

NXTEST_GROUP(gfx_nvn_replay_stats)

using namespace nxrt::nvn;

NXTEST(set_log_same_key_per_layout) {
    RsSetLog s;
    s.note(1, 100, false);   // first build of layout 1: nothing to compare, counts as changed
    s.note(1, 100, true);    // same inputs again, set cache hit
    s.note(2, 100, false);   // another layout has its own last key
    s.note(1, 101, false);   // inputs changed
    s.note(1, 101, true);
    s.note(1, 100, true);    // back to an older key: changed against the LAST one
    CHECK_EQ(s.hit_same, 2u);
    CHECK_EQ(s.hit_diff, 1u);
    CHECK_EQ(s.miss_same, 0u);
    CHECK_EQ(s.miss_diff, 3u);
    CHECK_EQ(s.total(), 6u);
    s.clear_counts();
    s.note(1, 100, true);                         // `last` survives the period
    CHECK_EQ(s.hit_same, 1u);
}

NXTEST(pass_log_closers_and_sizes) {
    RsPassLog p;
    p.begin(kPrTargets); p.begin(kPrTargets); p.begin(kPrClosed);
    p.end("a", 10, true, 1);
    p.end("a", 10, true, 5);
    p.end("b", 20, false, 0);
    p.end("a", 10, false, 40);     // same line, other kind: a separate row
    CHECK_EQ(p.begun, 3u);
    CHECK_EQ(p.ended, 4u);
    CHECK_EQ(p.reason[kPrTargets], 2u);
    CHECK_EQ(p.used, 3);
    CHECK_EQ(p.closers[0].n, 2u);
    CHECK_EQ(p.closers[0].draws, 6u);
    CHECK_EQ(p.size_hist[0], 1u);
    CHECK_EQ(p.size_hist[1], 1u);
    CHECK_EQ(p.size_hist[3], 1u);
    CHECK_EQ(p.size_hist[4], 1u);
    CHECK_EQ(p.top(0), 0);
    CHECK_EQ(p.top(1u), 1);
}

// Issue 0058: a barrier is dropped (the pass goes on) only when the open pass has nothing a barrier could order.
NXTEST(barrier_in_pass_keeps_only_attachment_only_passes) {
    CHECK_EQ(barrier_in_pass(false, false, false, false), kRbKept);      // draws wrote their attachments only, none of them samplable in place
    CHECK_EQ(barrier_in_pass(true, false, false, false), kRbUnsafe);     // a draw wrote a storage buffer / image or streamed out
    CHECK_EQ(barrier_in_pass(true, true, true, false), kRbUnsafe);
    CHECK_EQ(barrier_in_pass(false, true, false, false), kRbLayout);     // an attachment of the pass is in a general or feedback-loop layout
    CHECK_EQ(barrier_in_pass(false, false, true, false), kRbLayout);     // an earlier pass left such an image without a barrier
    CHECK_EQ(barrier_in_pass(false, false, false, true), kRbReports);  // a query report waits for its copy: the barrier must flush it
}
