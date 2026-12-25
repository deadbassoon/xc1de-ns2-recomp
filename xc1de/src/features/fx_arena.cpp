// SPDX-License-Identifier: GPL-3.0-or-later
// RE notes for this area (addresses, layouts, what is known and open): docs/re/renderer-fx-arena.md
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
// The grass cell pool and the frame instance stream (issues 0057, 0064). The same X holds the grass grid's cell pool: a heap of
// 0x380000 bytes at X0+0x2000, sized for the console's dense ring (radius 50). It is a free list of nodes (head [X+0x120], tail
// [X+0x128], next +0x28, prev +0x30, size u32 +0x1c, used = bit 1 of u16 +2), split and merged through a second, physical chain
// (+0x38 / +0x40), all by pointer: no code compares a node with the pool's base or end, and [X+0x130] (the base) is read only by X's
// constructor, which is the only place the list is set up (main+0x6d9224..0x6d9250). So more room is given the way the game's own free
// (main+0x6a0a3c..0x6a0a64) returns a node: kPoolBlocks free nodes of 0x380000 bytes each (the size the game makes itself; one larger
// node would pass what its u16 fields ever held), each with a zeroed header and a physical chain of its own (it never merges with X0's
// nodes), appended at the tail. First fit still takes X0 first, so the console's ring never reaches them.
//  6. X's lifetime is seen by entry hooks (sites 71006d8920 / 71006d9470 in sites-main.txt, both reached by direct calls only): its
//     constructor f_71006d8920 (one caller, the owner's acquire main+0x67d7a0) and its teardown f_71006d9470 (the owner's release
//     main+0x67d830 when X's count u32 [X+8] drops to 0, and the ctx teardown main+0x67c794), which frees X0. The constructor hook runs
//     the constructor, then appends a free reserved set's blocks to the fresh list before anything can take a cell
//     (rules::PoolBook::construct). The teardown hook judges all of X as the teardown begins and releases the set after the teardown
//     has returned (so no constructor on another thread rewrites the set's headers while X's list still links it). The judgement
//     (clean): every cell of X is back, X0's pool (its node at X0+0x2000 free and 0x380000 again) as well as each block of the set
//     (one free node of its full size); the set alone is not enough, as first fit takes X0's cells first and X's tail [X+0x128] may
//     still point into the set (review 3.1). The map's grass grid frees every cell into X's list before it releases X
//     (main+0x69e670: the grid teardown 0x69ee60, then 0x67d800). The teardown itself touches no node: it finalizes X's lock objects
//     (X+0x18..0x110), frees X0 ([X+0x7168], main+0x9bca60) and clears [X+0x7168] / [X+0x71f0] / [X+0x7260]. A teardown with a cell
//     of X still in use (a grid that did not free its cells, e.g. the ctx teardown; the log names the caller) keeps the set out for
//     good, never reclaimed: a cell freed later goes into the list of the dead X (main+0x6a0a3c..0x6a0a64 appends at [X+0x128]),
//     which an X built at the same address then owns. An X whose constructor finds no set keeps the game's pool (its far ring fills
//     in late, nothing is at risk). The hooks do nothing unless rule 7 reserved everything.
//  7. Memory, reserved up front for [xc1de] grass_dense (issue 0056; 0064 re-brief; auto or <= 1.5 = the console's budgets, nothing reserved,
//     no hook acts), all or nothing (rules::reserve_fits, rules::PoolBook::reserve):
//      - the cell pool: kPoolSets sets of kPoolBlocks blocks, one allocation from the kernel region;
//      - the frame instance stream: the dense ring's instances (0x38 bytes each, main+0x6aa520 and the other grass draws) go into a
//        frame writer W = [[ctx+8]+0x10] with no check against its size: u32 main+0xbf60d8 = 0x600000, half per frame = 56173
//        instances, read once as the game makes W (main+0x6dd9d8, through the pointer at main+0xbe3c30; fn 0x775bb0). W's storage
//        (fn 0x75b6f0 into the buffer object at W+0x18) comes from the game's GPU heap for large buffers: the heap whose id is u32
//        main+0xc1012c (an NVN memory pool over the whole heap, allocator object +0x5c88, made from the heap's base and size at
//        main+0x76f270..0x76f2ac, so the pool follows the heap's size), 0x7200000 bytes (114 MiB), the immediate at main+0x75f358 that fn
//        0x75f2d0 passes to the heaps' creator fn 0x75b2a0 as u32 [x0+8] (the parent heap is the sum of the config, so it follows).
//        W's 18 MiB more come from there: the entry hook on fn 0x75b2a0 (site 710075b2a0, one direct caller main+0x75f374) makes
//        that heap kHeapExtra larger (the one W's larger stream, kMaxStreams, and a margin), so the game keeps all of its
//        own headroom; only then is kStreamSize written for W. W itself is not touched: its storage stays the game's, mapped for the
//        GPU by the game (fn 0x770bd0).
//     The hook reserves the sets first (the kernel region was checked at install): if they cannot be had, the heap and the stream
//     stay the game's. If the heap does not come out larger (read back from its record), the sets stay unused (the kernel region has
//     no free), the stream the game's, both logged. Each new W drawn is checked once: its frame room u32 [W+4] must be ours
//     (stream_check), else the ring falls back for good (E line). An exe without the site 710075b2a0 reserves nothing.
//     Not guarded: the draw counts a list's instances in a u16 (0x6a88c8 / 0x6aa620); the cap (gfx_ns2.cpp kGrassDenseMax) is
//     measured against it (Colony 9 only).
//  8. dense_ring_ok() (features/gfx_ns2.cpp lets the dense ring pass 1.5x only while it holds) = rules::dense_ok: everything
//     reserved (rule 7), the constructor hook has run, every X alive holds a set and the stream is ours. With an exe lifted without
//     the sites the hooks never run and the ring stays at 1.5x (as before issue 0057). Each change bumps dense_epoch(); gfx_ns2.cpp's
//     grass watcher then re-applies the cap to the loaded rings live, so the order of X's construction and the area's radius write
//     does not matter.
//
// Hook: main+0x653c10 (ldr x0, [x0, #0x10]; b main+0x67a040) is the vtable method the frame's renderer list calls through a
// pointer (main+0x99c658); main+0x67a040 begins the frame (f_710067a1f0: X = [[x0+0x88]+0x20], reset) and draws the lists. It is
// the only way in: main+0x67a040, f_710067a1f0 and the reset main+0x6d94f0 have one direct caller each (that chain), no other code
// or data refers to them, the thunk has one vtable slot (main+0xbb94c8), and [X+0x7150] is written only by X's constructor.
// (The arena blocks keep this inference; the cell pool's sets follow X's constructor and teardown through entry hooks, rule 6.)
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
#include <string>

