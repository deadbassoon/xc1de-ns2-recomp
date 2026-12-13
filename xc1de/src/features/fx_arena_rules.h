// SPDX-License-Identifier: GPL-3.0-or-later
// The block pool rules of the effect arena (features/fx_arena.cpp), kept free of the game and the runtime so that a no-game test
// checks them (xc1de/tests/fx_arena_rules_test.cpp). The rules themselves are written at the top of fx_arena.cpp.
#pragma once

#include <cstdint>
#include <map>

namespace xc1de_fx_arena::rules {

constexpr uint64_t kKept = ~0ull;          // Block::holder: kept out for good (an X seen points into it)
constexpr uint64_t kRetireFrames = 8;      // frame begins before a retired block is handed out first again
constexpr uint64_t kStaleFrames = 64;      // an X not drawn for this many frame begins is no longer drawing on the game's arena
constexpr unsigned kPool = 4;              // blocks reserved at install (the most seen at once is 2: one drawing, one retiring)

struct Block {
    uint64_t size = 0;     // nominal, a page multiple; the block holds 2 x size, then a no-access page
    uint64_t holder = 0;   // the X drawing on it, 0 = free, kKept
    uint64_t ready = 0;    // free: the frame begin from which it is handed out first
};
using Blocks = std::map<uint64_t, Block>;   // base -> block

struct Arena {
    uint64_t base = 0;   // its block; 0 = the game's own 128 KiB arena (no block was to be had)
    uint64_t ctx = 0;    // the ctx X was last reached through
    uint64_t last = 0;   // the frame begin X was last drawn at
};
using Arenas = std::map<uint64_t, Arena>;   // X -> its arena

// A block for an X that wants `want` bytes at frame begin `frame`: the smallest free one of at least `want` that is ready; if none and
// `early`, the smallest free one still retiring (its X is gone by positive evidence; the wait is a margin). 0: none. A block an X seen
// points into is kKept before this is asked (fx_arena.cpp keep_pointed_into), so a block handed out is never drawn on by another X.
inline uint64_t pick(const Blocks &bs, uint64_t frame, uint64_t want, bool early) {
    uint64_t best = 0, best_size = 0;
    for (const auto &[base, b] : bs) {
        if (b.holder || b.size < want || (!early && b.ready > frame) || (best && b.size >= best_size)) continue;
        best = base;
        best_size = b.size;
    }
    return best;
}

// The blocks pick(..., early = false) would hand out now: free, ready, at least `size`.
inline unsigned ready_count(const Blocks &bs, uint64_t frame, uint64_t size) {
    unsigned n = 0;
    for (const auto &[base, b] : bs) n += !b.holder && b.ready <= frame && b.size >= size;
    return n;
}

// X's drawing on the game's own arena now: drawn within the last kStaleFrames frame begins (a deleted X stops being drawn).
inline unsigned on_game_count(const Arenas &as, uint64_t frame) {
    unsigned n = 0;
    for (const auto &[x, a] : as) n += a.base == 0 && a.last + kStaleFrames >= frame;
    return n;
}

// Grass above the console's may be loaded (features/gfx_ns2.cpp asks enlarged()) only while the hook is in, the whole pool was
// reserved at install, a block is ready for the next X, and no X draws on the game's arena.
inline bool grass_may_rise(bool armed, unsigned reserved, unsigned ready, unsigned on_game) {
    return armed && reserved >= kPool && ready >= 1 && on_game == 0;
}

}  // namespace xc1de_fx_arena::rules
