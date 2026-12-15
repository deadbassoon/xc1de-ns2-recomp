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
constexpr unsigned kPoolSets = 4;   // sets made at most (each a few blocks of 3.5 MiB), as X's are constructed; one or two X live at once

struct PoolSet {
    uint64_t base = 0;     // 0: not made yet
    uint64_t holder = 0;   // the X whose free list holds its blocks, 0 = free, kKept = kept out for good
};

struct PoolBook {
    PoolSet sets[kPoolSets];
    std::set<uint64_t> bare;   // X's constructed and not torn down that hold no set (they have the game's pool only)
    bool hooked = false;       // X's constructor hook has run: the exe has the site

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
    // X's teardown, or its constructor running again over a live X (both end the free list that held the set). clean: no node of the
    // set is in use (each block is one free node of its full size again), so no cell there can be freed or read later: the set is
    // free at once. Else it is kept out for good, never reclaimed: a cell freed late goes into the list at [X+0x128] of the dead X,
    // and an X built again at that address would hold it in a live list (review round 2 of issue 0064). Returns the set's index, -1
    // if X held none.
    int release(uint64_t x, bool clean) {
        bare.erase(x);
        const int i = set_of(x);
        if (i >= 0) sets[i].holder = clean ? 0 : kKept;
        return i;
    }
    // X's constructor has run. fresh: X's free list is the one node the constructor makes (nothing taken from it yet). A set for X: a
    // free one, else a new one from make() (its base, 0 if no memory), else none. -1: X keeps the game's pool and counts as bare
    // until its teardown. A live X's set is released by the caller first (release), so no X ever holds two.
    template <class Make> int construct(uint64_t x, bool fresh, Make make) {
        hooked = true;
        bare.erase(x);   // a bare X constructed again over the same address is judged anew (a stale entry kept the ring at 1.5x for good)
        int pick = -1;
        if (fresh) {
            for (unsigned i = 0; i < kPoolSets && pick < 0; ++i)
                if (sets[i].base && !sets[i].holder) pick = static_cast<int>(i);
            for (unsigned i = 0; i < kPoolSets && pick < 0; ++i)
                if (!sets[i].base) {
                    if (!(sets[i].base = make())) break;
                    pick = static_cast<int>(i);
                }
        }
        if (pick < 0) {
            bare.insert(x);
            return -1;
        }
        sets[pick].holder = x;
        return pick;
    }
};

// The dense grass ring may pass 1.5x (features/gfx_ns2.cpp): the extension is in place (the stream enlarged at install, the hooks
// registered), the u16 count guard is armed (features/grass_draw.cpp's entry hook on main+0x6aa520 is registered: without it no
// list's count is ever seen, review 4.1), the stream of the frames drawn so far is ours, X's constructor hook has run (an exe without
// the site never gets here: the cap stays 1.5x, the behaviour before issue 0057), every X alive holds a set, and no grass list drawn
// so far came near the u16 instance count of the draw (count_ok, kListCountGuard).
inline bool dense_ok(bool extended, bool guard_armed, bool stream_ok, bool count_ok, const PoolBook &b) {
    return extended && guard_armed && stream_ok && count_ok && b.hooked && b.bare.empty();
}

// Review 3.2: one call of the dense draw (main+0x6aa520) whose two lists hold n instances is drawn only below the guard: at or over
// it the call draws nothing (features/grass_draw.cpp writes draw_nothing and returns it handled), so its u16 count never wraps
// while the watcher brings the ring back to 1.5x some frames later. Every call is judged on its own count, so the calls after the fallback draw again.
inline bool count_draws(uint32_t n, uint32_t guard) { return n < guard; }

// Review 4.2: a call that is not drawn leaves the result the game itself leaves for a group with nothing visible: u16 [L+0x20] (the
// group's instance count; the grid's update fn 0x69f7c0 zeroes it through fn 0x69fa40 before its cull adds to it again) = 0. The
// readers of L read in the lift check that count first and pass over the group: the frame builder fn 0x6a00c0 before it calls
// the draw (ldrh at main+0x6a0198), the draw itself (main+0x6aa554: it returns at once and writes nothing) and both submit paths,
// fn 0x6a0580 (main+0x6a065c) and fn 0x6a0720 (main+0x6a07dc). So nothing reads L's bucket counts and stream offsets as an earlier
// frame left them (they point into a stream half since rewritten), and W is not touched.
constexpr unsigned kListInstances = 0x20;   // u16 in the group's list L (x1 of the draw)
inline void draw_nothing(uint8_t *l) {
    l[kListInstances] = 0;
    l[kListInstances + 1] = 0;
}

}  // namespace xc1de_fx_arena::rules
