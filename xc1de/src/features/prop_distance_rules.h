// SPDX-License-Identifier: GPL-3.0-or-later
// The checks and the arithmetic of features/prop_distance.cpp on a map's prop chunks, apart from the game so that
// xc1de/tests/prop_distance_rules_test.cpp can run them on made-up chunks. Layouts: docs/re/props.md.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace xc1de_prop_distance::rules {

constexpr float kFactorMax = 4.f;        // as the sparse grass (gfx_ns2.cpp kGrassSparseMax)
constexpr uint32_t kMaxLods = 4;

// A listed prop: its distance table's chunk (/seamwork/inst/out/<te>) and the chunk that places it (/seamwork/inst/pos/<et>). The chunk
// names are the same on every map, so the sizes and counts say which map it is (no other map has a table chunk of these sizes: 0137).
// The Switch 2 add-on has its own copy of the map files, with other sizes for the table chunk; the game reads that one when it is there.
struct Prop {
    const char *map;
    const char *te;
    uint32_t te_size[2];                 // the add-on's, the base game's
    uint32_t te_props, te_lods;
    uint32_t prop;
    uint32_t lods;
    float dist[kMaxLods];                // the console's distances, near to far
    const char *et;
    uint32_t et_size, et_count, et_nodes, et_placed;
};

inline constexpr Prop kProps[] = {
    // The glowing stalks of Bionis' Interior (issue 0137): the full stalk to 57 units, one far triangle to 228.
    {"ma2101", "00001.te", {782336, 839680}, 32, 54, 19, 2, {57.f, 228.f}, "00000.et", 247820, 1973, 452, 849},
};

inline uint32_t u32(const uint8_t *d, uint64_t o) { uint32_t v; std::memcpy(&v, d + o, 4); return v; }
inline uint16_t u16(const uint8_t *d, uint64_t o) { uint16_t v; std::memcpy(&v, d + o, 2); return v; }
inline float f32(const uint8_t *d, uint64_t o) { float v; std::memcpy(&v, d + o, 4); return v; }
inline void put(uint8_t *d, uint64_t o, float v) { std::memcpy(d + o, &v, 4); }

// One f32 of a chunk that follows the setting: the console's value, and for a node the reach it needs at the console's distance.
struct Value {
    uint64_t at;
    float base;        // as the game has it
    float now;         // as written last
    float radius;      // < 0: a distance of the table (base x f). >= 0: a node's largest distance squared; (radius + far x f)^2, never below base
    float far_dist;
};

inline float scaled(const Value &v, float f) {
    f = std::clamp(f, 1.f, kFactorMax);
    if (f == 1.f) return v.base;
    if (v.radius < 0.f) return v.base * f;
    const float r = v.radius + v.far_dist * f;
    return (std::max)(v.base, r * r);
}

enum class Plan { Ok, Layout, Distances, Shared, Placement };
inline const char *plan_text(Plan p) {
    switch (p) {
        case Plan::Ok: return "ok";
        case Plan::Layout: return "not laid out as expected";
        case Plan::Distances: return "the prop's distances are not the expected ones";
        case Plan::Shared: return "the prop's distance entries are shared with another prop";
        case Plan::Placement: return "the prop is not placed as expected";
    }
    return "?";
}

// The distance table of the prop chunk d (n bytes): the prop's distances, when they are the expected ones and no other prop uses them.
inline Plan plan_table(const uint8_t *d, uint64_t n, const Prop &p, std::vector<Value> *out) {
    out->clear();
    if (n < 0x40) return Plan::Layout;
    const uint64_t t = u32(d, 24);
    if (t + 0x14 > n) return Plan::Layout;
    const uint64_t pc = u32(d, t + 4), po = t + u32(d, t + 8), lc = u32(d, t + 12), lo = t + u32(d, t + 16);
    if (pc != p.te_props || lc != p.te_lods || po + 8 * pc > n || lo + 12 * lc > n || p.prop >= pc) return Plan::Layout;
    const auto first = [&](uint64_t i) { return static_cast<uint64_t>(u32(d, po + 8 * i) & 0xfffffffu); };
    const auto count = [&](uint64_t i) { return static_cast<uint64_t>(u32(d, po + 8 * i + 4)); };
    const uint64_t b = first(p.prop), c = count(p.prop);
    if (c != p.lods || c == 0 || c > kMaxLods || b + c > lc) return Plan::Distances;
    for (uint64_t k = 0; k < c; ++k)
        if (!(std::fabs(f32(d, lo + 12 * (b + k) + 4) - p.dist[k]) < 0.01f)) return Plan::Distances;
    for (uint64_t i = 0; i < pc; ++i)
        if (i != p.prop && first(i) < b + c && b < first(i) + count(i)) return Plan::Shared;
    for (uint64_t k = 0; k < c; ++k) {
        const uint64_t at = lo + 12 * (b + k) + 4;
        const float v = f32(d, at);
        out->push_back({at, v, v, -1.f, 0.f});
    }
    return Plan::Ok;
}

