// SPDX-License-Identifier: GPL-3.0-or-later
// [nvn] mirror_capture ordering rules (src/gfx/nvn/nvn_capture_order.h), played through a model of one pool page: the CPU writes the
// pool, a capture is taken at each submit call, the replay records each submission (which captured bytes go into the copy, which
// ranges are written back) possibly before the previous one has run, and the GPU runs the submissions in order later. Issue 0011:
// the draw-once gate of vs 1c5c6103b8077dba (the GPU writes 100000.0f into 16 B, the CPU resets them to 0.0f).
#include <cstdint>
#include <cstring>
#include <vector>

#include "nvn_capture_order.h"
#include "test_framework.h"

NXTEST_GROUP(gfx_nvn_capture_order)

namespace co = nxrt::nvn::capord;

namespace {
constexpr uint64_t kPage = 4096;
constexpr uint32_t kSet = 0x47c35000u;   // 100000.0f
constexpr uint64_t kGate = 0xb00;        // the gate's 16 B on its page (run E: 0x2144f81b00)
constexpr uint64_t kOther = 0x200;       // a per-frame CPU word on the same page

struct Pool {};

enum class Rule {
    Ordered,        // write-back + in-flight exclusion (nvn_capture_order.h, [nvn] mirror_gfx_wb_shaders)
    CopyOnly,       // no write-back ([nvn] mirror_gfx_storage_writeback = 0 before issue 0011)
    WbNoExclusion,  // write-back without the exclusion (the reviewed 0edca7e, [nvn] mirror_gfx_wb_small_bytes)
};

struct Sim {
    Pool pool;
    std::vector<uint8_t> guest = std::vector<uint8_t>(kPage);    // the pool: what the CPU sees
    std::vector<uint8_t> mirror = std::vector<uint8_t>(kPage);   // the device-local copy: what the GPU sees
    bool dirty = false;           // the page's write tracking
    uint64_t completed = 0, recorded = 0;
    std::vector<co::Write<Pool>> in_flight, wb;
    struct Capture { uint64_t done = 0; bool has = false; std::vector<uint8_t> bytes; };
    struct GpuWrite { uint64_t lo, hi; uint32_t value; };
    struct Sub {
        std::vector<co::Span> copy;   // captured bytes copied into the copy at its start
        Capture cap;
        std::vector<GpuWrite> writes;
        std::vector<co::Span> back;   // written back at its end
    };
    std::vector<Sub> subs;   // index = serial - 1
    Sub* rec = nullptr;
    Rule rule = Rule::Ordered;

    void cpu_write(uint64_t off, uint32_t v) {
        std::memcpy(guest.data() + off, &v, 4);
        dirty = true;
    }
    uint32_t cpu_read(uint64_t off) const { uint32_t v; std::memcpy(&v, guest.data() + off, 4); return v; }
    uint32_t gpu_read(uint64_t off) const { uint32_t v; std::memcpy(&v, mirror.data() + off, 4); return v; }
    // The game's submit call: the written page's bytes and the last complete submission (mirror_capture_take).
    Capture take() {
        Capture c{completed, dirty, {}};
        if (dirty) c.bytes = guest;
        dirty = false;
        return c;
    }
    // The replay starts a submission (mirror_capture_begin).
    void begin(const Capture& c) {
        subs.push_back({});
        rec = &subs.back();
        ++recorded;
        rec->cap = c;
        if (c.has) {
            std::vector<co::Span> excl;
            co::excluded(in_flight, &pool, c.done, excl);
            co::copy_spans(0, kPage, excl, rec->copy);
        }
        co::prune(in_flight, std::min(c.done, completed));
    }
    // A draw that writes [lo, hi) (mirror_capture_bind with write = rule's choice).
    void gpu_write(uint64_t lo, uint64_t hi, uint32_t v) {
        rec->writes.push_back({lo, hi, v});
        if (rule == Rule::Ordered) co::note_write(wb, in_flight, &pool, lo, hi, recorded);
        else if (rule == Rule::WbNoExclusion && !co::wb_covers(wb, &pool, lo, hi)) wb.push_back({&pool, lo, hi, recorded});
    }
    void end() {   // mirror_capture_end
        for (const auto& w : wb) rec->back.emplace_back(w.lo, w.hi);
        wb.clear();
        rec = nullptr;
    }
    // The GPU runs the next recorded submission.
    void run_next() {
        Sub& s = subs[completed];
        for (const co::Span& sp : s.copy) std::memcpy(mirror.data() + sp.first, s.cap.bytes.data() + sp.first, sp.second - sp.first);
        for (const GpuWrite& w : s.writes)
            for (uint64_t o = w.lo; o < w.hi; o += 4) std::memcpy(mirror.data() + o, &w.value, 4);
        for (const co::Span& sp : s.back) std::memcpy(guest.data() + sp.first, mirror.data() + sp.first, sp.second - sp.first);
        ++completed;
    }
    // One frame of the gate: a submission that sets it.
    void submit_set() {
        begin(take());
        gpu_write(kGate, kGate + 16, kSet);
        end();
    }
    void submit_plain() {
        begin(take());
        end();
    }
    void run_all() { while (completed < recorded) run_next(); }
};
}  // namespace

