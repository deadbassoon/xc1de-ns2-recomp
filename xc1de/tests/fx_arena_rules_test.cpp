// SPDX-License-Identifier: GPL-3.0-or-later
// No-game test of the effect arena's block pool rules (features/fx_arena_rules.h; the rules are written in features/fx_arena.cpp).
// Built with the DLL's project: cmake --build <build> --target xc1de_fx_arena_rules_test, then ctest -R xc1de_fx_arena_rules.
#include "features/fx_arena_rules.h"

#include <cstdio>
#include <cstring>

namespace {

int g_failed = 0;

#define CHECK(e)                                                                    \
    do {                                                                            \
        if (!(e)) {                                                                 \
            std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #e);              \
            ++g_failed;                                                             \
        }                                                                           \
    } while (0)

using namespace xc1de_fx_arena::rules;

constexpr uint64_t kSize = 2u << 20;

Blocks pool() {   // rule 1: kPool blocks reserved at install, free and ready
    Blocks bs;
    for (unsigned i = 0; i < kPool; ++i) bs[0x7e00000000ull + i * 0x401000ull] = Block{kSize, 0, 0};
    return bs;
}

unsigned ready(const Blocks &bs, uint64_t frame) { return ready_count(bs, frame, kSize); }

void replace_cycle() {   // an X drawing, replaced by another: the new X gets a ready block, the old one comes back after kRetireFrames
    Blocks bs = pool();
    uint64_t f = 1;
    const uint64_t a = pick(bs, f, kSize, false);
    CHECK(a != 0);
    bs[a].holder = 0x2040c58000;
    CHECK(ready(bs, f) == kPool - 1);
    CHECK(grass_may_rise(true, kPool, ready(bs, f), 0));
    f = 100;   // replaced: the old block retires, the new X takes another
    bs[a] = Block{kSize, 0, f + kRetireFrames};
    const uint64_t b = pick(bs, f, kSize, false);
    CHECK(b != 0 && b != a);
    bs[b].holder = 0x2040770000;
    CHECK(ready(bs, f) == kPool - 2);
    CHECK(ready(bs, f + kRetireFrames) == kPool - 1);
}

void kept_not_counted() {   // finding 3: a block an X still points into (kKept) is neither handed out nor counted as ready
    Blocks bs = pool();
    for (auto &[base, b] : bs) b.holder = kKept;
    CHECK(ready(bs, 10) == 0);
    CHECK(pick(bs, 10, kSize, false) == 0 && pick(bs, 10, kSize, true) == 0);
    CHECK(!grass_may_rise(true, kPool, ready(bs, 10), 0));
}

void early_fallback() {   // rule 2: no ready block, a retiring one is handed out early; the gate already said no
    Blocks bs = pool();
    for (auto &[base, b] : bs) b.ready = 50;
    CHECK(ready(bs, 45) == 0);
    CHECK(!grass_may_rise(true, kPool, ready(bs, 45), 0));
    CHECK(pick(bs, 45, kSize, false) == 0);
    CHECK(pick(bs, 45, kSize, true) != 0);
}

void best_fit() {   // a grown (larger) block is used only when no block of the wanted size is free
    Blocks bs;
    bs[0x1000] = Block{4 * kSize, 0, 0};
    bs[0x2000] = Block{kSize, 0, 0};
    CHECK(pick(bs, 1, kSize, false) == 0x2000);
    CHECK(pick(bs, 1, 2 * kSize, false) == 0x1000);
    bs[0x1000].holder = 7;
    CHECK(pick(bs, 1, 2 * kSize, false) == 0);
}

void on_game_goes() {   // finding 2: an X left on the game's arena holds grass down only while it is drawn
    Arenas as;
    as[0x2040c58000] = Arena{0, 0x20400e2c00, 100};
    CHECK(on_game_count(as, 100) == 1);
    CHECK(!grass_may_rise(true, kPool, 3, on_game_count(as, 100)));
    CHECK(on_game_count(as, 100 + kStaleFrames) == 1);
    CHECK(on_game_count(as, 101 + kStaleFrames) == 0);   // deleted without a replacement seen: no longer drawn
    CHECK(grass_may_rise(true, kPool, 3, on_game_count(as, 101 + kStaleFrames)));
    as[0x2040c58000].base = 0x7e00000000;                 // or it got a block
    CHECK(on_game_count(as, 100) == 0);
}

void gate() {   // rule 5
    CHECK(grass_may_rise(true, kPool, 1, 0));
    CHECK(!grass_may_rise(false, kPool, 1, 0));       // not armed
    CHECK(!grass_may_rise(true, kPool - 1, 1, 0));    // the pool was not all reserved
    CHECK(!grass_may_rise(true, kPool, 0, 0));        // exhausted: no block ready for the next X
    CHECK(!grass_may_rise(true, kPool, 1, 1));        // an X draws on the game's arena
}

// Issue 0064: the grass cell pool's block sets, kept by X's constructor and teardown hooks (fx_arena.cpp rules 6-8).
constexpr uint64_t kX1 = 0x2040c58000, kX2 = 0x2041000000, kX3 = 0x2042000000;
uint64_t g_next_set = 0x7f00000000ull;
uint64_t make_ok() { return g_next_set += 0x700000; }
uint64_t make_none() { return 0; }

void pool_no_hook() {   // an exe without the sites: the hooks never run, the ring stays at 1.5x
    PoolBook b;
    CHECK(!dense_ok(true, true, true, true, b));
    CHECK(!dense_ok(false, true, true, true, b));
}

void pool_area_change() {   // round 3 findings 1 and 2: a set is free exactly at X's teardown, and the next X takes it at once
    PoolBook b;
    const int s1 = b.construct(kX1, true, make_ok);
    CHECK(s1 == 0);
    CHECK(dense_ok(true, true, true, true, b));
    CHECK(b.release(kX1, true) == s1);   // teardown: the grid freed every cell first (clean)
    CHECK(b.sets[s1].holder == 0);
    CHECK(b.construct(kX2, true, make_ok) == s1);   // no retire delay, no second set made
    CHECK(!b.sets[1].base);
    CHECK(dense_ok(true, true, true, true, b));
}

void pool_two_alive() {   // the next X is constructed before the old one is torn down: each holds its own set
    PoolBook b;
    const int s1 = b.construct(kX1, true, make_ok), s2 = b.construct(kX2, true, make_ok);
    CHECK(s1 >= 0 && s2 >= 0 && s1 != s2);
    CHECK(b.release(kX1, true) == s1);
    CHECK(b.set_of(kX2) == s2);
    CHECK(dense_ok(true, true, true, true, b));
}

void pool_unclean_kept() {   // round 3 finding 2: a set with a cell still in use at teardown is never handed out again
    PoolBook b;
    const int s1 = b.construct(kX1, true, make_ok);
    CHECK(b.release(kX1, false) == s1);
    CHECK(b.sets[s1].holder == kKept);
    CHECK(b.kept() == 1);   // review 4.6: counted for the fallback's log line
    const int s2 = b.construct(kX2, true, make_ok);
    CHECK(s2 >= 0 && s2 != s1);
}

void pool_exhausted() {   // no set for an X: it keeps the game's pool, the ring falls back while it lives, rises again after it
    PoolBook b;
    for (unsigned i = 0; i < kPoolSets; ++i) CHECK(b.construct(0x3000000000ull + i * 0x10000, true, make_ok) >= 0);
    CHECK(b.construct(kX3, true, make_ok) == -1);
    CHECK(!dense_ok(true, true, true, true, b));
    CHECK(b.release(kX3, true) == -1);   // torn down holding nothing
    CHECK(dense_ok(true, true, true, true, b));
    PoolBook c;
    CHECK(c.construct(kX1, true, make_none) == -1);   // the kernel region gave nothing
    CHECK(!dense_ok(true, true, true, true, c));
}

void pool_bare_again() {   // review 1.1: a bare X constructed again over the same address with a set free must not stay bare
    PoolBook b;
    for (unsigned i = 0; i < kPoolSets; ++i) CHECK(b.construct(0x3000000000ull + i * 0x10000, true, make_ok) >= 0);
    CHECK(b.construct(kX3, true, make_ok) == -1);
    CHECK(!dense_ok(true, true, true, true, b));
    CHECK(b.release(0x3000000000ull, true) == 0);   // a set comes free; kX3's constructor runs again without a teardown
    CHECK(b.construct(kX3, true, make_ok) == 0);
    CHECK(dense_ok(true, true, true, true, b));
}

void pool_kept_stays_kept() {   // review 2.1: a kept set is never handed out again, also to an X built at the dead X's address
    PoolBook b;
    const int s = b.construct(kX1, true, make_ok);
    CHECK(b.release(kX1, false) == s);
    for (int round = 0; round < 3; ++round) {
        const int t = b.construct(kX1, true, make_ok);   // a late free may have put the set's node into this X's list
        CHECK(t >= 0 && t != s);
        CHECK(b.sets[s].holder == kKept);
        CHECK(b.release(kX1, true) == t);
    }
}

void pool_not_fresh() {   // a free list not as the constructor leaves it: no set appended, the ring falls back while X lives
    PoolBook b;
    CHECK(b.construct(kX1, false, make_ok) == -1);
    CHECK(!b.sets[0].base);
    CHECK(!dense_ok(true, true, true, true, b));
}

void pool_constructed_again() {   // the constructor over a live X (its list set up anew): the old set leaves first, never two sets
    PoolBook b;
    const int s1 = b.construct(kX1, true, make_ok);
    CHECK(b.release(kX1, true) == s1);   // fx_arena.cpp pool_constructed releases a live X's set before construct
    const int s2 = b.construct(kX1, true, make_ok);
    CHECK(s2 == s1);
    unsigned held = 0;
    for (const PoolSet &s : b.sets) held += s.holder == kX1;
    CHECK(held == 1);
}

void pool_count_guard() {   // review 2.3: a grass list near the u16 instance count turns the dense ring off
    PoolBook b;
    b.construct(kX1, true, make_ok);
    CHECK(dense_ok(true, true, true, true, b));
    CHECK(!dense_ok(true, true, true, false, b));
    // review 3.2: the call that reaches the guard is not drawn (nor any later one at or over it); one below it is
    constexpr uint32_t kGuard = 60000;   // fx_arena.h kListCountGuard
    CHECK(count_draws(0, kGuard));
    CHECK(count_draws(kGuard - 1, kGuard));
    CHECK(!count_draws(kGuard, kGuard));
    CHECK(!count_draws(65535, kGuard));
    CHECK(!count_draws(65536 + 100, kGuard));   // a sum past the u16: would have wrapped to 100 in the game's count
    // review 4.1: no guard without the grass draw's hook (native_grass_draw = 0, no FMA, another build): no dense ring past 1.5x
    CHECK(!dense_ok(true, false, true, true, b));
    // review 4.2: the call not drawn leaves L as a group with nothing visible: its u16 count at +0x20 is 0, nothing else written
    uint8_t l[0x40], want[0x40];
    for (unsigned i = 0; i < sizeof l; ++i) l[i] = want[i] = static_cast<uint8_t>(0xa0 + i);
    want[0x20] = want[0x21] = 0;
    draw_nothing(l);
    CHECK(std::memcmp(l, want, sizeof l) == 0);
}

void pool_stream_gate() {   // the stream not ours or the extension off: no
    PoolBook b;
    b.construct(kX1, true, make_ok);
    CHECK(!dense_ok(true, true, false, true, b));
    CHECK(!dense_ok(false, true, true, true, b));
}

}  // namespace

int main() {
    replace_cycle();
    kept_not_counted();
    early_fallback();
    best_fit();
    on_game_goes();
    gate();
    pool_no_hook();
    pool_area_change();
    pool_two_alive();
    pool_bare_again();
    pool_kept_stays_kept();
    pool_count_guard();
    pool_unclean_kept();
    pool_exhausted();
    pool_not_fresh();
    pool_constructed_again();
    pool_stream_gate();
    std::printf("%s (%d check(s) failed)\n", g_failed ? "FAIL" : "OK", g_failed);
    return g_failed ? 1 : 0;
}
