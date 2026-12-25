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
constexpr uint64_t kSetBytes = 0x700000, kBase = 0x7e04000000ull;

PoolBook reserved() {
    PoolBook b;
    CHECK(b.reserve(kBase, kSetBytes));
    return b;
}

void pool_reserve_all_or_nothing() {   // rule 7: every set from one reservation, or none; a budget short of the need reserves nothing
    PoolBook b;
    CHECK(!b.reserve(0, kSetBytes));   // the kernel region gave nothing
    for (const PoolSet &s : b.sets) CHECK(!s.base);
    CHECK(b.construct(kX1, true) == -1);   // no set to hand out: X keeps the game's pool
    CHECK(!dense_ok(true, true, b));
    PoolBook r = reserved();
    for (unsigned i = 0; i < kPoolSets; ++i) CHECK(r.sets[i].base == kBase + i * kSetBytes && !r.sets[i].holder);
    const Reserve need{kPoolSets * kSetBytes, 22ull << 20};
    constexpr uint64_t kLeft = 4000ull << 20, kHead = 1ull << 30;
    CHECK(!reserve_fits(Reserve{}, kLeft, kHead));   // nothing asked: nothing reserved
    CHECK(reserve_fits(need, kLeft, kHead));
    CHECK(!reserve_fits(need, need.sets + kHead - 1, kHead));   // the kernel region would keep less than the arena's headroom
    CHECK(reserve_fits(need, need.sets + kHead, kHead));
}

void dense_range_sizing() {   // issue 0056: the setting, and the memory it asks for
    CHECK(parse_dense(nullptr) == 0.0 && parse_dense("") == 0.0 && parse_dense("auto") == 0.0 && parse_dense("0.5") == 0.0);
    CHECK(parse_dense("1") == 1.0 && parse_dense("2.5") == 2.5 && parse_dense(" 3") == 3.0 && parse_dense("4") == 4.0);
    CHECK(parse_dense("9") == kDenseRangeMax && parse_dense("nan") == 0.0 && parse_dense("x4") == 0.0);
    CHECK(pool_extra_blocks(1.0) == 0 && pool_extra_blocks(1.5) == 0);
    CHECK(pool_extra_blocks(2.0) == 1 && pool_extra_blocks(2.5) == 2);   // 2.5: today's two extra blocks (10.5 MiB)
    CHECK(pool_extra_blocks(3.0) == 3 && pool_extra_blocks(3.5) == 4 && pool_extra_blocks(4.0) == 5);   // 4x: 21 MiB a pool
    for (double r = 1.6; r < 4.0; r += 0.1) CHECK(pool_extra_blocks(r) <= pool_extra_blocks(r + 0.1));
    CHECK(stream_bytes(1.0) == kStreamBase && stream_bytes(2.5) == kStreamBase);
    for (double r = 2.6; r < 4.0; r += 0.1) CHECK(stream_bytes(r) <= stream_bytes(r + 0.1) && stream_bytes(r) % (2u << 20) == 0);
    CHECK(stream_bytes(4.0) == 0x1800000);   // 4x fits the 24 MiB of 0064
    // half a stream holds the records of a full floor and the sparse layers at the range
    for (double r : {3.0, 3.5, 4.0}) CHECK(stream_bytes(r) / 2 / 0x38 >= 82124.0 * (r / 4) * (r / 4) + 80000.0);
}

void pool_cap_gate() {   // rule 8: past 1.5x only with everything reserved, the stream ours, the hook seen and every X alive with a set
    PoolBook b = reserved();
    CHECK(!dense_ok(true, true, b));   // an exe without the sites: the hooks never run, the ring stays at 1.5x
    b.construct(kX1, true);
    CHECK(dense_ok(true, true, b));
    CHECK(!dense_ok(false, true, b));   // nothing reserved ([memory] grass_extra_mb = 0, or short)
    CHECK(!dense_ok(true, false, b));   // a W drawn without our room
}

void pool_area_change() {   // round 3 findings 1 and 2: a set is free exactly at X's teardown, and the next X takes it at once
    PoolBook b = reserved();
    const int s1 = b.construct(kX1, true);
    CHECK(s1 == 0);
    CHECK(dense_ok(true, true, b));
    CHECK(b.release(kX1, true) == s1);   // teardown: the grid freed every cell first (clean)
    CHECK(b.sets[s1].holder == 0);
    CHECK(b.construct(kX2, true) == s1);   // no retire delay
    CHECK(dense_ok(true, true, b));
}

void pool_two_alive() {   // the next X is constructed before the old one is torn down: each holds its own set
    PoolBook b = reserved();
    const int s1 = b.construct(kX1, true), s2 = b.construct(kX2, true);
    CHECK(s1 >= 0 && s2 >= 0 && s1 != s2);
    CHECK(b.release(kX1, true) == s1);
    CHECK(b.set_of(kX2) == s2);
    CHECK(dense_ok(true, true, b));
}