// The placement chunk d (n bytes): the largest distance (squared) of every culling node with a placement of the prop below it. The game does
// not look into a node further from the camera than that (radius + the largest distance of what is in it), so the table alone moves nothing.
inline Plan plan_nodes(const uint8_t *d, uint64_t n, const Prop &p, std::vector<Value> *out) {
    out->clear();
    if (n < 0x40) return Plan::Layout;
    const uint64_t cnt = u32(d, 0), io = u32(d, 4), nn = u32(d, 0x10), no = u32(d, 0x14), roots = u32(d, 0x18);
    if (cnt != p.et_count || nn != p.et_nodes || roots == 0 || roots > nn || io + 112 * cnt > n || no + 32 * nn > n) return Plan::Layout;
    const float far_dist = p.dist[p.lods - 1];
    std::vector<int64_t> parent(static_cast<size_t>(nn), -2);   // -2: not reached
    std::vector<float> reach(static_cast<size_t>(nn), -1.f);    // the node's radius, or the furthest placement of the prop below it when larger
    std::vector<uint32_t> todo;
    for (uint32_t r = 0; r < roots; ++r) parent[r] = -1, todo.push_back(r);
    uint64_t placed = 0;
    while (!todo.empty()) {
        const uint32_t k = todo.back();
        todo.pop_back();
        const uint64_t at = no + 32ull * k;
        const uint64_t children = u32(d, at + 20), leaves = u32(d, at + 24), nc = u16(d, at + 28), nl = u16(d, at + 30);
        if (!std::isfinite(f32(d, at + 12)) || !(f32(d, at + 12) >= 0.f) || !std::isfinite(f32(d, at + 16)) || !(f32(d, at + 16) >= 0.f))
            return Plan::Layout;
        if ((nc && children + 2 * nc > n) || (nl && leaves + 4 * nl > n)) return Plan::Layout;
        for (uint64_t j = 0; j < nc; ++j) {
            const uint32_t c = u16(d, children + 2 * j);
            if (c >= nn || parent[c] != -2) return Plan::Layout;   // each node hangs on one parent
            parent[c] = k;
            todo.push_back(c);
        }
        for (uint64_t j = 0; j < nl; ++j) {
            const uint64_t i = u32(d, leaves + 4 * j);
            if (i >= cnt) return Plan::Layout;
            const uint64_t rec = io + 112 * i;
            if (u32(d, rec + 92) != p.prop) continue;
            ++placed;
            for (int64_t a = k; a >= 0; a = parent[static_cast<size_t>(a)]) {
                const uint64_t an = no + 32ull * static_cast<uint64_t>(a);
                const float x = f32(d, rec + 48) - f32(d, an), y = f32(d, rec + 52) - f32(d, an + 4), z = f32(d, rec + 56) - f32(d, an + 8);
                float &r = reach[static_cast<size_t>(a)];
                r = (std::max)(r, (std::max)(f32(d, an + 12), std::sqrt(x * x + y * y + z * z)));
            }
        }
    }
    if (placed != p.et_placed) return Plan::Placement;
    for (uint64_t k = 0; k < nn; ++k) {
        if (reach[static_cast<size_t>(k)] < 0.f) continue;
        const uint64_t at = no + 32 * k + 16;
        const float v = f32(d, at);
        out->push_back({at, v, v, reach[static_cast<size_t>(k)], far_dist});
    }
    return Plan::Ok;
}

// Writes the values for factor f (plain 4-byte stores); returns how many changed.
inline int write(uint8_t *d, std::vector<Value> *vs, float f) {
    int changed = 0;
    for (Value &v : *vs) {
        const float w = scaled(v, f);
        if (w != v.now) put(d, v.at, w), v.now = w, ++changed;
    }
    return changed;
}
// After a live change: clears "drawn" and "changing model" (0x300 of the u16 at +0x1e) in the prop's instance states (40 bytes a placement),
// as the game does for a placement out of view, so each takes its new model at once. Without it a cross-fade begun by the jump stays
// unfinished where the last model fades out by distance (the last 12 % of its reach): there the game lowers and raises the same alpha byte
// each frame, and a stalk that should be gone stands there until the camera moves (issue 0137: 10 at the save going from x4 to x1).
constexpr uint64_t kStateSize = 40;
inline int restart_models(const uint8_t *et, const Prop &p, uint8_t *states) {
    int n = 0;
    for (uint64_t i = 0, rec = u32(et, 4); i < p.et_count; ++i, rec += 112) {
        if (u32(et, rec + 92) != p.prop) continue;
        uint16_t f = u16(states, kStateSize * i + 0x1e);
        f &= static_cast<uint16_t>(~0x300u);
        std::memcpy(states + kStateSize * i + 0x1e, &f, 2);
        ++n;
    }
    return n;
}
// The chunk still holds what was written last.
inline bool unchanged(const uint8_t *d, const std::vector<Value> &vs) {
    return std::all_of(vs.begin(), vs.end(), [&](const Value &v) { return f32(d, v.at) == v.now; });
}

}  // namespace xc1de_prop_distance::rules