#include "nxrt/config.h"
#include "nxrt/dispatch.h"
#include "nxrt/hooks.h"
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
constexpr uint64_t kXPoolHead = 0x120;          // the grass cell pool's free list (rule 6)
constexpr uint64_t kXPoolTail = 0x128;
constexpr uint64_t kXPoolBase = 0x130;          // X0 + kGamePoolOff, written by the constructor
constexpr uint64_t kGamePoolOff = 0x2000;
constexpr uint32_t kPoolNode = 0x380000;        // the game's one node; each of our blocks is one more of the same size
constexpr uint64_t kCtor = 0x6d8920;            // X's constructor (x0 = X), entry hook site 71006d8920
constexpr uint64_t kDtor = 0x6d9470;            // X's teardown (x0 = X), entry hook site 71006d9470
constexpr uint64_t kCtxStream = 0x8;            // W = [[ctx+8]+0x10], the frame instance stream (rule 7)
constexpr uint64_t kStreamObjW = 0x10;
constexpr uint64_t kStreamSizeVar = 0xbf60d8;   // u32: W's size (main+0x6dd9d8 -> fn 0x775bb0); a frame writes into half of it
constexpr uint64_t kStreamPtrVar = 0xbe3c30;    // u64: the pointer main+0x6dd9d4 loads, to kStreamSizeVar
constexpr uint32_t kGameStreamSize = rules::kGameStream;
constexpr uint64_t kHeapMake = 0x75b2a0;        // the game's heaps' creator (x0 = their sizes), entry hook site 710075b2a0
constexpr uint64_t kHeapCfgGpu = 8;             //   u32 [x0+8]: the GPU heap for large buffers (W's storage, rule 7)
constexpr uint32_t kGameGpuHeap = 0x7200000;    //   114 MiB, main+0x75f358
constexpr uint64_t kGpuHeapId = 0xc1012c;       // u32: that heap's id (stored at main+0x75b468, read at main+0x75b950)
constexpr uint64_t kHeapTable = 0xbe6af0;       // the pointer to the heap manager M (fn 0x9bd190: id i's record M + (i - 1) * 0x560)
constexpr uint64_t kHeapRecBytes = 0x560;
constexpr uint64_t kHeapRecSize = 0x40;         //   u64: the heap's size
constexpr unsigned kHeapIds = 512;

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
// The grass cell pool and the instance stream (rules 6 and 7): checked apart, a mismatch leaves both as the game has them.
constexpr Word kPoolWords[] = {
    {0x67d7e0, 0x94016c50},   // bl 0x6d8920             (X's owner: construct X, x0 = X)
    {0x67c794, 0x94017337},   // bl 0x6d9470             (the ctx teardown: X's teardown)
    {0x67d830, 0x94016f10},   // bl 0x6d9470             (the owner's release, count 0: X's teardown)
    {0x6d8958, 0xaa0003f3},   // mov x19, x0             (the constructor keeps X)
    {0x6d9224, 0xf9409a68},   // ldr x8, [x19, #0x130]   (  the pool's one node)
    {0x6d922c, 0x52a0070a},   // mov w10, #0x380000
    {0x6d9234, 0xa9122268},   // stp x8, x8, [x19, #0x120]
    {0x6d9250, 0xb9001d0a},   // str w10, [x8, #0x1c]
    {0x6d9480, 0xaa0003f3},   // mov x19, x0             (the teardown keeps X)
    {0x6d94a4, 0xf978b660},   // ldr x0, [x19, #0x7168]  (  X0, freed)
    {0x6d94b8, 0xf938b67f},   // str xzr, [x19, #0x7168]
    {0x69e688, 0x940001f6},   // bl 0x69ee60             (the map's grass destroy: the grid frees its cells, then releases X)
    {0x6a0a3c, 0x7900051f},   // strh wzr, [x8, #2]      (free: the node goes to the tail)
    {0x6a0a40, 0xf9409409},   // ldr x9, [x0, #0x128]
    {0x6a0a48, 0xf9001909},   // str x9, [x8, #0x30]
    {0x6a0a50, 0xf9001528},   // str x8, [x9, #0x28]
    {0x6a0a64, 0xf9009408},   // str x8, [x0, #0x128]
    {0x6dd9d4, 0xf9461908},   // ldr x8, [x8, #0xc30]    (W's size, through the pointer at main+0xbe3c30)
    {0x6dd9d8, 0xb9400101},   // ldr w1, [x8]
    {0x775bdc, 0x29002293},   // stp w19, w8, [x20]      (fn 0x775bb0: [W] = size, [W+4] = size / 2)
    {0x75f358, 0xd2a0e409},   // mov x9, #0x7200000      (the GPU heap's size, kGameGpuHeap)
    {0x75f368, 0xa900a7ea},   // stp x10, x9, [sp, #8]   (  into the config at +8)
    {0x75f374, 0x97ffefcb},   // bl 0x75b2a0             (  the heaps' creator, x0 = sp + 8)
    {0x75b420, 0xb9400a61},   // ldr w1, [x19, #8]       (  the heap made with that size ...)
    {0x75b45c, 0xf9406529},   // ldr x9, [x9, #0xc8]
    {0x75b468, 0xb9000128},   // str w8, [x9]            (  ... has its id at main+0xc1012c)
    {0x75b950, 0xf9406508},   // ldr x8, [x8, #0xc8]     (fn 0x75b6f0: a large buffer, W's storage, comes from that heap)
    {0x9bd1b8, 0xf9457929},   // ldr x9, [x9, #0xaf0]    (fn 0x9bd190, a heap's size: the manager)
    {0x9bd1e4, 0xf9402100},   // ldr x0, [x8, #0x40]     (  the record's size)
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

// Rules 6-8 (issues 0057, 0064). g_book is guarded by g_mu; a set's base never changes once made (g_set_base mirrors it for the probe).
rules::PoolBook g_book;
std::atomic<uint64_t> g_set_base[rules::kPoolSets] = {};
bool g_pool_reserved = false;                // rule 7: the sets reserved, the GPU heap larger, the stream size written
bool g_stream_bad = false;                   // a W drawn had less room than ours (rule 7), for good
std::atomic<uint64_t> g_stream_seen{0};      // the last W checked
std::set<uint64_t> g_w_seen;                 // distinct W's drawn (stream_check), under g_mu
size_t g_w_high = 0;
std::atomic<bool> g_dense_ok{false};         // dense_ring_ok(), rule 8
std::atomic<uint64_t> g_dense_epoch{0};      // dense_epoch(): changes of g_dense_ok
std::atomic<uint64_t> g_last_stream{0};      // last_stream()
nxrt::GuestFn g_ctor = nullptr;              // the lifted constructor, run by its hook
uint64_t g_pool_main = 0;                    // main's base, for the teardown's caller in the log
thread_local bool t_in_ctor = false;         // the hook's own call of it
nxrt::GuestFn g_dtor = nullptr;              // the lifted teardown, run by its hook
thread_local bool t_in_dtor = false;
nxrt::GuestFn g_heap_make = nullptr;         // the lifted heaps' creator, run by its hook (rule 7)
thread_local bool t_in_heap = false;
bool g_heap_seen = false;                    // the heaps' creator ran once (the hook acts only then)
int g_pool_lines = 0;                        // I/W lines of the hooks (first 40)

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

template <class T> void wr(uint64_t a, T v) { std::memcpy(reinterpret_cast<void *>(a), &v, sizeof v); }

// Rule 8, under g_mu: the dense ring's answer, and a new epoch when it changed.
void publish_dense() {
    const bool d = rules::dense_ok(g_pool_reserved, !g_stream_bad, g_book);
    if (g_dense_ok.exchange(d, std::memory_order_acq_rel) != d) g_dense_epoch.fetch_add(1, std::memory_order_acq_rel);
}

// What the range asked for (issue 0056), set once by install_pool before any hook is registered: the extra cell pool blocks of a set, the
// instance stream W's size, the GPU heap's growth and the whole need. Read-only afterwards.
unsigned kPoolBlocks = 0;                    // per set, besides the game's own node (3.5 MiB each)
uint32_t kStreamSize = rules::kStreamBase;   // W: both halves; a frame writes into one (24 MiB = 2 x 224694 records of 0x38)
uint64_t kSetBytes = 0;                      // one set: kPoolBlocks x kPoolNode (a page multiple)
double g_range = 0;                          // the range reserved for (0: nothing); gfx_ns2.cpp's cap
constexpr uint64_t kSetHeadroom = 1ull << 30;   // the kernel region (4 GiB) keeps this much after the sets: the arena's blocks may still grow
// Rule 7: the GPU heap grows by the larger stream of every W that can be alive at once and a margin. The stream size word is global:
// each W made after it is written is kStreamSize. At most one W exists in the process (issue 0064 Evidence 8, read in main_ns2.bin:
// W <- the object at ctx+8 (fn 0x6dd980) <- ctx <- renderer <- the job 0x653d50, which makes the renderer only if [O+0x38] == 0, run
// for the one graphics object O, whose init H (0x39350) is called only from 0x7d20 for the app registry's entry at 0xbf0010), so
// kMaxStreams = 1. stream_check still counts the distinct W's drawn as a tripwire for what is not proven (a second creator call
// is handled in heap_hook). Fn 0x75b2a0 sums its config struct (the +8 word included, read in the lift: f_710075b2a0, c_001d.cpp)
// after this hook's write, so the parent heap G0 grows with the child and no sibling is squeezed; R_b has ~217 MiB free (0066).
constexpr unsigned kMaxStreams = 1;
uint64_t kHeapExtra = 0;
rules::Reserve kNeed{};

// Rule 6: no node of the set is in use: each block is again the one free node of its full size that was appended, with no physical
// neighbour either way (+0x38 next, +0x40 prev), as pool_constructed wrote it. Read in the lift (review 4.5): the free fn 0x6a0970
// merges a node into its free physical prev (+0x40) and then the next free one into the survivor, so the survivor is always the lower
// node and keeps its own +0x40; the only +0x40 it writes is the one of the node after the survivor (main+0x6a099c, 0x6a09f8). The
// split fn 0x6a1030 writes +0x40 only of the new remainder node (the node split) and of the node after it (the remainder). A block's
// first node has nothing before it in its own chain, so its +0x40 stays 0 for the set's life: a whole block back as one free node
// reads +0x40 == 0.
bool set_clean(uint64_t base) {
    for (unsigned i = 0; i < kPoolBlocks; ++i) {
        const uint64_t b = base + static_cast<uint64_t>(i) * kPoolNode;
        if ((rd<uint16_t>(b + 2) & 2) || rd<uint32_t>(b + 0x1c) != kPoolNode || rd<uint64_t>(b + 0x38) || rd<uint64_t>(b + 0x40))
            return false;
    }
    return true;
}

template <class... A> void pool_line(bool warn, const char *fmt, A... a) {
    if (g_pool_lines >= 40) return;
    ++g_pool_lines;
    if (warn) NXLOG_W(kTag, fmt, a...);
    else NXLOG_I(kTag, fmt, a...);
}

// Rule 6, after X's constructor ran (its hook, any thread; nothing else knows X yet): a set appended to its fresh free list.
void pool_constructed(uint64_t x) {
    std::lock_guard<std::mutex> g(g_mu);
    if (!g_pool_reserved) {   // before the reservation (or none): X keeps the game's pool and stays bare, so a later X cannot turn dense_ok true
        g_book.construct(x, false);
        return;
    }
    if (const int old = g_book.set_of(x); old >= 0) {   // the constructor again over a live X: its list was set up anew
        const uint64_t b = g_book.sets[old].base;
        const bool clean = set_clean(b);
        g_book.release(x, clean);
        pool_line(!clean, clean ? "grass pool: X 0x%llx constructed again: its block set at 0x%llx left its cell pool and is free"
                                : "grass pool: X 0x%llx constructed again: its block set at 0x%llx still has cells in use: kept out for good",
                  static_cast<unsigned long long>(x), static_cast<unsigned long long>(b));
    }
    const uint64_t x0 = rd<uint64_t>(x + kXBlock);
    const uint64_t node = x0 + kGamePoolOff, head = rd<uint64_t>(x + kXPoolHead), tail = rd<uint64_t>(x + kXPoolTail);
    const bool fresh = x0 && rd<uint64_t>(x + kXPoolBase) == node && head == node && tail == node && rd<uint32_t>(node + 0x1c) == kPoolNode &&
                       !rd<uint64_t>(node + 0x28) && !(rd<uint16_t>(node + 2) & 2);
    const int i = g_book.construct(x, fresh);
    if (i < 0) {
        pool_line(true, "grass pool: X 0x%llx (X0 0x%llx) constructed with the game's cell pool only: %s (the dense ring stays at 1.5x "
                  "while it lives)", static_cast<unsigned long long>(x), static_cast<unsigned long long>(x0),
                  fresh ? "no reserved block set is free" : "its free list is not the constructor's one node");
        // Review 4.6: kept sets are never reclaimed (rule 6), so this is the fallback they cost; said once, outside the line budget.
        if (const unsigned kept = g_book.kept(); fresh && kept) {
            static bool told = false;
            if (!told) {
                told = true;
                NXLOG_W(kTag, "grass pool: dense ring fallback to 1.5x: no block set left for X 0x%llx, %u of %u sets kept out for good%s",
                        static_cast<unsigned long long>(x), kept, rules::kPoolSets,
                        kept == rules::kPoolSets ? " (none can come free again: for the session)" : " (while it lives)");
            }
        }
        publish_dense();
        return;
    }
    const uint64_t base = g_book.sets[i].base;
    for (unsigned k = 0; k < kPoolBlocks; ++k) {   // appended as main+0x6a0a40..0x6a0a64 returns a node
        const uint64_t b = base + static_cast<uint64_t>(k) * kPoolNode;
        std::memset(reinterpret_cast<void *>(b), 0, 0x60);   // free (u16 +2 = 0), no physical neighbours (+0x38 / +0x40)
        wr<uint32_t>(b + 0x1c, kPoolNode);
        const uint64_t t = rd<uint64_t>(x + kXPoolTail);
        wr64(b + 0x30, t);
        wr64(t + 0x28, b);
        wr64(x + kXPoolTail, b);
    }
    pool_line(false, "grass pool: X 0x%llx (X0 0x%llx) constructed: the block set at 0x%llx appended to its cell pool",
              static_cast<unsigned long long>(x), static_cast<unsigned long long>(x0), static_cast<unsigned long long>(base));
    publish_dense();
}

// Rule 6 (review 3.1): X0's own pool has every cell back: the node at X0+0x2000 is free and of the full size again (a free merges
// with its free physical neighbours into the lower node, so the pool's first header covers the whole pool once all cells are back).
// First fit takes X0's nodes before the set's, so the set alone can look clean while X0 cells are held and X's tail points into it.
bool x0_pool_clean(uint64_t x) {
    const uint64_t x0 = rd<uint64_t>(x + kXBlock);
    if (!x0 || !nxrt::mem::is_mapped(x0 + kGamePoolOff, 0x60)) return false;
    const uint64_t node = x0 + kGamePoolOff;
    return !(rd<uint16_t>(node + 2) & 2) && rd<uint32_t>(node + 0x1c) == kPoolNode;
}

// Rule 6, as X's teardown begins (its hook, before the lifted teardown, X0 still readable): every cell of X is back, X0's pool as
// well as the set's blocks.
struct Clean {
    bool x0 = false, set = false;
    bool all() const { return x0 && set; }
};
Clean pool_clean_now(uint64_t x) {
    std::lock_guard<std::mutex> g(g_mu);
    const int i = g_book.set_of(x);
    Clean c;
    c.x0 = x0_pool_clean(x);
    c.set = i >= 0 && set_clean(g_book.sets[i].base);
    return c;
}

// Rule 6, after X's teardown has returned (its hook): X's set leaves, free at once when all of X was clean as the teardown began.
// caller: the teardown's return address (main offset), for the log.
void pool_torn_down(uint64_t x, Clean clean, uint64_t caller) {
    std::lock_guard<std::mutex> g(g_mu);
    if (!g_pool_reserved) {
        g_book.release(x, true);   // a bare X torn down before the reservation
        return;
    }
    const int i = g_book.set_of(x);
    const uint64_t base = i >= 0 ? g_book.sets[i].base : 0;
    g_book.release(x, clean.all());
    if (!base) return publish_dense();
    if (clean.all())
        pool_line(false, "grass pool: X 0x%llx torn down (from main+0x%llx), every cell back: its block set at 0x%llx is free again",
                  static_cast<unsigned long long>(x), static_cast<unsigned long long>(caller), static_cast<unsigned long long>(base));
    else
        pool_line(true, "grass pool: X 0x%llx torn down (from main+0x%llx) with cells still in use (X0's pool %s, the set %s): its "
                  "block set at 0x%llx is kept out for good", static_cast<unsigned long long>(x), static_cast<unsigned long long>(caller),
                  clean.x0 ? "free" : "in use", clean.set ? "free" : "in use", static_cast<unsigned long long>(base));
    publish_dense();
}

int ctor_hook(::Ctx *c, uint64_t, void *) {
    if (t_in_ctor) return 0;   // the call below, running the constructor itself
    const uint64_t x = c->x[0];
    t_in_ctor = true;
    g_ctor(c);   // the whole function: the registers are left as its return leaves them
    t_in_ctor = false;
    if (x) pool_constructed(x);
    return 1;
}

int dtor_hook(::Ctx *c, uint64_t, void *) {
    if (t_in_dtor) return 0;   // the call below, running the teardown itself
    const uint64_t x = c->x[0], caller = c->x[30] - g_pool_main;
    const Clean clean = x ? pool_clean_now(x) : Clean{};   // judged before the teardown (rule 6), released after it: X's list links
    t_in_dtor = true;                                      // the set until X is gone, so no constructor may take and rewrite it
    g_dtor(c);
    t_in_dtor = false;
    if (x) pool_torn_down(x, clean, caller);
    return 1;
}

// Rule 7: a W drawn for the first time has our room per frame (u32 [W+4], fn 0x775bb0 writes [W] = size, [W+4] = size / 2); else the
// dense ring falls back for good. Its storage is the game's (fn 0x75b6f0 from the GPU heap rule 7 made larger, mapped by fn 0x770bd0).
void stream_check(uint64_t w) {
    if (!w || g_stream_seen.load(std::memory_order_relaxed) == w || !nxrt::mem::is_mapped(w, 8)) return;
    g_stream_seen.store(w, std::memory_order_relaxed);   // only a mapped W is recorded: an unmapped first sight is looked at again
    const uint32_t room = rd<uint32_t>(w + 4);
    std::lock_guard<std::mutex> g(g_mu);
    // Tripwire (review round 6): the heap covers kMaxStreams streams of kStreamSize; count the distinct W's drawn (an upper bound of
    // those alive: a W's death is not seen, so it only grows: a diagnostic, it changes no state). One I line per new W, a W line past kMaxStreams.
    if (g_w_seen.insert(w).second) {
        const size_t n = g_w_seen.size();
        if (n > g_w_high) g_w_high = n;
        pool_line(n > kMaxStreams, "grass pool: instance stream 0x%llx drawn for the first time (%zu distinct so far, high-water %zu, the heap covers %u)%s",
                  static_cast<unsigned long long>(w), n, g_w_high, kMaxStreams, n > kMaxStreams ? ": MORE than the heap was sized for (diagnostic only)" : "");
    }
    if (room >= kStreamSize / 2) return;
    if (!g_stream_bad)
        NXLOG_E(kTag, "grass pool: the instance stream 0x%llx has %u KiB a frame, not our %u: the dense ring stays at 1.5x",
                static_cast<unsigned long long>(w), room / 1024, kStreamSize / 2048);
    g_stream_bad = true;
    publish_dense();
}

// Rule 7: the GPU heap's size as the game keeps it (fn 0x9bd190: the record of the id at main+0xc1012c), 0 if it cannot be read.
uint64_t gpu_heap_size(uint64_t main_base) {
    const uint32_t id = rd<uint32_t>(main_base + kGpuHeapId);
    if (!id || id > kHeapIds || !nxrt::mem::is_mapped(main_base + kHeapTable, 8)) return 0;
    const uint64_t pm = rd<uint64_t>(main_base + kHeapTable);
    if (!pm || !nxrt::mem::is_mapped(pm, 8)) return 0;
    const uint64_t rec = rd<uint64_t>(pm) + (id - 1) * kHeapRecBytes;
    return nxrt::mem::is_mapped(rec + kHeapRecSize, 8) ? rd<uint64_t>(rec + kHeapRecSize) : 0;
}

// Rule 7, the entry hook on the heaps' creator fn 0x75b2a0 (x0 = the config of their sizes; once, as the game starts its graphics):
// the block sets from the kernel region, then the GPU heap kHeapExtra larger; with both, the stream size for W. Else nothing.
int heap_hook(::Ctx *c, uint64_t, void *) {
    if (t_in_heap) return 0;   // the call below, running the creator itself
    const uint64_t cfg = c->x[0];
    uint64_t sets = 0;
    {
        std::lock_guard<std::mutex> g(g_mu);
        if (g_heap_seen) {   // made once; a second call runs as the game has it, and the heap it makes is not larger: fail closed
            if (g_pool_reserved && !g_stream_bad) {
                g_stream_bad = true;
                wr<uint32_t>(g_pool_main + kStreamSizeVar, kGameStreamSize);
                NXLOG_W(kTag, "grass pool: the heaps' creator ran again: the instance stream size is the game's again, the dense ring stays at 1.5x");
                publish_dense();
            }
            return 0;
        }
        g_heap_seen = true;
        const uint32_t have = cfg && nxrt::mem::is_mapped(cfg + kHeapCfgGpu, 4) ? rd<uint32_t>(cfg + kHeapCfgGpu) : 0;
        if (have != kGameGpuHeap) {
            NXLOG_W(kTag, "grass pool: the GPU heap is configured as %u KiB, not %u: nothing reserved, the dense grass ring stays at 1.5x",
                    have / 1024, kGameGpuHeap / 1024);
            return 0;
        }
        sets = nxrt::mem::alloc_kernel(kNeed.sets);
        if (!sets) {
            NXLOG_W(kTag, "grass pool: the kernel region has no %llu KiB for the cell pool block sets: nothing reserved, the dense grass "
                    "ring stays at 1.5x", static_cast<unsigned long long>(kNeed.sets / 1024));
            return 0;
        }
    }
    wr<uint32_t>(cfg + kHeapCfgGpu, static_cast<uint32_t>(kGameGpuHeap + kHeapExtra));
    t_in_heap = true;
    g_heap_make(c);   // the whole function: the registers are left as its return leaves them
    t_in_heap = false;
    const uint64_t got = gpu_heap_size(g_pool_main);
    std::lock_guard<std::mutex> g(g_mu);
    if (got < kGameGpuHeap + kHeapExtra) {
        NXLOG_W(kTag, "grass pool: the GPU heap came out at %llu KiB, not %llu: the instance stream stays the game's, the %llu KiB of "
                "block sets at 0x%llx unused, the dense grass ring at 1.5x", static_cast<unsigned long long>(got / 1024),
                static_cast<unsigned long long>((kGameGpuHeap + kHeapExtra) / 1024), static_cast<unsigned long long>(kNeed.sets / 1024),
                static_cast<unsigned long long>(sets));
        return 1;
    }
    g_book.reserve(sets, kSetBytes);
    for (unsigned i = 0; i < rules::kPoolSets; ++i) g_set_base[i].store(g_book.sets[i].base, std::memory_order_release);
    wr<uint32_t>(g_pool_main + kStreamSizeVar, kStreamSize);
    g_pool_reserved = true;
    publish_dense();
    NXLOG_I(kTag, "grass pool: reserved %llu MiB: %u cell pool block sets of %u x %u KiB at 0x%llx (kernel region, %llu MiB left) and "
            "the GPU heap %u -> %llu MiB for the %u KiB instance stream (the game's: %u KiB)",
            static_cast<unsigned long long>(kNeed.total() >> 20), rules::kPoolSets, kPoolBlocks, kPoolNode / 1024,
            static_cast<unsigned long long>(sets), static_cast<unsigned long long>(nxrt::mem::kernel_free() >> 20), kGameGpuHeap >> 20,
            static_cast<unsigned long long>(got >> 20), kStreamSize / 1024, kGameStreamSize / 1024);
    return 1;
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
        if (g_pool_reserved) {   // rule 7 (the grass probe reads W through checked loads)
            const uint64_t so = rd<uint64_t>(ctx + kCtxStream);
            const uint64_t w = so && nxrt::mem::is_mapped(so + kStreamObjW, 8) ? rd<uint64_t>(so + kStreamObjW) : 0;
            g_last_stream.store(w, std::memory_order_relaxed);
            stream_check(w);
        }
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

uint64_t last_stream() { return g_last_stream.load(std::memory_order_relaxed); }

double dense_reserved_range() { return g_dense_ok.load(std::memory_order_acquire) ? g_range : 0.0; }

bool dense_ring_ok() { return g_dense_ok.load(std::memory_order_acquire); }

uint64_t dense_epoch() { return g_dense_epoch.load(std::memory_order_acquire); }

bool pool_block_has(uint64_t addr, uint64_t len) {
    for (const auto &m : g_set_base) {
        const uint64_t b = m.load(std::memory_order_acquire);
        if (b && addr >= b && addr + len <= b + kSetBytes) return true;
    }
    return false;
}

uint64_t pool_bytes(uint64_t x) {
    std::lock_guard<std::mutex> g(g_mu);
    return kPoolNode + (g_book.set_of(x) >= 0 ? kSetBytes : 0);
}

namespace {

// Rules 6 and 7 at install: [xc1de] grass_dense (the range the player asked for, issue 0056) works out what to reserve, then every
// check (the code, the size word, the pointer the game reads it through, the functions), then the hooks. The reservation itself waits
// for the heaps' creator (heap_hook), so an exe without its site reserves nothing. A default install (grass_dense = auto, or up to
// 1.5) registers nothing and logs nothing. The range is read once: a larger one set later applies after a restart.
void install_pool(uint64_t main_base) {
    const std::string setting = nxrt::config_get_str("xc1de", "grass_dense", "auto");
    const double range = rules::parse_dense(setting.c_str());
    if (!(range > kDenseConsolePool)) return;
    kPoolBlocks = rules::pool_extra_blocks(range);
    kStreamSize = rules::stream_bytes(range);
    kSetBytes = static_cast<uint64_t>(kPoolBlocks) * kPoolNode;
    kHeapExtra = kMaxStreams * static_cast<uint64_t>(kStreamSize - kGameStreamSize) + (4ull << 20);
    kNeed = rules::Reserve{rules::kPoolSets * kSetBytes, kHeapExtra};
    if (kGameGpuHeap + kHeapExtra >= (1ull << 32)) return;   // the heap's size is a u32 (not reachable with the largest range)
    if (!rules::reserve_fits(kNeed, nxrt::mem::kernel_free(), kSetHeadroom)) {
        NXLOG_W(kTag, "grass pool: [xc1de] grass_dense = %s: the dense grass ring needs %llu MiB (the kernel region has %llu MiB "
                "left): nothing reserved, the ring stays at 1.5x", setting.c_str(),
                static_cast<unsigned long long>((kNeed.total() + (1 << 20) - 1) >> 20),
                static_cast<unsigned long long>(nxrt::mem::kernel_free() >> 20));
        return;
    }
    for (const Word &w : kPoolWords) {
        uint32_t v = 0;
        if (!nxrt::mem::is_mapped(main_base + w.off, 4) ||
            (std::memcpy(&v, reinterpret_cast<const void *>(main_base + w.off), 4), v != w.word)) {
            NXLOG_W(kTag, "grass pool: main+0x%llx is not the expected code (another build?): nothing reserved, the dense grass ring "
                    "stays at 1.5x", static_cast<unsigned long long>(w.off));
            return;
        }
    }
    const uint64_t var = main_base + kStreamSizeVar;
    const uint32_t have = nxrt::mem::is_mapped(var, 4) ? rd<uint32_t>(var) : 0;
    if (have != kGameStreamSize) {
        NXLOG_W(kTag, "grass pool: main+0x%llx holds 0x%x, not the instance stream's 0x%x: nothing reserved",
                static_cast<unsigned long long>(kStreamSizeVar), have, kGameStreamSize);
        return;
    }
    // The game reads the size through the pointer at main+0xbe3c30 (main+0x6dd9d4). At install the loader may not have relocated that
    // data word yet: it then holds the offset, not the address; both are accepted. Each W drawn is checked as well (rule 7).
    const uint64_t ptr_var = main_base + kStreamPtrVar;
    const uint64_t target = nxrt::mem::is_mapped(ptr_var, 8) ? rd<uint64_t>(ptr_var) : 0;
    if (target != var && target != kStreamSizeVar) {
        NXLOG_W(kTag, "grass pool: the pointer at main+0x%llx is 0x%llx, not main+0x%llx: nothing reserved",
                static_cast<unsigned long long>(kStreamPtrVar), static_cast<unsigned long long>(target),
                static_cast<unsigned long long>(kStreamSizeVar));
        return;
    }
    g_pool_main = main_base;
    g_range = range;
    g_ctor = nxrt::fn_lookup(main_base + kCtor);
    g_dtor = nxrt::fn_lookup(main_base + kDtor);
    g_heap_make = nxrt::fn_lookup(main_base + kHeapMake);
    if (!g_ctor || !g_dtor || !g_heap_make) {
        NXLOG_W(kTag, "grass pool: main+0x%llx / 0x%llx / 0x%llx are not lifted functions of this build: nothing reserved",
                static_cast<unsigned long long>(kCtor), static_cast<unsigned long long>(kDtor), static_cast<unsigned long long>(kHeapMake));
        return;
    }
    nxrt::hook_add_entry(main_base + kHeapMake, heap_hook);
    nxrt::hook_add_entry(main_base + kCtor, ctor_hook);
    nxrt::hook_add_entry(main_base + kDtor, dtor_hook);
    NXLOG_I(kTag, "grass pool: [xc1de] grass_dense = %s: %llu MiB for the dense grass ring past 1.5x (%u cell pool block sets of %u extra "
            "blocks, the GPU heap %llu MiB larger for a %u KiB instance stream), reserved as the game makes its heaps. Needs the entry hooks "
            "710075b2a0, 71006d8920 and 71006d9470 in sites-main.txt: without them no `reserved` line follows and the ring stays at "
            "1.5x", setting.c_str(), static_cast<unsigned long long>((kNeed.total() + (1 << 20) - 1) >> 20), rules::kPoolSets, kPoolBlocks,
            static_cast<unsigned long long>(kHeapExtra >> 20), kStreamSize / 1024);
}

}  // namespace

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
    if (g_reserved >= rules::kPool) install_pool(main_base);
}

}  // namespace xc1de_fx_arena
