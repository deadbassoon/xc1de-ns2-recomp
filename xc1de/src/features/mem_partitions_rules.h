// SPDX-License-Identifier: GPL-3.0-or-later
// The decoding and bookkeeping of the heap probe (features/mem_partitions.cpp, issue 0066), free of the game and the runtime so a
// no-game test checks it (xc1de/tests/mem_partitions_test.cpp). Layout of the game's heap manager (main-relative, survey in issue 0066):
//   table pointer [main+0xc28798]; entry i = table + i*0x560, valid when bit i of the u32 bitmap at table+0xac000 is set;
//   entry: +0x30 allocator object, +0x38 base, +0x40 size, +0x48 alloc count, +0xb8 parent handle.
//   object vtable (+0): main+0xbcd6f0 = type 1 (dlmalloc mspace; [obj+0x30] = mstate: +0x10 topsize, +0x40 magic),
//                       main+0xbcd9c8 = type 3 (soft budget; [obj+0x30] = bytes in use).
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

namespace xc1de_mem::rules {

constexpr uint64_t kTablePtr = 0xc28798, kMparamsMagic = 0xc26d70, kVtType1 = 0xbcd6f0, kVtType3 = 0xbcd9c8, kSdkLive = 0xbfb248,
                   kSdkCeiling = 0xc1b6c0;   // kSdkCeiling: BYTES the SDK malloc mapped at boot (fn 0x969a40 adds 1 MiB per page it gets: x23 += 0x100000)
constexpr uint64_t kEntrySize = 0x560, kBitmap = 0xac000, kMaxHeaps = 512;
constexpr uint64_t kMsTopsize = 0x10, kMsMagic = 0x40;

// Reads `n` bytes at a guest address; false when unmapped. The probe passes a checked reader, the test a fake memory.
template <class Rd>
inline bool rd64(Rd &&rd, uint64_t a, uint64_t &v) { return rd(a, &v, 8); }

struct Heap {
    unsigned handle = 0;     // index + 1
    int type = 0;            // 1 hard partition, 3 soft budget, 0 unknown vtable
    uint64_t obj = 0;        // the allocator object: identity of the heap (a new heap in a reused slot has another one)
    uint64_t base = 0, size = 0, count = 0, parent = 0;
    uint64_t used = 0;       // type 3: bytes in use; type 1: size - topsize (upper bound of what is in use)
    bool used_ok = false;    // type 1: mstate magic matched; type 3: plausible (<= SDK malloc mapped bytes)
};

constexpr uint64_t kMaxPlausible = 64ull << 30;   // type-3 used above this (or above the SDK malloc's live bytes) is a torn read

// All valid heaps of the table. `main` = main's load base. A heap whose fields cannot be read, or that was created, destroyed or
// replaced while its fields were read (the loads are unlocked and race the heap manager), is skipped: after the field reads the bitmap
// bit, the allocator object, base and size are read again and must be unchanged. A value that fails a plausibility check (type 1: top
// free space above the size; type 3: used above the SDK malloc's mapped bytes (main+0xc1b6c0, measured: the live counter at 0xbfb248 is smaller than heap 2), else above kMaxPlausible) is not trusted (used_ok false).
// `cleared` (optional) gets the handles whose bitmap bit reads clear (destroyed or never made): only those are forgotten by the Tracker;
// a heap that is merely skipped (unreadable, or torn by a race) is in neither list and keeps its peak.
template <class Rd>
inline std::vector<Heap> read_heaps(Rd &&rd, uint64_t main, std::vector<unsigned> *cleared = nullptr) {
    std::vector<Heap> out;
    uint64_t table = 0;
    if (!rd64(rd, main + kTablePtr, table) || !table) return out;
    uint64_t magic = 0, ceil = 0;
    // A magic that cannot be read, or is 0, trusts no type-1 heap this sample (a zeroed mstate would match a zero magic).
    const bool magic_ok = rd64(rd, main + kMparamsMagic, magic) && magic != 0;
    rd64(rd, main + kSdkCeiling, ceil);   // the SDK malloc's mapped bytes (10.7 GiB on S2): no heap uses more than all of it
    const uint64_t cap = ceil && ceil < kMaxPlausible ? ceil : kMaxPlausible;
    for (uint64_t i = 0; i < kMaxHeaps; ++i) {
        uint32_t bits = 0;
        if (!rd(table + kBitmap + (i / 32) * 4, &bits, 4)) continue;
        if (!(bits >> (i % 32) & 1)) {
            if (cleared) cleared->push_back(static_cast<unsigned>(i + 1));
            continue;
        }
        const uint64_t e = table + i * kEntrySize;
        Heap h;
        h.handle = static_cast<unsigned>(i + 1);
        uint64_t obj = 0;
        if (!rd64(rd, e + 0x30, obj) || !rd64(rd, e + 0x38, h.base) || !rd64(rd, e + 0x40, h.size) || !rd64(rd, e + 0x48, h.count) ||
            !rd64(rd, e + 0xb8, h.parent) || !obj)
            continue;
        h.obj = obj;
        uint64_t vt = 0, f = 0;
        if (!rd64(rd, obj, vt) || !rd64(rd, obj + 0x30, f)) continue;
        if (vt == main + kVtType1) {
            h.type = 1;
            uint64_t top = 0, mg = 0;
            if (f && rd64(rd, f + kMsTopsize, top) && rd64(rd, f + kMsMagic, mg) && magic_ok && mg == magic && top <= h.size) {
                h.used = h.size - top;
                h.used_ok = true;
            }
        } else if (vt == main + kVtType3) {
            h.type = 3;
            h.used = f;
            h.used_ok = f <= cap;
        }
        // Re-check after the reads: same slot still valid, same object, base and size.
        uint32_t bits2 = 0;
        uint64_t obj2 = 0, base2 = 0, size2 = 0;
        // One read of the bitmap word decides both: cleared (forgotten) or kept, never both.
        const bool b2ok = rd(table + kBitmap + (i / 32) * 4, &bits2, 4);
        const bool set2 = b2ok && (bits2 >> (i % 32) & 1);
        if (b2ok && !set2 && cleared) cleared->push_back(h.handle);
        if (!set2 || !rd64(rd, e + 0x30, obj2) || obj2 != obj ||
            !rd64(rd, e + 0x38, base2) || base2 != h.base || !rd64(rd, e + 0x40, size2) || size2 != h.size)
            continue;
        out.push_back(h);
    }
    return out;
}

// Per-heap high-water mark and the log decisions. Type 1: used = size - topsize is the high address in use, so its maximum over
// the samples is the peak (an upper bound: a freed hole below the top is counted as used). Type 3: used bytes, maximum.
struct Peak {
    Heap last;
    uint64_t peak = 0, logged = 0;
};
class Tracker {
public:
    static constexpr uint64_t kLogStep = 1ull << 20;   // a line when a peak grew by this much since the last line
    // Feed one sample; returns the handles whose peak grew by >= kLogStep (or that are new with a non-zero peak). `cleared` = handles
    // whose bitmap bit reads clear (read_heaps): forgotten, so a new heap in the same slot does not inherit the peak. A heap absent
    // from `hs` for any other reason (a transient skip) keeps its peak.
    std::vector<unsigned> update(const std::vector<Heap> &hs, const std::vector<unsigned> &cleared = {}) {
        std::vector<unsigned> grown;
        for (unsigned c : cleared) m_.erase(c);
        for (const Heap &h : hs) {
            Peak &p = m_[h.handle];
            // Same slot, another heap (allocator object or base changed): its peak starts from zero. A size change alone is the
            // same heap (type-3 budgets are mutable): the peak stays, the size is updated.
            if (p.last.handle && (p.last.obj != h.obj || p.last.base != h.base)) p = Peak();
            const bool fresh = p.last.handle == 0;
            p.last = h;
            if (h.used_ok) p.peak = std::max(p.peak, h.used);
            if (p.peak >= p.logged + kLogStep || (fresh && p.peak)) {
                p.logged = p.peak;
                grown.push_back(h.handle);
            }
        }
        return grown;
    }
    const Peak *get(unsigned handle) const {
        auto it = m_.find(handle);
        return it == m_.end() ? nullptr : &it->second;
    }
    // Heaps with a known peak, fullest (peak / size) first; size 0 (no budget) sorts last.
    std::vector<const Peak *> ranked() const {
        std::vector<const Peak *> v;
        for (const auto &kv : m_) v.push_back(&kv.second);
        std::stable_sort(v.begin(), v.end(), [](const Peak *a, const Peak *b) { return ratio(*a) > ratio(*b); });
        return v;
    }
    static double ratio(const Peak &p) { return p.last.size ? double(p.peak) / double(p.last.size) : -1.0; }

private:
    std::map<unsigned, Peak> m_;
};

inline std::string line(const Peak &p) {
    char b[200];
    std::snprintf(b, sizeof b, "heap %u type %d parent %llu base 0x%llx size %.2f MiB count %llu used %.2f MiB peak %.2f MiB (%.1f%%)",
                  p.last.handle, p.last.type, static_cast<unsigned long long>(p.last.parent), static_cast<unsigned long long>(p.last.base),
                  p.last.size / 1048576.0, static_cast<unsigned long long>(p.last.count), p.last.used / 1048576.0, p.peak / 1048576.0,
                  p.last.size ? 100.0 * p.peak / p.last.size : 0.0);
    return b;
}

}  // namespace xc1de_mem::rules