void pool_unclean_kept() {   // round 3 finding 2: a set with a cell still in use at teardown is never handed out again
    PoolBook b = reserved();
    const int s1 = b.construct(kX1, true);
    CHECK(b.release(kX1, false) == s1);
    CHECK(b.sets[s1].holder == kKept);
    CHECK(b.kept() == 1);   // review 4.6: counted for the fallback's log line
    const int s2 = b.construct(kX2, true);
    CHECK(s2 >= 0 && s2 != s1);
}

void pool_exhausted() {   // no set for an X: it keeps the game's pool, the ring falls back while it lives, rises again after it
    PoolBook b = reserved();
    for (unsigned i = 0; i < kPoolSets; ++i) CHECK(b.construct(0x3000000000ull + i * 0x10000, true) >= 0);
    CHECK(b.construct(kX3, true) == -1);
    CHECK(!dense_ok(true, true, b));
    CHECK(b.release(kX3, true) == -1);   // torn down holding nothing
    CHECK(dense_ok(true, true, b));
}

void pool_bare_again() {   // review 1.1: a bare X constructed again over the same address with a set free must not stay bare
    PoolBook b = reserved();
    for (unsigned i = 0; i < kPoolSets; ++i) CHECK(b.construct(0x3000000000ull + i * 0x10000, true) >= 0);
    CHECK(b.construct(kX3, true) == -1);
    CHECK(!dense_ok(true, true, b));
    CHECK(b.release(0x3000000000ull, true) == 0);   // a set comes free; kX3's constructor runs again without a teardown
    CHECK(b.construct(kX3, true) == 0);
    CHECK(dense_ok(true, true, b));
}

void pool_kept_stays_kept() {   // review 2.1: a kept set is never handed out again, also to an X built at the dead X's address
    PoolBook b = reserved();
    const int s = b.construct(kX1, true);
    CHECK(b.release(kX1, false) == s);
    for (int round = 0; round < 3; ++round) {
        const int t = b.construct(kX1, true);   // a late free may have put the set's node into this X's list
        CHECK(t >= 0 && t != s);
        CHECK(b.sets[s].holder == kKept);
        CHECK(b.release(kX1, true) == t);
    }
    CHECK(b.release(kX1, false) == -1);   // (X holds nothing now)
    const int u = b.construct(kX2, true);
    CHECK(b.release(kX2, false) == u);   // every set kept: no X gets one again, the ring stays at 1.5x
    CHECK(b.kept() == kPoolSets);
    CHECK(b.construct(kX3, true) == -1);
    CHECK(!dense_ok(true, true, b));
}

void pool_not_fresh() {   // a free list not as the constructor leaves it: no set appended, the ring falls back while X lives
    PoolBook b = reserved();
    CHECK(b.construct(kX1, false) == -1);
    for (const PoolSet &s : b.sets) CHECK(!s.holder);
    CHECK(!dense_ok(true, true, b));
}

void pool_constructed_again() {   // the constructor over a live X (its list set up anew): the old set leaves first, never two sets
    PoolBook b = reserved();
    const int s1 = b.construct(kX1, true);
    CHECK(b.release(kX1, true) == s1);   // fx_arena.cpp pool_constructed releases a live X's set before construct
    const int s2 = b.construct(kX1, true);
    CHECK(s2 == s1);
    unsigned held = 0;
    for (const PoolSet &s : b.sets) held += s.holder == kX1;
    CHECK(held == 1);
}

void pool_x_before_reservation() {   // review round 5: an X built before the reservation is bare, so a later X cannot turn dense_ok true
    PoolBook b;   // nothing reserved yet: fx_arena.cpp pool_constructed records the X as bare (construct, not fresh)
    CHECK(b.construct(kX1, false) == -1);
    CHECK(b.reserve(0x4000000000ull, 0x700000));
    const int s = b.construct(kX2, true);
    CHECK(s >= 0);
    CHECK(!dense_ok(true, true, b));   // kX1 holds the game's pool only
    b.release(kX1, true);              // its teardown (before or after the reservation)
    CHECK(dense_ok(true, true, b));
}

}  // namespace

int main() {
    replace_cycle();
    kept_not_counted();
    early_fallback();
    best_fit();
    on_game_goes();
    gate();
    pool_reserve_all_or_nothing();
    dense_range_sizing();
    pool_cap_gate();
    pool_area_change();
    pool_two_alive();
    pool_bare_again();
    pool_kept_stays_kept();
    pool_unclean_kept();
    pool_exhausted();
    pool_not_fresh();
    pool_constructed_again();
    pool_x_before_reservation();
    std::printf("%s (%d check(s) failed)\n", g_failed ? "FAIL" : "OK", g_failed);
    return g_failed ? 1 : 0;
}
