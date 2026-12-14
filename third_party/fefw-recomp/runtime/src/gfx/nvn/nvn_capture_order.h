// SPDX-License-Identifier: GPL-3.0-or-later
// [nvn] mirror_capture: the ordering rules between the CPU's writes (copied into a pool's device-local copy at the start of each
// submission) and the GPU's writes (made in the copy, written back to the pool at the end of their submission). Pure functions, used by
// nvn_gpu_pool.cpp and nvn_replay.cpp, so tests/gfx/test_nvn_capture_order.cpp can play the races against the real rules.
//
// The rules, per pool byte range a submission N writes (a "write binding"):
//  - write-back: the copy's bytes of the range go back to the pool at the end of N, before N's serial signals (a game that waits for N
//    sees them, as on the console);
//  - in-flight exclusion: a capture taken while N was not yet complete (its `done` < N) leaves the range out of what it copies into
//    the copy, because the pool does not hold N's bytes yet. The CPU bytes left out are bytes the CPU wrote while N ran (that range of
//    the pool is then overwritten by N's write-back as well): such a CPU write is ordered before N's GPU write in both views, which is
//    one of the orders the console's own GPU can produce for a write racing an in-flight submission, and the two views stay equal.
//  - a range the GPU writes but that is not written back (graphics stages with [nvn] mirror_gfx_storage_writeback = 0) has neither: the
//    pool keeps the CPU's bytes and the next capture of its page puts them over what the GPU wrote.
#pragma once

#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace nxrt::nvn::capord {

using Span = std::pair<uint64_t, uint64_t>;   // [first, second) pool offsets

template <class M>
struct Write {
    M* m;                  // the pool's copy
    uint64_t lo, hi;       // pool offsets [lo, hi) the GPU writes in the copy
    uint64_t serial;       // the submission that writes them
};

// The ranges of `m` a capture taken when `done` was the last complete submission must leave out: the writes of later submissions.
// Sorted by start; they may overlap.
template <class M>
void excluded(const std::vector<Write<M>>& in_flight, const M* m, uint64_t done, std::vector<Span>& out) {
    out.clear();
    for (const Write<M>& w : in_flight)
        if (w.m == m && w.serial > done) out.emplace_back(w.lo, w.hi);
    std::sort(out.begin(), out.end());
}

// The parts of the captured bytes [lo, hi) that are copied into the copy: [lo, hi) without `excl` (sorted by start, may overlap).
// Returns the number of bytes left out.
inline uint64_t copy_spans(uint64_t lo, uint64_t hi, const std::vector<Span>& excl, std::vector<Span>& spans) {
    spans.clear();
    uint64_t left_out = 0;
    uint64_t a = lo;
    for (const Span& e : excl) {
        if (e.second <= a || e.first >= hi) continue;
        if (e.first > a) spans.emplace_back(a, e.first);
        left_out += std::min(e.second, hi) - std::max(e.first, a);
        a = std::max(a, e.second);
        if (a >= hi) break;
    }
    if (a < hi) spans.emplace_back(a, hi);
    return left_out;
}

// Writes whose submission is complete (serial <= done) no longer exclude anything: their write-back is in the pool.
template <class M>
void prune(std::vector<Write<M>>& in_flight, uint64_t done) {
    in_flight.erase(std::remove_if(in_flight.begin(), in_flight.end(), [done](const Write<M>& w) { return w.serial <= done; }),
                    in_flight.end());
}

// Draws bind the same ranges again and again: a write whose range one of the submission's last `look` write-back entries already
// covers adds nothing. Every entry of `wb` must also be in the in-flight list (the caller adds both or neither), so a covered range
// keeps its exclusion through the entry that covers it.
template <class M>
bool wb_covers(const std::vector<Write<M>>& wb, const M* m, uint64_t lo, uint64_t hi, size_t look = 32) {
    for (size_t i = wb.size(), k = 0; i-- > 0 && k < look; ++k)
        if (wb[i].m == m && wb[i].lo <= lo && wb[i].hi >= hi) return true;
    return false;
}

// A write binding [lo, hi) of submission `serial`: written back at the submission's end (wb) and excluded from captures taken before
// it completes (in_flight). Both lists get the entry, or neither (a covered range). False: covered, nothing added.
template <class M>
bool note_write(std::vector<Write<M>>& wb, std::vector<Write<M>>& in_flight, M* m, uint64_t lo, uint64_t hi, uint64_t serial) {
    if (wb_covers(wb, m, lo, hi)) return false;
    wb.push_back({m, lo, hi, serial});
    in_flight.push_back({m, lo, hi, serial});
    return true;
}

// `hash` (16 hex digits) is in `list` ([nvn] mirror_gfx_wb_shaders: hashes separated by anything that is not a hex digit).
inline bool shader_listed(const std::string& list, const std::string& hash) {
    if (hash.empty() || list.empty()) return false;
    auto hex = [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); };
    for (size_t p = list.find(hash); p != std::string::npos; p = list.find(hash, p + 1)) {
        const size_t e = p + hash.size();
        if ((p == 0 || !hex(list[p - 1])) && (e == list.size() || !hex(list[e]))) return true;
    }
    return false;
}

// How a storage binding the stage may write goes through the copy.
enum class StorageWrite {
    None,        // read only
    WriteBack,   // write-back + in-flight exclusion
    CopyOnly,    // the GPU's bytes stay in the copy (graphics stages with [nvn] mirror_gfx_storage_writeback = 0)
};
// gpu_written: the stage may write the binding; compute: a compute stage; gfx_wb: [nvn] mirror_gfx_storage_writeback; listed: the
// stage's shader is in [nvn] mirror_gfx_wb_shaders (a graphics shader whose storage writes the CPU must see, issue 0011).
inline StorageWrite storage_write(bool gpu_written, bool compute, bool gfx_wb, bool listed) {
    if (!gpu_written) return StorageWrite::None;
    return compute || gfx_wb || listed ? StorageWrite::WriteBack : StorageWrite::CopyOnly;
}

}  // namespace nxrt::nvn::capord
