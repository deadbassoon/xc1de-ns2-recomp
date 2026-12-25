// SPDX-License-Identifier: GPL-3.0-or-later
// No-game test of the listed props' distance tables and culling nodes (features/prop_distance_rules.h; issue 0137), on made-up chunks.
// Built with the DLL's project: cmake --build <build> --target xc1de_prop_distance_rules_test, then ctest -R xc1de_prop_distance_rules.
#include "features/prop_distance_rules.h"

#include <cstdio>

namespace {

int g_failed = 0;

#define CHECK(e)                                                                    \
    do {                                                                            \
        if (!(e)) {                                                                 \
            std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #e);              \
            ++g_failed;                                                             \
        }                                                                           \
    } while (0)

using namespace xc1de_prop_distance::rules;

void u(std::vector<uint8_t> &d, uint64_t o, uint32_t v) { std::memcpy(d.data() + o, &v, 4); }
void h(std::vector<uint8_t> &d, uint64_t o, uint16_t v) { std::memcpy(d.data() + o, &v, 2); }
void f(std::vector<uint8_t> &d, uint64_t o, float v) { std::memcpy(d.data() + o, &v, 4); }

// Three props (2 + 2 + 1 distances); prop 1 is the listed one. Five nodes: 0 {1, 2}, 1 a leaf node with two of the prop, 2 {3, 4}, 3 one of
// the prop and one other, 4 only others.
constexpr Prop kP{"test", "t.te", {0x200, 0x240}, 3, 5, 1, 2, {57.f, 228.f}, "t.et", 0x800, 6, 5, 3};
constexpr uint64_t kTab = 0x40, kPropsAt = 0x20, kLodsAt = 0x40;

std::vector<uint8_t> table() {
    std::vector<uint8_t> d(0x200, 0);
    u(d, 24, kTab);
    u(d, kTab + 4, 3), u(d, kTab + 8, kPropsAt), u(d, kTab + 12, 5), u(d, kTab + 16, kLodsAt);
    const uint32_t first[] = {0, 2 | 0x10000000u, 4}, count[] = {2, 2, 1};   // the top 4 bits of an entry are something else
    for (int i = 0; i < 3; ++i) u(d, kTab + kPropsAt + 8 * i, first[i]), u(d, kTab + kPropsAt + 8 * i + 4, count[i]);
    const float dist[] = {100.f, 1000.f, 57.f, 228.f, 500.f};
    for (int i = 0; i < 5; ++i) f(d, kTab + kLodsAt + 12 * i, 1.f), f(d, kTab + kLodsAt + 12 * i + 4, dist[i]), u(d, kTab + kLodsAt + 12 * i + 8, i);
    return d;
}
float dist(const std::vector<uint8_t> &d, int i) { return f32(d.data(), kTab + kLodsAt + 12 * i + 4); }

constexpr uint64_t kInst = 0x70, kNodes = 0x400, kLists = 0x600;
std::vector<uint8_t> placement() {
    std::vector<uint8_t> d(0x800, 0);
    u(d, 0, 6), u(d, 4, kInst), u(d, 0x10, 5), u(d, 0x14, kNodes), u(d, 0x18, 1);
    const uint32_t prop[] = {1, 1, 0, 1, 2, 0};
    const float x[] = {-60.f, -40.f, 40.f, 60.f, 90.f, 95.f};
    for (int i = 0; i < 6; ++i) f(d, kInst + 112 * i + 48, x[i]), u(d, kInst + 112 * i + 92, prop[i]);
    struct N { float x, r, reach; int nc, nl; int list[2]; };
    // node 1's radius (5) is smaller than the way to its placements (10): the reach has to cover them all the same
    const N n[] = {{0, 100, 1100, 2, 0, {1, 2}}, {-50, 5, 238, 0, 2, {0, 1}}, {70, 30, 1030, 2, 0, {3, 4}}, {50, 12, 1012, 0, 2, {2, 3}}, {92, 5, 1005, 0, 2, {4, 5}}};
    for (int i = 0; i < 5; ++i) {
        const uint64_t at = kNodes + 32 * i, list = kLists + 16 * i;
        f(d, at, n[i].x), f(d, at + 12, n[i].r), f(d, at + 16, n[i].reach * n[i].reach);
        u(d, at + 20, static_cast<uint32_t>(list)), u(d, at + 24, static_cast<uint32_t>(list));
        h(d, at + 28, static_cast<uint16_t>(n[i].nc)), h(d, at + 30, static_cast<uint16_t>(n[i].nl));
        for (int j = 0; j < 2; ++j) n[i].nc ? h(d, list + 2 * j, static_cast<uint16_t>(n[i].list[j])) : u(d, list + 4 * j, n[i].list[j]);
    }
    return d;
}
float reach(const std::vector<uint8_t> &d, int i) { return std::sqrt(f32(d.data(), kNodes + 32 * i + 16)); }
bool near(float a, float b) { return std::fabs(a - b) < 0.05f; }

void test_table() {
    std::vector<uint8_t> d = table();
    const std::vector<uint8_t> was = d;
    std::vector<Value> v;
    CHECK(plan_table(d.data(), d.size(), kP, &v) == Plan::Ok && v.size() == 2);
    CHECK(write(d.data(), &v, 1.f) == 0 && d == was);                 // the console's setting leaves the chunk as it is
    CHECK(write(d.data(), &v, 4.f) == 2 && dist(d, 2) == 228.f && dist(d, 3) == 912.f);
    CHECK(dist(d, 0) == 100.f && dist(d, 1) == 1000.f && dist(d, 4) == 500.f);   // the other props stay
    CHECK(unchanged(d.data(), v));
    CHECK(write(d.data(), &v, 8.f) == 0);                             // at most x4
    CHECK(write(d.data(), &v, 1.5f) == 2 && dist(d, 2) == 85.5f && dist(d, 3) == 342.f);
    CHECK(write(d.data(), &v, 1.f) == 2 && d == was);                 // back to the console's, to the bit
    f(d, kTab + kLodsAt + 12 * 2 + 4, 60.f);
    CHECK(!unchanged(d.data(), v));
}
void test_table_refused() {
    std::vector<Value> v;
    std::vector<uint8_t> d = table();
    f(d, kTab + kLodsAt + 12 * 3 + 4, 300.f);
    CHECK(plan_table(d.data(), d.size(), kP, &v) == Plan::Distances && v.empty());
    d = table();
    u(d, kTab + kPropsAt + 8 * 2, 3);                                 // prop 2 uses the prop's second distance
    CHECK(plan_table(d.data(), d.size(), kP, &v) == Plan::Shared && v.empty());
    d = table();
    u(d, kTab + 4, 4);
    CHECK(plan_table(d.data(), d.size(), kP, &v) == Plan::Layout && v.empty());
    d = table();
    u(d, 24, 0x1f8);
    CHECK(plan_table(d.data(), d.size(), kP, &v) == Plan::Layout && v.empty());
    d = table();
    u(d, kTab + kPropsAt + 8, 4);                                     // runs past the distances
    CHECK(plan_table(d.data(), d.size(), kP, &v) == Plan::Distances && v.empty());
}
void test_nodes() {
    std::vector<uint8_t> d = placement();
    const std::vector<uint8_t> was = d;
    std::vector<Value> v;
    CHECK(plan_nodes(d.data(), d.size(), kP, &v) == Plan::Ok && v.size() == 4);   // 0, 1, 2, 3; not 4
    CHECK(write(d.data(), &v, 1.f) == 0 && d == was);
    CHECK(write(d.data(), &v, 4.f) == 1);                             // only node 1's was the prop's: the others reach further already
    CHECK(near(reach(d, 1), 10.f + 912.f) && near(reach(d, 0), 1100.f) && near(reach(d, 3), 1012.f) && near(reach(d, 4), 1005.f));
    CHECK(write(d.data(), &v, 1.f) == 1 && d == was);
    // others with a small distance: every node above the prop grows, the one without it does not
    for (int i = 0; i < 5; ++i) f(d, kNodes + 32 * i + 16, 330.f * 330.f);
    CHECK(plan_nodes(d.data(), d.size(), kP, &v) == Plan::Ok && write(d.data(), &v, 4.f) == 4);
    CHECK(near(reach(d, 0), 1012.f) && near(reach(d, 1), 922.f) && near(reach(d, 2), 942.f) && near(reach(d, 3), 924.f) && near(reach(d, 4), 330.f));
}
void test_restart() {
    const std::vector<uint8_t> d = placement();
    std::vector<uint8_t> st(kStateSize * 6, 0xff);
    CHECK(restart_models(d.data(), kP, st.data()) == 3);
    const uint32_t prop[] = {1, 1, 0, 1, 2, 0};
    for (int i = 0; i < 6; ++i) CHECK(u16(st.data(), kStateSize * i + 0x1e) == (prop[i] == 1 ? 0xfcff : 0xffff));
    CHECK(std::count(st.begin(), st.end(), 0xff) == static_cast<long>(st.size()) - 3);   // nothing else
}
void test_nodes_refused() {
    std::vector<Value> v;
    std::vector<uint8_t> d = placement();
    u(d, kInst + 112 * 3 + 92, 0);                                    // one placement less
    CHECK(plan_nodes(d.data(), d.size(), kP, &v) == Plan::Placement && v.empty());
    d = placement();
    h(d, kLists + 16 * 2, 0);                                         // a node below itself
    CHECK(plan_nodes(d.data(), d.size(), kP, &v) == Plan::Layout && v.empty());
    d = placement();
    u(d, kNodes + 32 + 24, 0x7fe);                                    // a leaf list past the end
    CHECK(plan_nodes(d.data(), d.size(), kP, &v) == Plan::Layout && v.empty());
    d = placement();
    u(d, kLists + 16, 6);                                             // a placement that is not there
    CHECK(plan_nodes(d.data(), d.size(), kP, &v) == Plan::Layout && v.empty());
}

}  // namespace

int main() {
    test_table();
    test_table_refused();
    test_nodes();
    test_nodes_refused();
    test_restart();
    std::printf(g_failed ? "prop_distance_rules: %d check(s) FAILED\n" : "prop_distance_rules: ok\n", g_failed);
    return g_failed ? 1 : 0;
}
