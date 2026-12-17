// SPDX-License-Identifier: GPL-3.0-or-later
// Counting helpers of [nvn] replay_stats (issue 0052): why render passes start and end, and which descriptor-set builds repeat the
// previous one of their layout. Pure data, no Vulkan: the replay feeds it, the unit test (tests/gfx/test_nvn_replay_stats.cpp) checks it.
#pragma once
#include <cstdint>
#include <cstring>
#include <unordered_map>

namespace nxrt::nvn {

// Why ensure_pass started a pass: the first of these that differs from the open pass (kClosed: no pass was open; who closed it is in
// the closer table).
enum RsPassReason : int { kPrClosed, kPrTargets, kPrDepthRo, kPrDepthGeneral, kPrColorGeneral, kPrColorFeedback, kPrExtent, kPrN };
inline const char* rs_pass_reason_name(int r) {
    static const char* const n[kPrN] = {"none open", "targets", "depth read-only", "depth general", "color general", "color feedback", "extent"};
    return r >= 0 && r < kPrN ? n[r] : "?";
}

// What an NVN barrier met (issue 0058). kRbKept: an open pass that went on; the others ended it or found none.
enum RsBarrier : int { kRbClosed, kRbKept, kRbUnsafe, kRbLayout, kRbFeedback, kRbReports, kRbN };
inline const char* rs_barrier_name(int b) {
    static const char* const n[kRbN] = {"no pass open", "pass kept", "pass ended: its draws wrote memory", "pass ended: general-layout attachment",
                                        "pass ended: feedback attachment", "pass ended: query reports pending"};
    return b >= 0 && b < kRbN ? n[b] : "?";
}

// [nvn] barrier_keeps_pass (issue 0058): may an NVN barrier that arrives while a render pass is open be dropped, so the pass goes on?
// A barrier orders what was written before it against what reads after it. Inside one pass that is nothing when
//  - no draw of the pass wrote memory other than its attachments (no storage buffer or image, no stream-out): `unsafe`;
//  - no attachment of the pass can be sampled while it is attached (general or feedback-loop layout): `own_shared`;
//  - no image an earlier pass wrote without a barrier is in such a layout either (it could be sampled next without the layout change
//    that would carry the dependency): `pending_shared`.
// Then every later read of what the pass wrote goes through a pass end or a layout change, and those carry the barrier. Vulkan has no
// valid barrier for the other cases inside vkCmdBeginRendering (VUID-vkCmdPipelineBarrier2-None-09553), so they end the pass.
//  - no query report waits for its copy (`reports`): under mirror_capture the report's memory is only written by the copy, and a later
//    draw may read it through a texture or image binding that no overlap check looks at; the barrier flushes them, so it ends the pass.
inline RsBarrier barrier_in_pass(bool unsafe, bool own_shared, bool pending_shared, bool reports) {
    if (reports) return kRbReports;
    return unsafe ? kRbUnsafe : (own_shared || pending_shared) ? kRbLayout : kRbKept;
}

struct RsPassLog {
    struct Closer { const char* fn = nullptr; uint32_t line = 0; bool to_pass = false; uint64_t n = 0, draws = 0; };
    static constexpr int kMaxClosers = 64;
    Closer closers[kMaxClosers];
    int used = 0;
    uint64_t closers_lost = 0;            // closers beyond the table (should stay 0)
    uint64_t begun = 0, ended = 0;
    uint64_t reason[kPrN] = {};
    uint64_t size_hist[5] = {};           // passes by draw count: 0, 1, 2-3, 4-15, 16+
    uint64_t barrier[kRbN] = {};          // NVN barriers by what they met (issue 0058)
    uint64_t barrier_owed_paid = 0;       // kept barriers emitted later, before a draw that writes memory (issue 0073)
    uint64_t occ_in_pass = 0, occ_outside = 0;   // occlusion-counter windows: query inside the pass of their one draw / outside any pass

    void begin(RsPassReason r) { ++begun; ++reason[r]; }
    void end(const char* fn, uint32_t line, bool to_pass, uint64_t draws) {
        ++ended;
        ++size_hist[draws == 0 ? 0 : draws == 1 ? 1 : draws < 4 ? 2 : draws < 16 ? 3 : 4];
        for (int i = 0; i < used; ++i) {
            Closer& c = closers[i];
            if (c.line == line && c.to_pass == to_pass && (c.fn == fn || (c.fn && fn && !std::strcmp(c.fn, fn)))) { ++c.n; c.draws += draws; return; }
        }
        if (used >= kMaxClosers) { ++closers_lost; return; }
        closers[used++] = {fn, line, to_pass, 1, draws};
    }
    // The index of the closer with the most passes among those not yet taken (taken: bit mask), or -1.
    int top(uint64_t taken) const {
        int best = -1;
        for (int i = 0; i < used && i < 64; ++i)
            if (!(taken >> i & 1u) && (best < 0 || closers[i].n > closers[best].n)) best = i;
        return best;
    }
};

// Descriptor-set builds against the last build of the same layout. A build whose key equals the previous one of its layout had inputs that
// did not change: the resolving and hashing of its bindings could have been skipped (0047 item 7). hit: the set cache had the key.
struct RsSetLog {
    std::unordered_map<uintptr_t, uint64_t> last;
    uint64_t hit_same = 0, hit_diff = 0, miss_same = 0, miss_diff = 0;
    void note(uintptr_t layout, uint64_t key, bool hit) {
        auto it = last.find(layout);
        const bool same = it != last.end() && it->second == key;
        if (it == last.end()) last.emplace(layout, key); else it->second = key;
        (hit ? (same ? hit_same : hit_diff) : (same ? miss_same : miss_diff))++;
    }
    uint64_t total() const { return hit_same + hit_diff + miss_same + miss_diff; }
    void clear_counts() { hit_same = hit_diff = miss_same = miss_diff = 0; }   // `last` stays: the next period compares with it
};

}  // namespace nxrt::nvn
