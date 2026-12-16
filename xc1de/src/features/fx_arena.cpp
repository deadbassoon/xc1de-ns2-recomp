// SPDX-License-Identifier: GPL-3.0-or-later
// The effect renderer's per-frame render-list arena, XC1 DE NS2.
//
// The billboard / effect renderer keeps its render lists (list heads, item arrays, list nodes) in a bump arena of a render
// object X: base [X+0x7150], offset u32 [X+0x7160], reset to 0 once per frame. X is one allocation X0 of 0x3a5a20 bytes made at
// main+0x6d91d0; the arena is X0+0x382000, exactly 0x20000 bytes (128 KiB), and the float buffers of [X+0x7158] follow it at once.
// The nine allocators (main+0x69fa6c, 0x6a8640 ...) check only base != 0, never the end. The arena is sized for the console's grass
// distance: with [xc1de] grass_distance = 4 the grass billboards of a frame need ~8x as much (165 KiB in the opening cutscene,
// 21 KiB at x1; frame rate, draw and LOD distance make no difference), so it ran past the end: the float buffers overwrote
// list-node pointers and the list draw (f_71006a87e0) dereferenced a pair of floats.
//
// The fix gives every X a larger arena of its own (default 8 MiB = 64x the game's: the area grass x8 covers, issue 0039; the
// grass of a frame grows with the square of the factor, see grass_arena_max in gfx_ns2.cpp): before the frame begin (which resets
// the offset) [X+0x7150] is pointed at a block
// from the kernel region. Only the allocators read the base, the reset writes only the offset, and the old arena stays where it is
// inside X0, so nothing that was handed out from it goes stale. Nothing is dropped: the game's drop path (base == 0) is never taken.
// Backstop: the block is twice the configured size plus a no-access page. A frame that uses more than the size lands in the slack,
// is logged (W "fx arena full") and the arena grows (doubling, to 64 MiB at most) for the next frames; only a single frame past twice
// the size would reach the guard page, which faults at once instead of overwriting memory. (base == 0 cannot serve as a fallback
// either: the grass allocator main+0x69fa40 writes through base + offset without the allocators' check.)
//
// The block pool. Rules (the pure part in features/fx_arena_rules.h, checked by xc1de/tests/fx_arena_rules_test.cpp):
//  1. install() reserves kPool = 4 blocks of the configured size (2 x 8 MiB + a guard page each at the default: 64 MiB of the 4 GiB
//     kernel region, committed but untouched beyond what a frame uses) before the first frame. The most at once in the 0026 run was 2: one X drawing, the X it replaced retiring.
//  2. An X takes a block at its first frame begin, and again when it is made anew at the same address or its arena grows: the
//     smallest ready free block that fits; else (frame-time fallback, in this order) the smallest free block still retiring, a new
//     block from the kernel region, and last the game's own arena (the X is kept in g_arenas with base 0 and asks again at every frame
//     begin). Raised grass can reach the 128 KiB arena only through that last step: four pool blocks taken or kept, and the kernel
//     region refusing a few MiB.
//  3. Blocks come back only on positive evidence that no X draws into them any more, never on a timeout (two X in one block would
//     bring the crash back; a leaked block shrinks the pool, which only turns grass off, rule 5):
//      - grown: X's base is now the new block (written here);
//      - X made anew at the same address: its constructor wrote the game's layout again (the only writer of [X+0x7150]);
//      - X replaced: X is reached only as [ctx+0x20] (ctx = [renderer+0x88]); its owner makes X (main+0x67d7a0: new, construct, then
//        str [ctx+0x20]) and deletes it (main+0x67c794 / 0x67d830: teardown, delete, str xzr [ctx+0x20]). When a ctx that is being
//        drawn holds another X, and no ctx seen holds the old one, the old X is unreachable: its arena entry goes, with or without a
//        block. A ctx that is gone may hold anything: at worst a block leaks.
//     A retired block is handed out first again after kRetireFrames more frame begins (the lists of a frame live only until the next
//     reset).
//  4. At every frame begin, before any block is handed out or counted, a free block that any X seen still points into is kept out
//     for good (kKept), so handing out (rule 2) and counting (rule 5) see the same blocks. An X whose base is neither the game's nor
//     ours is left alone, and so is the block it points into.
//  5. enlarged() (features/gfx_ns2.cpp raises grass, as an area loads or live, only while it holds) = armed, all kPool blocks reserved at install,
//     a block ready for the next X (rule 2's first choice), and no X drawn on the game's arena within the last kStaleFrames frame
//     begins (a deleted X stops being drawn, so it cannot hold grass down for the rest of the session). Grass once raised stays
//     raised; the pool and the fallback of rule 2 keep each later X off the game's arena.
//
// Hook: main+0x653c10 (ldr x0, [x0, #0x10]; b main+0x67a040) is the vtable method the frame's renderer list calls through a
// pointer (main+0x99c658); main+0x67a040 begins the frame (f_710067a1f0: X = [[x0+0x88]+0x20], reset) and draws the lists. It is
// the only way in: main+0x67a040, f_710067a1f0 and the reset main+0x6d94f0 have one direct caller each (that chain), no other code
// or data refers to them, the thunk has one vtable slot (main+0xbb94c8), and [X+0x7150] is written only by X's constructor.
// (The teardown main+0x6d9470 is reached by direct calls only, so hooking it would need a new entry hook site and a re-lift.)
#include "features/fx_arena.h"
#include "features/fx_arena_rules.h"
#include "features/mem_partitions.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <map>
#include <cstdint>
#include <mutex>
#include <set>