NXTEST(the_gpu_set_reaches_the_cpu) {
    // Issue 0011: with the copy-only rule the game never sees the GPU's set (the save-slot pictures stayed black).
    Sim a;
    a.submit_set();
    a.run_all();
    CHECK_EQ(a.cpu_read(kGate), kSet);
    CHECK_EQ(a.gpu_read(kGate), kSet);

    Sim b;
    b.rule = Rule::CopyOnly;
    b.submit_set();
    b.run_all();
    CHECK_EQ(b.cpu_read(kGate), 0u);   // the CPU's view keeps 0.0f
}

NXTEST(a_capture_taken_in_flight_does_not_undo_the_gpu_set) {
    // Review finding 2: the CPU writes another word of the gate's page while the setting submission is in flight; the next capture
    // copies the whole page. The gate's bytes in it predate the write-back, so the exclusion leaves them out.
    Sim s;
    s.submit_set();                 // 1: sets the gate, not run yet
    s.cpu_write(kOther, 7);         // the next frame's CPU word on the same page
    s.submit_plain();               // 2: captured while 1 is in flight
    s.run_all();
    CHECK_EQ(s.gpu_read(kGate), kSet);   // still set for submission 2's draws
    CHECK_EQ(s.gpu_read(kOther), 7u);    // the CPU's word did get in
    CHECK_EQ(s.cpu_read(kGate), kSet);

    Sim old;                        // 0edca7e: written back but not excluded -> the stale 0 goes back over the set (draw-always)
    old.rule = Rule::WbNoExclusion;
    old.submit_set();
    old.cpu_write(kOther, 7);
    old.submit_plain();
    old.run_all();
    CHECK_EQ(old.gpu_read(kGate), 0u);
}

NXTEST(a_reset_after_the_set_completed_reaches_the_gpu) {
    // Review finding 1, the game's order: it resets the gate after waiting for the submission that set it (its fence; nvnSyncWait
    // waits for the real serial, and the write-back is recorded before the serial signals).
    Sim s;
    s.submit_set();
    s.run_all();
    CHECK_EQ(s.cpu_read(kGate), kSet);
    s.cpu_write(kGate, 0);          // reset: draw again
    s.submit_set();                 // 2: draws with the reset gate, then sets it
    CHECK_EQ(s.subs[1].copy.size(), size_t{1});   // nothing excluded: 1 was complete at the capture
    s.run_next();                   // 2's start copies the reset in ...
    CHECK_EQ(s.cpu_read(kGate), kSet);            // ... and its end writes its own set back
    s.cpu_write(kGate, 0);
    s.submit_plain();               // 3
    s.run_all();
    CHECK_EQ(s.gpu_read(kGate), 0u);
    CHECK_EQ(s.cpu_read(kGate), 0u);   // no late write-back over the reset: the last setter (2) was complete before it
}

