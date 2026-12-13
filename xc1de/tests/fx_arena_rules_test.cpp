// SPDX-License-Identifier: GPL-3.0-or-later
// No-game test of the effect arena's block pool rules (features/fx_arena_rules.h; the rules are written in features/fx_arena.cpp).
// Built with the DLL's project: cmake --build <build> --target xc1de_fx_arena_rules_test, then ctest -R xc1de_fx_arena_rules.
#include "features/fx_arena_rules.h"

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

}  // namespace

int main() {
    replace_cycle();
    kept_not_counted();
    early_fallback();
    best_fit();
    on_game_goes();
    gate();
    std::printf("%s (%d check(s) failed)\n", g_failed ? "FAIL" : "OK", g_failed);
    return g_failed ? 1 : 0;
}
