// SPDX-License-Identifier: GPL-3.0-or-later
// RE notes for this area (addresses, layouts, limits): docs/re/props.md
// Issue 0137: a few placed map props look like grass but have distances of their own, so [xc1de] grass_distance did not move them. The
// props listed in prop_distance_rules.h (kProps: an explicit list, by map and prop number) follow it, up to x4 as the sparse grass.
//
// What the game does with them (P = a prop model of the map object M; both chunks come through the chunk reader gfx_ns2.cpp hooks):
//  - the prop chunk /seamwork/inst/out/<n>.te has the distance table: per prop a run of {radius, distance, model}, near to far. Every frame
//    fn 0x73e7c0 takes the first one that reaches the camera's distance, straight from the chunk ([P+0x30] props, [P+0x38] distances);
//  - the placement chunk /seamwork/inst/pos/<n>.et has the placements (112 bytes) and a tree of culling nodes (32 bytes: centre, radius,
//    largest distance squared at +16). fn 0x73e6c0 leaves out a node beyond that distance, so it has to grow with the table.
// So both are written (the nodes alone: no stalk more; run 20261224-230553): at load (before the game parses the chunk) and live, by M's own update (vtable slot 2) before the game's part of it.
// Every way to unload a prop model or a placement chunk (fn 0x6cc500, 0x73d920 -> 0x6c3ed0) is inside M's slots 0, 1, 2, 3 and 8, which
// gfx_ns2.cpp wraps, so nothing goes away meanwhile. Before a write the owner is looked up from M's own list:
//   P in the list [M+0x1030] (next [P+8]), loaded ([P+0x48]); its block B = [P+0x108], buffer [B+0x18] = [P+0x20] = the .te;
//   placement k of [te+0x3c]: Q = [P+0x118] + 0x88 (k + 1), its block [Q+0x50], buffer [block+0x18] = the .et,
//   its instance states [Q+0x48] (40 bytes each, u32 [Q+0x74] of them; written by the same traversal).
// A chunk is bound to the map object whose list first has it; only that map's updates write it, and that map's teardown drops it. An
// unbound one is not written: it is not attached yet, and every kAskEvery updates (of any map) the updating map is searched for it. It
// is never given up: it goes when another chunk takes its buffer, or as the oldest of more than kMaxChunks. A bound one that its map no
// longer has when it is to be written was streamed out: dropped.
// The number of props drawn has limits the game does not check; docs/re/props.md has them, and the listed prop stays far below at x4.
#include "features/prop_distance.h"

#include "features/prop_distance_rules.h"

#include <windows.h>

#include <atomic>
#include <mutex>
#include <string>

#include "nxrt/log.h"
#include "nxrt/memory.h"

namespace xc1de_prop_distance {
namespace {

using rules::Prop;

struct Chunk {
    const Prop *prop = nullptr;
    bool table = false;   // the .te, else the .et
    uint64_t dest = 0, size = 0;
    uint64_t m = 0;       // the map object that has it; 0: none found yet
    std::vector<rules::Value> values;
    float factor = 1.f;
    uint32_t asked = 0;   // map updates seen while unbound
    std::string name;
};
constexpr uint32_t kAskEvery = 17;   // a prime: with several maps updating in turn, each of them gets asked
constexpr size_t kMaxChunks = 8;     // two a listed prop's map
constexpr int kMaxModels = 256;

std::mutex g_mu;                       // the list below; never held across game code
std::vector<Chunk> g_chunks;
std::atomic<int> g_count{0};
std::atomic<bool> g_armed{false};

bool ends_with(const char *name, const char *dir, const char *file) {
    const size_t d = std::strlen(dir);
    return !std::strncmp(name, dir, d) && !std::strcmp(name + d, file);
}
const Prop *find(const char *name, uint64_t size, bool *table) {
    for (const Prop &p : rules::kProps) {
        if ((size == p.te_size[0] || size == p.te_size[1]) && ends_with(name, "/seamwork/inst/out/", p.te)) return *table = true, &p;
        if (size == p.et_size && ends_with(name, "/seamwork/inst/pos/", p.et)) return *table = false, &p;
    }
    return nullptr;
}

bool read(uint64_t a, void *out, size_t n) {   // fails instead of faulting
    SIZE_T got = 0;
    return a && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<LPCVOID>(a), out, n, &got) && got == n;
}
uint64_t ptr(uint64_t a) {
    uint64_t v = 0;
    return read(a, &v, 8) ? v : 0;
}

// The loaded prop model P of m that has the buffer dest as its table, or the position object Q that has it as its placements; 0: none.
uint64_t owner(uint64_t m, uint64_t dest, bool table) {
    uint64_t p = ptr(m + 0x1030);
    for (int i = 0; p && i < kMaxModels; ++i, p = ptr(p + 8)) {
        const uint64_t te = ptr(p + 0x48) ? ptr(p + 0x20) : 0;
        if (!te || ptr(ptr(p + 0x108) + 0x18) != te) continue;
        if (table) {
            if (te == dest) return p;
            continue;
        }
        uint32_t n = 0;
        const uint64_t q = ptr(p + 0x118);
        if (!q || !read(te + 0x3c, &n, 4) || n > 1024) continue;
        for (uint32_t k = 1; k <= n; ++k) {
            const uint64_t at = q + 0x88ull * k, block = ptr(at + 0x50);
            if (block && ptr(block + 0x18) == dest) return at;
        }
    }
    return 0;
}

}  // namespace