NXTEST(a_reset_racing_an_in_flight_set_is_ordered_before_it_in_both_views) {
    // Review finding 1, the racing order: the CPU resets while the submission that sets the gate is still in flight (a race on the
    // console too: its GPU may set after the CPU's write). The rule orders the reset before the set, in the pool and in the copy alike,
    // so the two views never disagree; a later reset (after the set completed) works again.
    Sim s;
    s.submit_set();                 // 1, in flight
    s.cpu_write(kGate, 0);          // reset racing 1
    s.submit_plain();               // 2: captured while 1 is in flight
    s.run_all();
    CHECK_EQ(s.gpu_read(kGate), kSet);
    CHECK_EQ(s.cpu_read(kGate), kSet);
    s.cpu_write(kOther, 1);         // any later capture of the page agrees with the copy
    s.submit_plain();
    s.run_all();
    CHECK_EQ(s.gpu_read(kGate), kSet);
    s.cpu_write(kGate, 0);          // the next reset, after 1 completed
    s.submit_plain();
    s.run_all();
    CHECK_EQ(s.gpu_read(kGate), 0u);
    CHECK_EQ(s.cpu_read(kGate), 0u);

    Sim old;                        // 0edca7e: the copy takes the reset but the pool gets the late write-back: the views split ...
    old.rule = Rule::WbNoExclusion;
    old.submit_set();
    old.cpu_write(kGate, 0);
    old.submit_plain();
    old.run_all();
    CHECK_EQ(old.gpu_read(kGate), 0u);
    CHECK_EQ(old.cpu_read(kGate), kSet);
    old.cpu_write(kOther, 1);       // ... and the next capture of the page puts the clobbered set over the reset: the gate sticks
    old.submit_plain();
    old.run_all();
    CHECK_EQ(old.gpu_read(kGate), kSet);
}

NXTEST(a_write_inside_a_covered_range_keeps_its_exclusion) {
    // Review finding 3: the dedup must only skip a range whose cover also excludes it. note_write puts every entry in both lists.
    Pool p;
    std::vector<co::Write<Pool>> wb, in_flight;
    CHECK(co::note_write(wb, in_flight, &p, 0x1b00, 0x1b40, 5));
    CHECK(!co::note_write(wb, in_flight, &p, 0x1b10, 0x1b20, 5));   // covered: nothing added ...
    std::vector<co::Span> excl, spans;
    co::excluded(in_flight, &p, 4, excl);                             // ... and still excluded through the cover
    co::copy_spans(0x1b00, 0x1c00, excl, spans);
    CHECK_EQ(spans.size(), size_t{1});
    CHECK_EQ(spans[0].first, uint64_t{0x1b40});
    for (const auto& w : wb) {
        bool found = false;
        for (const auto& x : in_flight) found |= x.m == w.m && x.lo == w.lo && x.hi == w.hi && x.serial == w.serial;
        CHECK(found);
    }
    co::excluded(in_flight, &p, 5, excl);                             // complete: nothing left out
    CHECK(excl.empty());
    co::prune(in_flight, 5);
    CHECK(in_flight.empty());
}

NXTEST(copy_spans_cut_overlapping_exclusions) {
    std::vector<co::Span> excl{{0x10, 0x30}, {0x20, 0x40}, {0x80, 0x90}, {0x200, 0x300}}, spans;
    CHECK_EQ(co::copy_spans(0, 0x100, excl, spans), uint64_t{0x40});
    CHECK_EQ(spans.size(), size_t{3});
    CHECK_EQ(spans[0].first, uint64_t{0});
    CHECK_EQ(spans[0].second, uint64_t{0x10});
    CHECK_EQ(spans[1].first, uint64_t{0x40});
    CHECK_EQ(spans[1].second, uint64_t{0x80});
    CHECK_EQ(spans[2].first, uint64_t{0x90});
    CHECK_EQ(spans[2].second, uint64_t{0x100});
    CHECK_EQ(co::copy_spans(0x10, 0x40, excl, spans), uint64_t{0x30});
    CHECK(spans.empty());
}

NXTEST(only_listed_graphics_shaders_are_written_back) {
    const std::string list = "1c5c6103b8077dba";
    CHECK(co::shader_listed(list, "1c5c6103b8077dba"));
    CHECK(co::shader_listed("e8d2e97fefaacd4b 1c5c6103b8077dba;ffff", "1c5c6103b8077dba"));
    CHECK(!co::shader_listed("01c5c6103b8077dba", "1c5c6103b8077dba"));   // part of a longer word
    CHECK(!co::shader_listed(list, "1c5c6103b8077db"));
    CHECK(!co::shader_listed("", "1c5c6103b8077dba"));
    CHECK(!co::shader_listed(list, ""));
    using SW = co::StorageWrite;
    CHECK(co::storage_write(false, false, false, true) == SW::None);
    CHECK(co::storage_write(true, true, false, false) == SW::WriteBack);    // compute
    CHECK(co::storage_write(true, false, true, false) == SW::WriteBack);    // mirror_gfx_storage_writeback = 1
    CHECK(co::storage_write(true, false, false, false) == SW::CopyOnly);    // XC1DE NS2's particles
    CHECK(co::storage_write(true, false, false, true) == SW::WriteBack);    // the gate
}
