// SPDX-License-Identifier: GPL-3.0-or-later
// No-game test of the heap probe's table decoding and peak bookkeeping (features/mem_partitions_rules.h, issue 0066).
// cmake --build <build> --target xc1de_mem_partitions_test, then ctest -R xc1de_mem_partitions.
#include "features/mem_partitions_rules.h"

#include <cstdio>
#include <cstring>
#include <map>

namespace {
int g_failed = 0;
#define CHECK(e) do { if (!(e)) { std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #e); ++g_failed; } } while (0)

using namespace xc1de_mem::rules;

// A fake guest: byte-addressed sparse memory; a read of any unwritten byte fails.
struct Mem {
    std::map<uint64_t, uint8_t> b;
    template <class T> void put(uint64_t a, T v) { for (size_t i = 0; i < sizeof v; ++i) b[a + i] = (reinterpret_cast<uint8_t *>(&v))[i]; }
    bool operator()(uint64_t a, void *p, size_t n) const {
        for (size_t i = 0; i < n; ++i) { auto it = b.find(a + i); if (it == b.end()) return false; static_cast<uint8_t *>(p)[i] = it->second; }
        return true;
    }
};

constexpr uint64_t M = 0x7100000000ull, T = 0x5000000000ull, MiB = 1ull << 20;

// Heap index i: type 1 (mstate at MS) or type 3.
void entry(Mem &m, int i, int type, uint64_t size, uint64_t f, uint64_t parent, uint64_t count = 3) {
    const uint64_t e = T + i * kEntrySize, obj = 0x6000000000ull + i * 0x100, ms = obj + 0x80;
    uint32_t bits = 0;
    Mem &mm = m;
    uint64_t w = T + kBitmap + (i / 32) * 4;
    if (!mm(w, &bits, 4)) bits = 0;
    mm.put<uint32_t>(w, bits | (1u << (i % 32)));
    m.put<uint64_t>(e + 0x30, obj); m.put<uint64_t>(e + 0x38, 0x1000 * (i + 1)); m.put<uint64_t>(e + 0x40, size);
    m.put<uint64_t>(e + 0x48, count); m.put<uint64_t>(e + 0xb8, parent);
    m.put<uint64_t>(obj, M + (type == 1 ? kVtType1 : kVtType3));
    if (type == 1) { m.put<uint64_t>(obj + 0x30, ms); m.put<uint64_t>(ms + kMsTopsize, f); m.put<uint64_t>(ms + kMsMagic, 0x520e9848); }
    else m.put<uint64_t>(obj + 0x30, f);
}

Mem base() {
    Mem m;
    m.put<uint64_t>(M + kTablePtr, T);
    m.put<uint64_t>(M + kMparamsMagic, 0x520e9848);
    for (uint64_t w = 0; w < kMaxHeaps / 32; ++w) m.put<uint32_t>(T + kBitmap + w * 4, 0);
    return m;
}

void decodes() {
    Mem m = base();
    entry(m, 0, 1, 100 * MiB, 40 * MiB, 0);       // type 1: topsize 40 -> used 60
    entry(m, 33, 3, 0, 5 * MiB, 1);               // type 3 in the second bitmap word, size 0 (no budget)
    entry(m, 5, 1, 10 * MiB, 99 * MiB, 0);        // topsize > size: garbage, used not trusted
    auto hs = read_heaps(m, M);
    CHECK(hs.size() == 3);
    CHECK(hs[0].handle == 1 && hs[0].type == 1 && hs[0].used_ok && hs[0].used == 60 * MiB && hs[0].size == 100 * MiB);
    CHECK(hs[1].handle == 6 && !hs[1].used_ok);
    CHECK(hs[2].handle == 34 && hs[2].type == 3 && hs[2].used == 5 * MiB && hs[2].parent == 1 && hs[2].count == 3);
}

void bad_magic_and_missing_table() {
    Mem m = base();
    entry(m, 0, 1, 100 * MiB, 40 * MiB, 0);
    m.put<uint64_t>(0x6000000000ull + 0x80 + kMsMagic, 0xdead);
    auto hs = read_heaps(m, M);
    CHECK(hs.size() == 1 && !hs[0].used_ok);
    Mem none;
    CHECK(read_heaps(none, M).empty());
    Mem nulltab;
    nulltab.put<uint64_t>(M + kTablePtr, 0);
    CHECK(read_heaps(nulltab, M).empty());
    Mem unmapped = base();   // bit set, entry fields unreadable: skipped, not a failure
    unmapped.put<uint32_t>(T + kBitmap, 1);
    CHECK(read_heaps(unmapped, M).empty());
}

void peaks() {
    Mem m = base();
    entry(m, 0, 1, 100 * MiB, 90 * MiB, 0);   // used 10
    entry(m, 1, 3, 50 * MiB, 40 * MiB, 0);    // used 40 of 50
    Tracker t;
    auto g = t.update(read_heaps(m, M));
    CHECK(g.size() == 2);                      // both new with a peak
    // heap 1 drops to topsize 95 (used 5): the peak stays 10; heap 2 grows 40 -> 40.5: below the 1 MiB step, no line
    entry(m, 0, 1, 100 * MiB, 95 * MiB, 0);
    m.put<uint64_t>(0x6000000000ull + 0x100 + 0x30, 40 * MiB + MiB / 2);
    g = t.update(read_heaps(m, M));
    CHECK(g.empty());
    CHECK(t.get(1)->peak == 10 * MiB && t.get(1)->last.used == 5 * MiB);
    m.put<uint64_t>(0x6000000000ull + 0x100 + 0x30, 42 * MiB);
    g = t.update(read_heaps(m, M));
    CHECK(g.size() == 1 && g[0] == 2 && t.get(2)->peak == 42 * MiB);
    auto r = t.ranked();
    CHECK(r.size() == 2 && r[0]->last.handle == 2);   // 84% before 10%
    CHECK(line(*r[0]).find("peak 42.00 MiB (84.0%)") != std::string::npos);
}

void ranking_budgetless_last() {
    Mem m = base();
    entry(m, 0, 3, 0, 500 * MiB, 0);          // no budget, big use: sorted last
    entry(m, 1, 3, 100 * MiB, 1 * MiB, 0);
    Tracker t;
    t.update(read_heaps(m, M));
    auto r = t.ranked();
    CHECK(r[0]->last.handle == 2 && r[1]->last.handle == 1);
}
// A fake memory that changes under the reader: the entry's object pointer differs on the second read (create/destroy race).
struct Racy : Mem {
    uint64_t addr = 0;
    mutable int reads = 0;
    uint64_t second = 0;
    bool operator()(uint64_t a, void *p, size_t n) const {
        if (a == addr && n == 8 && ++reads == 2) { std::memcpy(p, &second, 8); return true; }
        return Mem::operator()(a, p, n);
    }
};

void torn_samples_dropped() {
    Racy m;
    static_cast<Mem &>(m) = base();
    entry(m, 0, 3, 50 * MiB, 10 * MiB, 0);
    m.addr = T + 0x30;   // the entry's object field
    m.second = 0x1234;   // changed between the reads
    CHECK(read_heaps(m, M).empty());
    // a stable heap is kept
    Mem m2 = base();
    entry(m2, 0, 3, 50 * MiB, 10 * MiB, 0);
    CHECK(read_heaps(m2, M).size() == 1);
    // plausibility: type 3 used above the SDK malloc's live bytes is not trusted; no peak is recorded from it
    Mem m3 = base();
    m3.put<uint64_t>(M + kSdkCeiling, 11ull << 30);
    entry(m3, 0, 3, 50 * MiB, 40ull << 30, 0);    // 40 GiB "used" from freed memory
    entry(m3, 1, 3, 50 * MiB, 4ull << 30, 0);     // a legitimate 4 GiB (heap 2 is 3.9 GiB at the title)
    auto hs = read_heaps(m3, M);
    CHECK(hs.size() == 2 && !hs[0].used_ok && hs[1].used_ok);
    Tracker t;
    t.update(hs);
    CHECK(t.get(1)->peak == 0 && t.get(2)->peak == (4ull << 30));
}

void forgets_and_resets() {
    Mem m = base();
    entry(m, 0, 3, 50 * MiB, 40 * MiB, 0);
    Tracker t;
    t.update(read_heaps(m, M));
    CHECK(t.get(1) && t.get(1)->peak == 40 * MiB);
    // slot 0 destroyed: forgotten
    Mem gone = base();
    t.update(read_heaps(gone, M));   // no `cleared` given: a missing heap is only skipped, the peak stays
    CHECK(t.get(1) != nullptr);
    std::vector<unsigned> cl;
    t.update(read_heaps(gone, M, &cl), cl);
    CHECK(t.get(1) == nullptr);
    // destroyed and a new heap in the same slot (other object) between two samples: no inherited peak
    t.update(read_heaps(m, M));
    Mem m2 = base();
    entry(m2, 0, 3, 50 * MiB, 2 * MiB, 0);
    m2.put<uint64_t>(T + 0x30, 0x7777000000ull);   // another allocator object ...
    m2.put<uint64_t>(0x7777000000ull, M + kVtType3);
    m2.put<uint64_t>(0x7777000000ull + 0x30, 2 * MiB);
    t.update(read_heaps(m2, M));
    CHECK(t.get(1)->peak == 2 * MiB);
    // same object but another size: the same heap (a mutable budget): the peak stays, the size follows
    Mem m3 = m2;
    m3.put<uint64_t>(T + 0x40, 60 * MiB);
    m3.put<uint64_t>(0x7777000000ull + 0x30, MiB);   // used fell, the peak (2 MiB) must stay
    t.update(read_heaps(m3, M));
    CHECK(t.get(1)->peak == 2 * MiB && t.get(1)->last.size == 60 * MiB);
}

// The bitmap word is read once in the re-check: a bit that flips between two reads cannot put a handle in `cleared` and in the result.
struct Flip : Mem {
    uint64_t word = 0;
    mutable int reads = 0;
    bool operator()(uint64_t a, void *p, size_t n) const {
        if (a == word && n == 4) {
            ++reads;
            const uint32_t v = reads == 1 ? 1u : 0u;   // set at the first read, clear at every later one
            std::memcpy(p, &v, 4);
            return true;
        }
        return Mem::operator()(a, p, n);
    }
};

void bitmap_read_once_in_recheck() {
    Flip m;
    static_cast<Mem &>(m) = base();
    entry(m, 0, 3, 50 * MiB, 10 * MiB, 0);
    m.word = T + kBitmap;
    std::vector<unsigned> cl;
    auto hs = read_heaps(m, M, &cl);
    bool in_cl = false;
    for (unsigned c : cl) in_cl = in_cl || c == 1;
    CHECK(hs.empty() && in_cl);   // cleared, and not kept
    CHECK(m.reads >= 2);
}

void zero_or_unreadable_magic_distrusts_type1() {
    Mem m = base();
    entry(m, 0, 1, 100 * MiB, 40 * MiB, 0);
    entry(m, 1, 3, 50 * MiB, 5 * MiB, 0);
    m.put<uint64_t>(M + kMparamsMagic, 0);
    m.put<uint64_t>(0x6000000000ull + 0x80 + kMsMagic, 0);   // a zeroed mstate would match a zero magic
    auto hs = read_heaps(m, M);
    CHECK(hs.size() == 2 && !hs[0].used_ok && hs[1].used_ok);
    Tracker t;
    t.update(hs);
    CHECK(t.get(1)->peak == 0);
    Mem n = base();
    entry(n, 0, 1, 100 * MiB, 40 * MiB, 0);
    n.b.erase(M + kMparamsMagic);   // magic unreadable
    hs = read_heaps(n, M);
    CHECK(hs.size() == 1 && !hs[0].used_ok);
}

void transient_skip_keeps_peak() {
    Mem m = base();
    entry(m, 0, 3, 50 * MiB, 40 * MiB, 0);
    Tracker t;
    std::vector<unsigned> cl;
    t.update(read_heaps(m, M, &cl), cl);
    CHECK(cl.size() == 511 && t.get(1)->peak == 40 * MiB);
    // the entry's fields unreadable this once (skipped, bit still set): not in `cleared`, peak kept
    Mem torn = m;
    torn.b.erase(T + 0x40);
    cl.clear();
    auto hs = read_heaps(torn, M, &cl);
    CHECK(hs.empty());
    for (unsigned c : cl) CHECK(c != 1);
    t.update(hs, cl);
    CHECK(t.get(1) && t.get(1)->peak == 40 * MiB);
    // a torn read through the re-check (object changes) is skipped too
    Racy r;
    static_cast<Mem &>(r) = m;
    r.addr = T + 0x30; r.second = 0x1234;
    cl.clear();
    CHECK(read_heaps(r, M, &cl).empty());
    for (unsigned c : cl) CHECK(c != 1);
    // the bit clears: forgotten
    Mem gone = base();
    cl.clear();
    t.update(read_heaps(gone, M, &cl), cl);
    CHECK(t.get(1) == nullptr);
}
}  // namespace

int main() {
    torn_samples_dropped();
    forgets_and_resets();
    transient_skip_keeps_peak();
    bitmap_read_once_in_recheck();
    zero_or_unreadable_magic_distrusts_type1();
    decodes();
    bad_magic_and_missing_table();
    peaks();
    ranking_budgetless_last();
    std::printf(g_failed ? "mem_partitions: %d FAILED\n" : "mem_partitions: ok\n", g_failed);
    return g_failed ? 1 : 0;
}
