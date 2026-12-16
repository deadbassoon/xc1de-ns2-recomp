// SPDX-License-Identifier: GPL-3.0-or-later
// The block pool rules of the effect arena (features/fx_arena.cpp), kept free of the game and the runtime so that a no-game test
// checks them (xc1de/tests/fx_arena_rules_test.cpp). The rules themselves are written at the top of fx_arena.cpp.
#pragma once

#include <cstdint>
#include <map>
#include <set>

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

// Issue 0064: the grass cell pool's block sets (fx_arena.cpp rules 6-8), kept by entry hooks on X's constructor and teardown. The
// bookkeeping only: fx_arena.cpp reads and writes the free lists and passes what it found (fresh, clean).
// The sets are reserved all at once (reserve, rule 7): the most X alive at once in the runs (1: each area change tears X down
// before the next one is constructed, pool_grass.tt) + 1.
constexpr unsigned kPoolSets = 2;

struct PoolSet {
    uint64_t base = 0;     // 0: not reserved
    uint64_t holder = 0;   // the X whose free list holds its blocks, 0 = free, kKept = kept out for good
};

struct PoolBook {
    PoolSet sets[kPoolSets];
    std::set<uint64_t> bare;   // X's constructed and not torn down that hold no set (they have the game's pool only)
    bool hooked = false;       // X's constructor hook has run: the exe has the site

    // Rule 7: every set from one reservation of kPoolSets x set_bytes at base, or none (base 0: nothing changes).
    bool reserve(uint64_t base, uint64_t set_bytes) {
        if (!base) return false;
        for (unsigned i = 0; i < kPoolSets; ++i) sets[i] = PoolSet{base + i * set_bytes, 0};
        return true;
    }
    // Sets kept out for good (review 4.6: the dense ring's fallback when an X finds none left is logged with this count).
    unsigned kept() const {
        unsigned n = 0;
        for (const PoolSet &s : sets) n += s.base && s.holder == kKept;
        return n;
    }
    int set_of(uint64_t x) const {
        for (unsigned i = 0; i < kPoolSets; ++i)
            if (sets[i].base && sets[i].holder == x) return static_cast<int>(i);
        return -1;
    }
    // X's teardown, or its constructor running again over a live X (both end the free list that held the set). clean: no node of
    // X is in use (X0's pool and each block of the set one free node of its full size again), so no cell there can be freed or read
    // later: the set is free at once. Else it is kept out for good, never reclaimed: a cell freed late goes into the list at [X+0x128]
    // of the dead X, and an X built again at that address would hold it in a live list (review round 2 of issue 0064). Returns the
    // set's index, -1 if X held none.
    int release(uint64_t x, bool clean) {
        bare.erase(x);
        const int i = set_of(x);
        if (i >= 0) sets[i].holder = clean ? 0 : kKept;
        return i;
    }
    // X's constructor has run. fresh: X's free list is the one node the constructor makes (nothing taken from it yet). A free
    // reserved set for X, else none. -1: X keeps the game's pool and counts as bare until its teardown. A live X's set is released by
    // the caller first (release), so no X ever holds two.
    int construct(uint64_t x, bool fresh) {
        hooked = true;
        bare.erase(x);   // a bare X constructed again over the same address is judged anew (a stale entry kept the ring at 1.5x for good)
        int pick = -1;
        for (unsigned i = 0; fresh && i < kPoolSets && pick < 0; ++i)
            if (sets[i].base && !sets[i].holder) pick = static_cast<int>(i);
        if (pick < 0) {
            bare.insert(x);
            return -1;
        }
        sets[pick].holder = x;
        return pick;
    }
};

// Rule 7 (issue 0064 re-brief): what the dense ring past 1.5x needs, reserved all at once or not at all. The sets come from the
// runtime's kernel region; the instance stream's storage from the game's GPU heap, which is made larger where the game creates it.
struct Reserve {
    uint64_t sets = 0;   // bytes of the kPoolSets block sets (kernel region)
    uint64_t heap = 0;   // bytes the GPU heap grows by (the larger instance stream of every renderer alive, with a margin)
    uint64_t total() const { return sets + heap; }
};
// Whether to reserve: [memory] grass_extra_mb (budget_mb) covers the whole need, and the kernel region keeps `headroom` after the sets
// (what the effect arena's blocks may still ask of it, rule 2). Anything short: nothing is reserved.
inline bool reserve_fits(int64_t budget_mb, const Reserve &need, uint64_t kernel_left, uint64_t headroom) {
    return budget_mb > 0 && (static_cast<uint64_t>(budget_mb) << 20) >= need.total() && kernel_left >= need.sets + headroom;
}

// Rule 7: more distinct W's drawn than the heap was made larger for (kPool of kStreamSize each): the stream size goes back to the game's.
inline bool w_over_budget(size_t distinct) { return distinct > kPool; }

// Rule 8: the dense grass ring may pass 1.5x (features/gfx_ns2.cpp): everything was reserved (rule 7: the sets, the GPU heap grown
// and the stream size written, the hooks registered), the stream of the frames drawn so far is ours, X's constructor hook has run
// (an exe without the site never gets here: the cap stays 1.5x, the behaviour before issue 0057) and every X alive holds a set.
inline bool dense_ok(bool reserved, bool stream_ok, const PoolBook &b) { return reserved && stream_ok && b.hooked && b.bare.empty(); }

}  // namespace xc1de_fx_arena::rules