bool install(uint64_t main_base) {
    struct Word { uint64_t off; uint32_t word; };
    static constexpr Word kCheck[] = {
        {0x73e7ec, 0xa9436409},   // ldp x9, x25, [x0, #0x30]: the prop table and the distance table
        {0x73e8a4, 0xbc5fc329},   // ldur s9, [x25, #-4]: a distance
        {0x73e70c, 0xbd401282},   // ldr s2, [x20, #0x10]: a node's largest distance squared
        {0x6ccb4c, 0xf9481815},   // ldr x21, [x0, #0x1030]: M's prop models
        {0x73da3c, 0xf9402901},   // ldr x1, [x8, #0x50]: a placement chunk's block
    };
    for (const Word &w : kCheck) {
        uint32_t v = 0;
        if (!nxrt::mem::is_mapped(main_base + w.off, 4) || !read(main_base + w.off, &v, 4) || v != w.word) {
            NXLOG_W("xc1de", "graphics: prop distance: main+0x%llx is 0x%08x, not the expected code (another build?): the listed props keep the "
                    "console's distances", static_cast<unsigned long long>(w.off), v);
            return false;
        }
    }
    g_armed.store(true);
    return true;
}

bool listed(const char *name, uint64_t size) {
    bool table = false;
    return g_armed.load(std::memory_order_relaxed) && find(name, size, &table) != nullptr;
}

void loaded(const char *name, uint64_t dest, uint64_t size, float f) {
    Chunk c;
    c.prop = find(name, size, &c.table);
    if (!c.prop) return;
    auto *d = reinterpret_cast<uint8_t *>(dest);
    const rules::Plan plan = c.table ? rules::plan_table(d, size, *c.prop, &c.values) : rules::plan_nodes(d, size, *c.prop, &c.values);
    if (plan != rules::Plan::Ok) {
        NXLOG_W("xc1de", "graphics: prop distance: %s has the size of %s's but %s: left alone (prop %u keeps the console's distances)", name,
                c.prop->map, rules::plan_text(plan), c.prop->prop);
        return;
    }
    c.dest = dest, c.size = size, c.name = name;
    const int n = rules::write(d, &c.values, f);
    c.factor = f;
    NXLOG_I("xc1de", "graphics: prop distance: %s of %s: prop %u x%.2g: %d of %d %s raised", name, c.prop->map, c.prop->prop,
            static_cast<double>(f), n, static_cast<int>(c.values.size()), c.table ? "distance(s)" : "culling node distance(s)");
    std::lock_guard<std::mutex> lk(g_mu);
    if (g_chunks.size() >= kMaxChunks) g_chunks.erase(g_chunks.begin());
    g_chunks.push_back(std::move(c));
    g_count.store(static_cast<int>(g_chunks.size()));
}

void forget(uint64_t dest, uint64_t size) {
    if (!g_count.load(std::memory_order_relaxed)) return;
    std::lock_guard<std::mutex> lk(g_mu);
    std::erase_if(g_chunks, [&](const Chunk &c) { return dest < c.dest + c.size && c.dest < dest + size; });
    g_count.store(static_cast<int>(g_chunks.size()));
}

void drop(uint64_t m) {
    if (!g_count.load(std::memory_order_relaxed)) return;
    std::lock_guard<std::mutex> lk(g_mu);
    const size_t n = std::erase_if(g_chunks, [&](const Chunk &c) { return c.m == m; });
    if (n) NXLOG_I("xc1de", "graphics: prop distance: %d record(s) dropped at teardown of map 0x%llx", static_cast<int>(n), static_cast<unsigned long long>(m));
    g_count.store(static_cast<int>(g_chunks.size()));
}

void apply(uint64_t m, float f) {
    if (!g_count.load(std::memory_order_relaxed)) return;
    std::lock_guard<std::mutex> lk(g_mu);
    for (auto it = g_chunks.begin(); it != g_chunks.end();) {
        Chunk &c = *it;
        if (c.m ? c.m != m || c.factor == f : c.asked++ % kAskEvery != 0) { ++it; continue; }
        const uint64_t own = owner(m, c.dest, c.table);
        if (!c.m) {
            if (!own) { ++it; continue; }
            c.m = m;
            NXLOG_I("xc1de", "graphics: prop distance: %s of %s at 0x%llx belongs to map 0x%llx: applies live", c.name.c_str(), c.prop->map,
                    static_cast<unsigned long long>(c.dest), static_cast<unsigned long long>(m));
            if (c.factor == f) { ++it; continue; }
        }
        if (!own || !rules::unchanged(reinterpret_cast<const uint8_t *>(c.dest), c.values)) {
            NXLOG_I("xc1de", "graphics: prop distance: %s of %s at 0x%llx was streamed out or rewritten: record dropped", c.name.c_str(), c.prop->map,
                    static_cast<unsigned long long>(c.dest));
            it = g_chunks.erase(it);
            continue;
        }
        const int n = rules::write(reinterpret_cast<uint8_t *>(c.dest), &c.values, f);
        NXLOG_I("xc1de", "graphics: prop distance: %s of %s: prop %u x%.2g -> x%.2g live: %d %s changed", c.name.c_str(), c.prop->map, c.prop->prop,
                static_cast<double>(c.factor), static_cast<double>(f), n, c.table ? "distance(s)" : "culling node distance(s)");
        c.factor = f;
        uint32_t states = 0;
        const uint64_t st = c.table ? 0 : ptr(own + 0x48);
        if (st && read(own + 0x74, &states, 4) && states == c.prop->et_count && nxrt::mem::is_mapped(st, rules::kStateSize * states))
            rules::restart_models(reinterpret_cast<const uint8_t *>(c.dest), *c.prop, reinterpret_cast<uint8_t *>(st));
        ++it;
    }
    g_count.store(static_cast<int>(g_chunks.size()));
}

}  // namespace xc1de_prop_distance