#include "nxrt/config.h"
#include "nxrt/dispatch.h"
#include "nxrt/log.h"
#include "nxrt/memory.h"

namespace xc1de_fx_arena {
namespace {

constexpr const char *kTag = "xc1de.fx";

constexpr uint64_t kDrawThunk = 0x653c10;       // ldr x0, [x0, #0x10]; b main+0x67a040
constexpr uint64_t kRendererOff = 0x10;         // thunk: the renderer is [x0+0x10]
constexpr uint64_t kCtxOff = 0x88;              // f_710067a1f0: ctx = [renderer+0x88]
constexpr uint64_t kXOff = 0x20;                //   X = [ctx+0x20] (may be 0)
constexpr uint64_t kXBlock = 0x7140;            // X0, the 0x3a5a20-byte allocation
constexpr uint64_t kXBase = 0x7150;             // arena base
constexpr uint64_t kXNext = 0x7158;             // the float buffers right after the game's arena
constexpr uint64_t kXUsed = 0x7160;             // arena offset (s32), reset each frame
constexpr uint64_t kGameArenaOff = 0x382000;
constexpr uint32_t kGameArenaSize = 0x20000;

struct Word {
    uint64_t off;
    uint32_t word;
};
// The code this module relies on, as found in XC1 DE NS2 2.0.0's main.
constexpr Word kWords[] = {
    {0x653c10, 0xf9400800},   // ldr x0, [x0, #0x10]
    {0x653c14, 0x1400990b},   // b 0x67a040
    {0x67a278, 0xf9404413},   // ldr x19, [x0, #0x88]
    {0x67a27c, 0xf9401260},   // ldr x0, [x19, #0x20]
    {0x6d91d8, 0xf938b660},   // str x0, [x19, #0x7168]
    {0x6d91dc, 0xf938a260},   // str x0, [x19, #0x7140]  (X0)
    {0x6d91e0, 0x52800201},   // mov w1, #0x10
    {0x6d91e4, 0xf9009a68},   // str x8, [x19, #0x130]
    {0x6d91e8, 0x914e0808},   // add x8, x0, #0x382, lsl #12
    {0x6d91ec, 0xf938aa68},   // str x8, [x19, #0x7150]
    {0x6d91f0, 0x914e8808},   // add x8, x0, #0x3a2, lsl #12
    {0x6d91f4, 0xf938ae68},   // str x8, [x19, #0x7158]
    {0x6d94f8, 0xf938b008},   // str x8, [x0, #0x7160]   (the frame reset)
    {0x6a8648, 0xf978a92a},   // ldr x10, [x9, #0x7150]  (an allocator: base)
    {0x6a864c, 0xb8ab692c},   // ldrsw x12, [x9, x11]    (offset, x11 = 0x7160)
    {0x67d7c0, 0x528e5000},   // mov w0, #0x7280         (X's owner: new X)
    {0x67d7e4, 0xf9001293},   // str x19, [x20, #0x20]   (  publishes it, after the constructor)
    {0x67c798, 0x528e5001},   // mov w1, #0x7280         (  delete X after the teardown)
    {0x67c7a4, 0xf900127f},   // str xzr, [x19, #0x20]
    {0x67d834, 0x528e5001},   // mov w1, #0x7280         (  the other delete path)
    {0x67d840, 0xf900127f},   // str xzr, [x19, #0x20]
};

constexpr uint64_t kMaxSize = 64ull << 20;      // largest arena (the s32 offset could address 2 GiB)
constexpr uint64_t kAllocBackoff = 1200;        // frame begins without a new block after the kernel region said no
using rules::Arena;
using rules::Block;
using rules::kKept;

nxrt::GuestFn g_orig = nullptr;
bool g_armed = false;   // the draw thunk is wrapped
std::atomic<bool> g_enlarged{false};   // enlarged(), rule 5
std::atomic<uint64_t> g_last_x{0};     // last_x()
uint64_t g_size = 0;    // [xc1de] fx_arena_kb in bytes (page multiple); 0 = the game's own arena

std::mutex g_mu;                     // guards everything below (the renderer's frame begin; uncontended)
rules::Blocks g_blocks;              // base -> every block made (the kernel region has no free)
rules::Arenas g_arenas;              // X -> its arena (base 0: the game's own)
std::set<uint64_t> g_xs;             // every X seen that may still be drawn (rule 4 checks their bases)
std::set<uint64_t> g_ctxs;           // every ctx seen (an X one of them holds is not retired)
unsigned g_reserved = 0;             // pool blocks made at install (rule 1)
uint64_t g_frame = 0;                // frame begins, every X
uint64_t g_block_bytes = 0;          // made from the kernel region
uint64_t g_alloc_after = 0;          // no new block before this frame begin (the kernel region said no)
bool g_told_layout = false, g_told_max = false, g_told_kept = false, g_told_early = false;
int g_overflow_lines = 0;            // W lines for frames past the capacity (first 20)
int g_nomem_lines = 0;               // W lines for a block the kernel region did not give (first 5)
int g_on_game_lines = 0;             // W lines for an X left on the game's arena (first 5)

template <class T> T rd(uint64_t a) {
    T v;
    std::memcpy(&v, reinterpret_cast<const void *>(a), sizeof v);
    return v;
}
void wr64(uint64_t a, uint64_t v) { std::memcpy(reinterpret_cast<void *>(a), &v, 8); }
uint64_t page_up(uint64_t n) { return (n + nxrt::mem::kPage - 1) & ~(nxrt::mem::kPage - 1); }

void retire(uint64_t base) {
    if (!base) return;   // the game's own arena
    Block &b = g_blocks[base];
    b.holder = 0;
    b.ready = g_frame + rules::kRetireFrames;
}

// A new block of 2 x size + a no-access page from the kernel region, free; 0 if the region said no.
uint64_t make_block(uint64_t size) {
    const uint64_t span = 2 * size;   // size is a page multiple, so the guard page starts right after the slack
    const uint64_t block = nxrt::mem::alloc_kernel(span + nxrt::mem::kPage);
    if (!block) {
        g_alloc_after = g_frame + kAllocBackoff;
        if (g_nomem_lines < 5) {
            ++g_nomem_lines;
            NXLOG_W(kTag, "fx arena: the kernel region has no %llu-byte block (next try in %llu frame begins)",
                    static_cast<unsigned long long>(span), static_cast<unsigned long long>(kAllocBackoff));
        }
        return 0;
    }
    if (!nxrt::mem::protect(block + span, nxrt::mem::kPage, nxrt::mem::Prot::None))
        NXLOG_W(kTag, "fx arena: no guard page after 0x%llx", static_cast<unsigned long long>(block));
    g_block_bytes += span + nxrt::mem::kPage;
    g_blocks[block] = Block{size, 0, 0};
    return block;
}

// Rule 4: a free block that an X seen still has its base in is kept out for good.
void keep_pointed_into() {
    for (auto &[base, b] : g_blocks) {
        if (b.holder) continue;
        for (uint64_t x : g_xs) {
            if (!nxrt::mem::is_mapped(x + kXBase, 8)) continue;
            const uint64_t v = rd<uint64_t>(x + kXBase);
            if (v < base || v >= base + 2 * b.size + nxrt::mem::kPage) continue;
            b.holder = kKept;
            if (!g_told_kept) {
                g_told_kept = true;
                NXLOG_W(kTag, "fx arena: a free block at 0x%llx is still pointed into by X 0x%llx: kept out for good",
                        static_cast<unsigned long long>(base), static_cast<unsigned long long>(x));
            }
            break;
        }
    }
}

// Rule 2: a block of at least `want` for X, given to it; 0 if there is none (X stays where it is).
uint64_t get_block(uint64_t want, uint64_t x) {
    uint64_t nb = rules::pick(g_blocks, g_frame, want, false);
    if (!nb && (nb = rules::pick(g_blocks, g_frame, want, true)) && !g_told_early) {
        g_told_early = true;
        NXLOG_W(kTag, "fx arena: no ready block for X 0x%llx: a retiring one is handed out early", static_cast<unsigned long long>(x));
    }
    if (!nb && g_frame >= g_alloc_after) nb = make_block(want);
    if (nb) g_blocks[nb].holder = x;
    return nb;
}

// Rule 3 (X replaced): an arena whose X was reached through this ctx, which now holds another X, goes once no ctx seen holds that X
// any more (its owner deleted or replaced it), with or without a block.
void retire_replaced(uint64_t ctx, uint64_t x) {
    for (auto it = g_arenas.begin(); it != g_arenas.end();) {
        const uint64_t old = it->first;
        bool held = old == x || it->second.ctx != ctx;
        for (uint64_t c : g_ctxs)
            if (!held && nxrt::mem::is_mapped(c + kXOff, 8) && rd<uint64_t>(c + kXOff) == old) held = true;
        if (held) { ++it; continue; }
        if (it->second.base)
            NXLOG_I(kTag, "fx arena: X 0x%llx was replaced by 0x%llx (ctx 0x%llx): its %llu KiB arena is free again",
                    static_cast<unsigned long long>(old), static_cast<unsigned long long>(x), static_cast<unsigned long long>(ctx),
                    static_cast<unsigned long long>(g_blocks[it->second.base].size / 1024));
        retire(it->second.base);
        g_xs.erase(old);
        it = g_arenas.erase(it);
    }
}

void publish() {
    g_enlarged.store(rules::grass_may_rise(g_armed, g_reserved, rules::ready_count(g_blocks, g_frame, g_size),
                                           rules::on_game_count(g_arenas, g_frame)),
                     std::memory_order_release);
}

void frame_begin(uint64_t ctx, uint64_t x) {
    const uint64_t x0 = rd<uint64_t>(x + kXBlock);
    const uint64_t base = rd<uint64_t>(x + kXBase);
    const int32_t used_s = rd<int32_t>(x + kXUsed);   // last frame's use: the reset follows in the original
    const uint64_t used = used_s > 0 ? static_cast<uint64_t>(used_s) : 0;
    std::lock_guard<std::mutex> g(g_mu);
    ++g_frame;
    g_xs.insert(x);
    g_ctxs.insert(ctx);
    retire_replaced(ctx, x);
    keep_pointed_into();
    // The game's layout is written only by X's constructor (main+0x6d91e8), so seeing it again means X was made anew (or never got a
    // block: an arena entry with base 0).
    const bool game = x0 && base == x0 + kGameArenaOff && rd<uint64_t>(x + kXNext) == base + kGameArenaSize;
    auto it = g_arenas.find(x);
    const bool ours = it != g_arenas.end() && it->second.base && base == it->second.base;
    if (!game && !ours) {   // its block (if it has one) stays its own: rule 4 keeps it out
        if (!g_told_layout) {
            g_told_layout = true;
            NXLOG_W(kTag, "fx arena: X 0x%llx has an arena at 0x%llx that is neither the game's nor ours: left alone",
                    static_cast<unsigned long long>(x), static_cast<unsigned long long>(base));
        }
        publish();
        return;
    }
    const uint64_t old_size = it != g_arenas.end() && it->second.base ? g_blocks[it->second.base].size : 0;
    if (game && it != g_arenas.end() && it->second.base) {   // made anew: the block of the X before at this address is done with
        retire(it->second.base);
        it->second.base = 0;
    }
    if (it == g_arenas.end()) it = g_arenas.emplace(x, Arena{}).first;
    it->second.ctx = ctx;
    it->second.last = g_frame;
    const uint64_t cap = game ? kGameArenaSize : old_size;

    uint64_t want = 0;   // the size of a new arena for this X, 0 = keep the current one
    if (used > cap) {
        if (game) {
            if (g_overflow_lines < 20) {
                ++g_overflow_lines;
                NXLOG_W(kTag, "fx arena overflow: a frame used %llu of the game's %llu bytes; the buffer after it was overwritten",
                        static_cast<unsigned long long>(used), static_cast<unsigned long long>(cap));
            }
        } else {
            want = 2 * cap;   // sizes stay g_size x 2^k, so a retired block fits the next arena that grows
            while (want < 2 * used && want < kMaxSize) want *= 2;
            want = std::min(want, kMaxSize);
            if (want <= cap) {   // already the largest
                want = 0;
                if (!g_told_max) {
                    g_told_max = true;
                    NXLOG_E(kTag, "fx arena: a frame used %llu bytes of the largest arena (%llu): only the slack holds it",
                            static_cast<unsigned long long>(used), static_cast<unsigned long long>(cap));
                }
            } else if (g_overflow_lines < 20) {
                ++g_overflow_lines;
                NXLOG_W(kTag, "fx arena full: a frame used %llu of %llu bytes (held by the slack, nothing dropped); growing to %llu",
                        static_cast<unsigned long long>(used), static_cast<unsigned long long>(cap),
                        static_cast<unsigned long long>(want));
            }
        }
    }
    if (game && g_size) want = std::max(g_size, old_size);
    const uint64_t nb = want ? get_block(want, x) : 0;
    if (nb) {
        // The arena this X had (a grown one) is done with: X's base is the new block from here on and its last frame has been drawn.
        retire(it->second.base);
        it->second.base = nb;
        wr64(x + kXBase, nb);   // the reset (offset 0) follows in the original
        NXLOG_I(kTag, "fx arena: X 0x%llx (X0 0x%llx) renders its effect lists into %llu KiB at 0x%llx (the game's: %u KiB)",
                static_cast<unsigned long long>(x), static_cast<unsigned long long>(x0),
                static_cast<unsigned long long>(g_blocks[nb].size / 1024), static_cast<unsigned long long>(nb), kGameArenaSize / 1024);
    } else if (game && g_size && g_on_game_lines < 5) {
        ++g_on_game_lines;
        NXLOG_W(kTag, "fx arena: no block for X 0x%llx: it draws on the game's %u KiB arena this frame (grass is not "
                "raised meanwhile)", static_cast<unsigned long long>(x), kGameArenaSize / 1024);
    }
    publish();
}

void wrap_draw(::Ctx *c) {
    xc1de_mem::frame();   // the heap probe (issue 0066), off unless [memory] heap_probe > 0
    // The same loads the thunk and f_710067a1f0 make right after, unconditionally (only X may be 0).
    const uint64_t r = rd<uint64_t>(c->x[0] + kRendererOff);
    const uint64_t ctx = rd<uint64_t>(r + kCtxOff);
    const uint64_t x = rd<uint64_t>(ctx + kXOff);
    if (x) {
        g_last_x.store(x, std::memory_order_relaxed);
        frame_begin(ctx, x);
    }
    g_orig(c);
}

}  // namespace

bool armed() { return g_armed; }

bool enlarged() { return g_enlarged.load(std::memory_order_acquire); }

bool can_enlarge() { return g_armed && g_reserved >= rules::kPool; }

uint64_t size() { return g_armed ? g_size : 0; }

uint64_t last_x() { return g_last_x.load(std::memory_order_relaxed); }

void install(uint64_t main_base) {
    const int64_t kb = nxrt::config_get_int("xc1de", "fx_arena_kb", 8192);
    g_size = kb <= 0 ? 0 : page_up(static_cast<uint64_t>(std::clamp<int64_t>(kb, kGameArenaSize / 1024, kMaxSize / 1024)) * 1024);
    if (!g_size) {
        NXLOG_I(kTag, "fx arena: [xc1de] fx_arena_kb = 0: the game's %u KiB effect arena (can overflow in effect-heavy scenes)",
                kGameArenaSize / 1024);
        return;
    }
    for (const Word &w : kWords) {
        uint32_t v = 0;
        if (!nxrt::mem::is_mapped(main_base + w.off, 4) ||
            (std::memcpy(&v, reinterpret_cast<const void *>(main_base + w.off), 4), v != w.word)) {
            NXLOG_W(kTag, "fx arena: main+0x%llx is not the expected code (another build?): not armed", static_cast<unsigned long long>(w.off));
            return;
        }
    }
    g_orig = nxrt::fn_lookup(main_base + kDrawThunk);
    if (!g_orig) {
        NXLOG_W(kTag, "fx arena: main+0x%llx is not a lifted function of this build: not armed", static_cast<unsigned long long>(kDrawThunk));
        return;
    }
    nxrt::fn_register(main_base + kDrawThunk, wrap_draw);
    {
        std::lock_guard<std::mutex> g(g_mu);
        g_armed = true;
        while (g_reserved < rules::kPool && make_block(g_size)) ++g_reserved;   // rule 1, before the first map's grass is loaded
        publish();
    }
    NXLOG_I(kTag, "fx arena: effect lists get an arena of %llu KiB (+ as much slack), the game's is %u KiB; %u of %u blocks reserved%s",
            static_cast<unsigned long long>(g_size / 1024), kGameArenaSize / 1024, g_reserved, rules::kPool,
            g_reserved < rules::kPool ? " (grass stays at the console's distance)" : "");
}

}  // namespace xc1de_fx_arena
