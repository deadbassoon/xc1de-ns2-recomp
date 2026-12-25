// SPDX-License-Identifier: GPL-3.0-or-later
// RE notes for this area (addresses, layouts, what is known and open): docs/re/grass.md
// Issue 0108: the grass's per-frame cull in host code (XC1 DE NS2 2.0.0).
//
// In a grass field at the user's grass distance 4 two lifted culling functions cost ~1.1 ms of the frame builder per frame (0106 R2),
// most of it float tests through the guest register file. Both run here, the same work in the same order, bit for bit:
//
// 1. grass::NodeListCull main+0x6a6700 (entry hook; tail-called from grass::GridWalkGroups 0x69fc60): for every cell node of every
//    grid group: the fade step of a fading node (alpha +32, flags u16 +2), the sphere test against the camera's five planes
//    (cull::SphereInPlanes5 0x659f90, inline), and for a visible node: the layer record's instance count, a 16-bucket histogram of
//    its instances (bucket = a hash of the instance's address, the split stream regions of the draw 0x6aa520) and one call through
//    the layer's member-function pointer (lifted code, called as the game calls it).
// 2. grass::LayerCull main+0x6a6ec0 (entry hook; called from grass::LayerVisit 0x742de0): per root of the layer BVH,
//    grass::BvhNodeCull 0x6a6f60 (distance test, children sphere-tested, recursion) and at the leaves grass::BvhLeafAppend 0x6a73c0
//    (per item: distance bands, sphere test, the fade tracker 0x72b660 / 0x72b740 (lifted), count + histogram, one member call).
// The guest functions it calls (the member-function callbacks, the fade tracker, sqrtf) run lifted, with the arguments, return
// addresses and frame records the game's code gives them.
//
// `[xc1de] grass_cull_ab` (debug) proves it: each call runs lifted and in host code from the same memory, and every region the
// function and its member calls can write is compared (the nodes, the layer records and their histograms, the fade tracker, the
// list blocks and arenas the member calls append to: a different call, order or alpha shows there), and the callee-saved registers.
// With the key on the game gets the host result, or with native_grass_cull = 0 the lifted one.
#include "features/grass_cull.h"
#include "features/fx_arena_rules.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "nxrt/abi.h"
#include "nxrt/config.h"
#include "nxrt/dispatch.h"
#include "nxrt/hooks.h"
#include "nxrt/log.h"
#include "nxrt/memory.h"

#pragma clang fp contract(off)   // no fused multiply-add: the game's code has none here

namespace xc1de_grass_cull {
namespace {

constexpr const char *kTag = "xc1de.grass";

// The code this module replaces or relies on, checked by FNV-1a 64 before anything is armed.
struct Code {
    uint64_t a, b, h;
};
constexpr Code kCode[] = {
    {0x6a6700, 0x6a6d60, 0x2489509cece68ce6ull},   // grass::NodeListCull
    {0x6a6ec0, 0x6a6f60, 0x89b4bbce7dd1c172ull},   // grass::LayerCull
    {0x6a6f60, 0x6a70a0, 0x4f6a6ad402de0405ull},   // grass::BvhNodeCull
    {0x6a73c0, 0x6a76f0, 0xd582106519034332ull},   // grass::BvhLeafAppend
    {0x659f90, 0x65a080, 0x06090c8b17cd404cull},   // cull::SphereInPlanes5
    {0x657f50, 0x657fe0, 0x694091ae88d2dfd0ull},   // camera::Position (w1 = 0: camera + 1168)
    {0x675bb0, 0x675bc0, 0xc8ef43e6b192faf5ull},   // render::GetRenderer
};
constexpr uint64_t kNL = 0x6a6700, kLC = 0x6a6ec0;
constexpr uint64_t kRenderer = 0xc0fd10;                                    // render::GetRenderer's global
constexpr uint64_t kFadeGet = 0x72b660, kFadeSnap = 0x72b740, kSqrtf = 0x9d1380;
// Return addresses of the calls the host code makes (x30 as the game's code sets it, for stack walks).
constexpr uint64_t kRetNL = 0x6a67d8, kRetA = 0x6a7488, kRetB = 0x6a759c, kRetSnap1 = 0x6a7510, kRetSnap0 = 0x6a76a8;
constexpr uint64_t kRetGet1 = 0x6a75b4, kRetGet0 = 0x6a7634, kRetSqrt = 0x6a76b4, kRetRoot = 0x6a6f30, kRetChild = 0x6a7084;

nxrt::GuestFn g_nl_orig = nullptr, g_lc_orig = nullptr, g_fade_get = nullptr, g_fade_snap = nullptr, g_sqrtf = nullptr;
uint64_t g_main = 0;
bool g_ab = false, g_native = false;   // g_native: the game gets the host result (else, with the A/B, the lifted one)
std::atomic<int> g_first_nl{0}, g_first_lc{0};
thread_local int t_in = 0;   // inside our own run of the lifted code: the hooks pass

template <class T> inline T rd(uint64_t a) {
    T v;
    std::memcpy(&v, reinterpret_cast<const void *>(a), sizeof v);
    return v;
}
template <class T> inline void wr(uint64_t a, T v) { std::memcpy(reinterpret_cast<void *>(a), &v, sizeof v); }
inline uint64_t rd64(uint64_t a) { return rd<uint64_t>(a); }
inline uint32_t rd32(uint64_t a) { return rd<uint32_t>(a); }
inline uint32_t rd16(uint64_t a) { return rd<uint16_t>(a); }
// The layer record's instance count is a u16 the game lets wrap (issue 0056): a frame with more than 65535 instances read as a few,
// or as 0 (= empty) at exactly 65536. Held at 65535 here; the draw takes the stream length from the buckets' counts instead.
// Only the dense draw (fn 0x6aa520, grass_draw.cpp) does: the other grass draws still move the stream on by this count, so a layer of
// theirs named here explains a frame of broken grass (issue 0056). One line per layer number.
__attribute__((noinline)) void count_over(uint32_t layer) {
    static std::atomic<uint64_t> told{0};
    const uint64_t bit = 1ull << (layer & 63);
    if (!(told.fetch_or(bit, std::memory_order_relaxed) & bit))
        NXLOG_I(kTag, "grass cull: layer %u has more than 65535 instances in view: its count is held there", layer);
}
inline uint16_t sat16(uint32_t v, uint32_t layer) {
    if (v <= 0xffffu) return static_cast<uint16_t>(v);
    count_over(layer);
    return 0xffffu;
}
inline float rdf(uint64_t a) { return rd<float>(a); }
inline uint32_t fb(float f) {
    uint32_t b;
    std::memcpy(&b, &f, 4);
    return b;
}
inline float bf(uint32_t b) {
    float f;
    std::memcpy(&f, &b, 4);
    return f;
}
// A NaN result as AArch64 makes it (fp_nan_result32 of the lift): the first signalling operand quietened, else the first quiet
// one, else the default NaN.
inline float arm_nan(float a, float b) {
    const uint32_t A = fb(a), B = fb(b);
    const auto nan = [](uint32_t x) { return (x & 0x7f800000u) == 0x7f800000u && (x & 0x7fffffu); };
    if (nan(A) && !(A & 0x400000u)) return bf(A | 0x400000u);
    if (nan(B) && !(B & 0x400000u)) return bf(B | 0x400000u);
    if (nan(A)) return a;
    if (nan(B)) return b;
    return bf(0x7fc00000u);
}
inline float fadd(float a, float b) {
    const float r = a + b;
    return r == r ? r : arm_nan(a, b);
}
inline float fsub(float a, float b) {
    const float r = a - b;
    return r == r ? r : arm_nan(a, b);
}
inline float fmul(float a, float b) {
    const float r = a * b;
    return r == r ? r : arm_nan(a, b);
}
inline float fdiv(float a, float b) {
    const float r = a / b;
    return r == r ? r : arm_nan(a, b);
}
// v0 as the game's code leaves it after `ldr s0` / `fmov s0, w`: lane 0, the rest zero.
inline void set_s0(::Ctx *c, float f) {
    c->v[0].d[0] = 0;
    c->v[0].d[1] = 0;
    c->v[0].f[0] = f;
}

// cull::SphereInPlanes5 0x659f90: per plane i (xyz at +16+32i, w at +32+32i) d = w + ((x*px + y*py) + z*pz) (fmul .4s, faddp, fadd,
// fadd); `b.le` to the next plane, else 0. Unordered is `le`: a NaN passes the plane.
inline bool sphere(uint64_t planes, uint64_t centre, float bound) {
    const float cx = rdf(centre), cy = rdf(centre + 4), cz = rdf(centre + 8);
    for (int i = 0; i < 5; ++i) {
        const uint64_t p = planes + 16 + 32 * i;
        const float d = rdf(p + 16) + ((cx * rdf(p) + cy * rdf(p + 4)) + cz * rdf(p + 8));
        if (d > bound) return false;
    }
    return true;
}
// (d0*d0 + d1*d1) + d2*d2 with d = a - b (fsub .4s, fmul .4s, faddp, ext, fadd): only compared, so NaN payloads do not matter.
inline float dist2(uint64_t a, uint64_t b) {
    const float d0 = rdf(a) - rdf(b), d1 = rdf(a + 4) - rdf(b + 4), d2 = rdf(a + 8) - rdf(b + 8);
    return (d0 * d0 + d1 * d1) + d2 * d2;
}

// ---- member calls and the A/B recorder ---------------------------------------------------------------------------------------------
struct Call {
    uint64_t fn, x0, x1, x2;
    uint32_t w3, s0;
};
struct Rec {
    std::vector<Call> calls;   // the host run's member calls (A/B: the targets seen, the count)
};

// A member-function pointer {fn, adj} at obj + off, called on `base` as the game's code does (adj >> 1 moves this; adj bit 0 =
// virtual: fn is an offset into this's vtable).
struct Member {
    uint64_t fn, self;
};
inline Member member(uint64_t base, uint64_t obj, uint64_t off) {
    uint64_t fn = rd64(obj + off);
    const uint64_t adj = rd64(obj + off + 8);
    const uint64_t self = base + static_cast<uint64_t>(static_cast<int64_t>(adj) >> 1);
    if (adj & 1) fn = rd64(rd64(self) + fn);
    return {fn, self};
}
// The call: x0 = this, x1 = obj, x2, w3, s0 already in c->v[0]. rec (A/B): also recorded.
inline void member_call(::Ctx *c, const Member &m, uint64_t obj, uint64_t x2, uint32_t w3, uint64_t ret, Rec *rec) {
    if (rec) rec->calls.push_back({m.fn, m.self, obj, x2, w3, c->v[0].w[0]});
    c->x[0] = m.self;
    c->x[1] = obj;
    c->x[2] = x2;
    c->x[3] = w3;
    c->x[8] = m.fn;
    c->x[30] = g_main + ret;
    call_indirect(c, m.fn);
}

struct Stats {
    uint64_t nodes = 0, visible = 0, inst = 0, bvh = 0, items = 0, appended = 0, calls = 0;
};

// ---- 1. grass::NodeListCull main+0x6a6700 --------------------------------------------------------------------------------------------
// x0 = grid G, x1 = camera, x2 = the layer records' owner R. rec: see member_call.
void nl_run(::Ctx *c, Rec *rec, Stats &k) {
    const uint64_t G = c->x[0], cam = c->x[1], R = c->x[2];
    const uint64_t sp0 = c->x[31], fp0 = c->x[29], lr0 = c->x[30];
    // The frame of the game's function (sp - 128, record at sp + 32): the callbacks run below it, stack walks see the caller.
    const uint64_t sp = sp0 - 128;
    wr<uint64_t>(sp + 32, fp0);
    wr<uint64_t>(sp + 40, lr0);
    const float k15 = bf(0x3d888889u);   // 1/15
    const uint64_t rend = rd64(g_main + kRenderer);
    const float in_step = fmul(rdf(rend + 14580), k15), out_step = in_step;   // v8, v9 (read twice by the game, same value)
    const uint32_t groups = rd32(rd64(G));
    if (static_cast<int32_t>(groups) >= 1) {
        for (uint64_t g = 0; g != groups; ++g) {
            uint64_t node = rd64(rd64(G + 344) + 8 * g);
            if (!node) continue;
            const uint32_t layer = rd<uint8_t>(rd64(G + 8) + 12 * g + 4);
            for (; node; node = rd64(node + 40)) {
                if (!rd16(node)) continue;
                uint32_t fl = rd16(node + 2);
                if (fl & 0x100) continue;
                if (fl & 0x80) {   // fading
                    const bool cut = rd<uint8_t>(cam + 2786) & 1;
                    if ((fl & 0xc) == 4) {   // out
                        if (cut) {
                            wr<uint32_t>(node + 32, 0);
                        } else {
                            const float a = fsub(rdf(node + 32), out_step);
                            wr<float>(node + 32, a);
                            if (a <= 0.0f) wr<uint32_t>(node + 32, 0);   // b.hi: unordered keeps it
                        }
                    } else {   // in
                        bool done = cut;
                        if (!done) {
                            const float a = fadd(in_step, rdf(node + 32));
                            wr<float>(node + 32, a);
                            done = a >= 1.0f;   // b.lt goes on (unordered too)
                        }
                        if (done) {
                            fl &= 0xffffff7fu;
                            wr<uint32_t>(node + 32, 0x3f800000u);
                            wr<uint16_t>(node + 2, static_cast<uint16_t>(fl));
                        }
                    }
                }
                const uint32_t bbits = (fl & 0x40) ? 0x42624630u : (fl & 0x20) ? 0x41e24630u : (fl & 0x200) ? 0x41624630u : 0x40e24630u;
                const float bound = bf(bbits);
                ++k.nodes;
                if (!sphere(cam + 1392, node + 4, bound)) continue;
                ++k.visible;
                const uint64_t Q = rd64(R + 32) + (static_cast<uint64_t>(layer) << 6);
                wr<uint16_t>(Q + 32, sat16(rd16(Q + 32) + rd16(node), static_cast<uint32_t>(layer)));
                const uint32_t n = rd16(node);
                const uint64_t H = rd64(Q + 16);
                for (uint32_t i = 0; i < n; ++i) {
                    const uint32_t a = static_cast<uint32_t>(node + 88 + 32ull * i);
                    const uint64_t b = H + 2 * (((a >> 8) + (a >> 16) + (a >> 24)) & 15);
                    wr<uint16_t>(b, static_cast<uint16_t>(rd16(b) + 1));
                }
                k.inst += n;
                const uint64_t obj = rd64(Q + 56);
                const Member m = member(R, obj, 32);
                set_s0(c, bound);
                c->x[31] = sp;
                c->x[29] = sp + 32;
                ++k.calls;
                member_call(c, m, obj, node, layer, kRetNL, rec);
            }
        }
    }
    c->x[31] = sp0;
    c->x[29] = fp0;
    c->x[30] = lr0;
}

// ---- 2. grass::LayerCull main+0x6a6ec0 ---------------------------------------------------------------------------------------------
struct Lc {
    uint64_t O, cam;
    Rec *rec;
    Stats *k;
};

// grass::BvhLeafAppend 0x6a73c0: x0 = O, w1 = layer k, x2 = u32 item indices, w3 = count, x4 = camera. sp_e / fp_e / lr_e: the
// stack, frame and return address it is entered with (a tail call of BvhNodeCull: its caller's).
void leaf(::Ctx *c, const Lc &s, uint32_t k, uint64_t list, uint32_t count, uint64_t sp_e, uint64_t fp_e, uint64_t lr_e) {
    if (static_cast<int32_t>(count) < 1) return;
    const uint64_t sp = sp_e - 160;   // its frame, record at sp + 80
    wr<uint64_t>(sp + 80, fp_e);
    wr<uint64_t>(sp + 88, lr_e);
    const uint64_t O = s.O, cam = s.cam;
    const uint64_t rec = rd64(O) + static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(k)) * 24);
    const uint64_t qoff = static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(k))) << 6;
    const float r8 = rdf(rec + 8), r12 = rdf(rec + 12);
    const float v8 = fmul(r12, bf(0x3d4ccccdu));                  // 0.05
    const float v3 = fmul(r8, 2.5f);
    const float v10 = fmul(r12, r12);
    const float v9 = fsub(r12, v8);
    const float v13 = fmul(v3, v3), v12 = fmul(v9, v9);
    const float v11 = fmul(fmul(r8, bf(0x40533333u)), fmul(r8, bf(0x40533333u)));   // (r8 * 3.3)^2
    const float t17 = fmul(r8, bf(0x3fd9999au));                  // 1.7
    const float v14 = fmul(t17, t17);
    for (; count; --count, list += 4) {
        const uint64_t P = rd64(O + 8), T = rd64(O + 16);
        const uint64_t item = rd64(T) + (static_cast<uint64_t>(rd32(list)) << 4);
        ++s.k->items;
        const float d2 = dist2(item, P + 80);
        if (!(v10 >= d2)) continue;   // b.lt
        const float bound = rdf(rec + 8);
        if (!sphere(cam + 1392, item, bound)) continue;
        set_s0(c, bound);
        c->x[31] = sp;
        c->x[29] = sp + 80;
        // 0: skip, 1: type A (count + histogram [Q+0], member at [Q+48]+24), 2: type B ([Q+16], [Q+48+8]+32, s0 = the fade)
        int type;
        bool alpha_from_sqrt = false;
        float sq = 0.0f;
        const auto fade = [&](nxrt::GuestFn f, uint32_t w2, uint64_t ret) {
            c->x[0] = rd64(rd64(O + 8) + 40);
            c->x[1] = item;
            c->x[2] = w2;
            c->x[30] = g_main + ret;
            f(c);
        };
        if (v11 > d2) {   // b.le not taken (unordered takes it)
            const uint32_t snap = rd32(cam + 2792);
            if (v13 < d2) {   // b.pl not taken
                if (snap) {
                    fade(g_fade_snap, 1, kRetSnap1);
                    type = 1;
                } else {
                    fade(g_fade_get, 1, kRetGet1);
                    type = c->v[0].f[0] >= 1.0f ? 1 : 2;   // b.lt to type B (unordered too)
                }
            } else if (snap) {
                fade(g_fade_snap, 0, kRetSnap0);
                type = 0;
            } else if (v14 >= d2) {   // b.ge
                fade(g_fade_snap, 0, kRetSnap0);
                type = 0;
            } else {
                fade(g_fade_get, 0, kRetGet0);
                type = c->v[0].f[0] == 0.0f ? 0 : 2;   // b.eq skips
            }
        } else if (!(v12 < d2)) {   // b.pl
            type = 1;
        } else {
            sq = std::sqrt(d2);
            if (sq != sq) {   // the game calls sqrtf for a NaN result (errno)
                set_s0(c, d2);
                c->x[30] = g_main + kRetSqrt;
                g_sqrtf(c);
                sq = c->v[0].f[0];
            }
            set_s0(c, sq);
            alpha_from_sqrt = true;
            type = 2;
        }
        if (!type) continue;
        ++s.k->appended;
        const uint64_t P2 = rd64(O + 8);
        const uint64_t Q = rd64(P2 + 32) + qoff;
        wr<uint16_t>(Q + 32, sat16(rd16(Q + 32) + 1u, static_cast<uint32_t>(qoff >> 6)));
        const uint64_t b = 2 * (rd<uint8_t>(item + 15) & 15);
        const uint64_t H = rd64(Q + (type == 1 ? 0 : 16)) + b;
        wr<uint16_t>(H, static_cast<uint16_t>(rd16(H) + 1));
        const uint64_t obj = rd64(Q + (type == 1 ? 48 : 56));
        const Member m = member(P2, obj, type == 1 ? 24 : 32);
        if (alpha_from_sqrt) set_s0(c, fsub(1.0f, fdiv(fsub(sq, v9), v8)));
        c->x[31] = sp;
        c->x[29] = sp + 80;
        ++s.k->calls;
        member_call(c, m, obj, item, k, type == 1 ? kRetA : kRetB, s.rec);
    }
}

// grass::BvhNodeCull 0x6a6f60: x0 = O, x1 = node N, x2 = camera, s0 = the layer's distance.
void bvh(::Ctx *c, const Lc &s, uint64_t N, float dist, uint64_t sp_e, uint64_t fp_e, uint64_t lr_e) {
    ++s.k->bvh;
    const float r = fadd(rdf(N + 12), dist);
    const float d2 = dist2(N, s.cam + 1168);   // camera::Position(camera, 0)
    if (!(fmul(r, r) >= d2)) return;           // b.ge
    const uint32_t leaves = rd16(N + 24);
    if (leaves) {
        leaf(c, s, rd16(N + 28), rd64(rd64(s.O + 16) + 16) + rd32(N + 16), leaves, sp_e, fp_e, lr_e);
        return;
    }
    uint32_t n = rd16(N + 26);
    if (!n) return;
    const uint64_t sp = sp_e - 80;   // its frame, record at sp + 16
    wr<uint64_t>(sp + 16, fp_e);
    wr<uint64_t>(sp + 24, lr_e);
    for (uint64_t list = rd64(rd64(s.O + 16) + 16) + rd32(N + 20); n; --n, list += 2) {
        const uint64_t child = rd64(rd64(s.O + 16) + 8) + (static_cast<uint64_t>(rd16(list)) << 5);
        if (sphere(s.cam + 1392, child, rdf(child + 12))) bvh(c, s, child, dist, sp, sp + 16, g_main + kRetChild);
    }
}

// x0 = O, x1 = camera, x2 = P (stored at O+8), x3 = T (stored at O+16: roots [T+8], count [T+24]).
void lc_run(::Ctx *c, Rec *rec, Stats &k) {
    const uint64_t O = c->x[0], cam = c->x[1], P = c->x[2], T = c->x[3];
    const uint64_t sp0 = c->x[31], fp0 = c->x[29], lr0 = c->x[30];
    if (!rd32(T + 24)) return;
    const uint64_t sp = sp0 - 64;   // its frame, record at sp
    wr<uint64_t>(sp, fp0);
    wr<uint64_t>(sp + 8, lr0);
    wr<uint64_t>(O + 8, P);
    wr<uint64_t>(O + 16, T);
    const Lc s{O, cam, rec, &k};
    if (static_cast<int32_t>(rd32(T + 24)) >= 1) {
        for (int64_t i = 0;;) {
            const uint64_t root = rd64(rd64(O + 16) + 8) + 32 * static_cast<uint64_t>(i);
            const float dist = rdf(rd64(O) + static_cast<uint64_t>(rd16(root + 28)) * 24 + 12);
            bvh(c, s, root, dist, sp, sp, g_main + kRetRoot);
            if (!(++i < static_cast<int64_t>(static_cast<int32_t>(rd32(T + 24))))) break;
        }
    }
    c->x[31] = sp0;
    c->x[29] = fp0;
    c->x[30] = lr0;
}

// ---- [xc1de] grass_cull_ab (debug) ---------------------------------------------------------------------------------------------------
int64_t now_ns() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
struct Region {
    uint64_t a;
    size_t n;
};
void gather(const std::vector<Region> &rs, std::vector<uint8_t> &to) {
    size_t n = 0;
    for (const Region &r : rs) n += r.n;
    to.resize(n);
    size_t at = 0;
    for (const Region &r : rs) {
        std::memcpy(to.data() + at, reinterpret_cast<const void *>(r.a), r.n);
        at += r.n;
    }
}
void scatter(const std::vector<Region> &rs, const std::vector<uint8_t> &from) {
    size_t at = 0;
    for (const Region &r : rs) {
        std::memcpy(reinterpret_cast<void *>(r.a), from.data() + at, r.n);
        at += r.n;
    }
}
// Puts back only the bytes the first run changed (ref != pre). The regions are generous (kBlock past each block, kWindow past the
// arena cursor, possibly past the arena's end): a byte the run did not write is left alone, so a write by another thread into that
// slack between the snapshots is not undone, and the game with native_grass_cull = 0 keeps what a lifted-only run would see.
void restore_changed(const std::vector<Region> &rs, const std::vector<uint8_t> &pre, const std::vector<uint8_t> &ref) {
    size_t at = 0;
    for (const Region &r : rs) {
        uint8_t *dst = reinterpret_cast<uint8_t *>(r.a);
        const uint8_t *p = pre.data() + at, *q = ref.data() + at;
        size_t i = 0;
        for (; i + 8 <= r.n; i += 8)
            if (std::memcmp(p + i, q + i, 8) != 0)
                for (size_t j = i; j < i + 8; ++j)
                    if (p[j] != q[j]) dst[j] = p[j];
        for (; i < r.n; ++i)
            if (p[i] != q[i]) dst[i] = p[i];
        at += r.n;
    }
}

struct Plan {
    std::vector<Region> rs;
    std::vector<uint64_t> cursors;   // the list arenas' cursors ([owner+48] + 0x7160), to check the window held
};
bool mapped(uint64_t a, uint64_t n) { return a && n < (64ull << 20) && nxrt::mem::is_mapped(a, n); }
constexpr uint64_t kBlock = 0x800;     // a list block of the member calls (552 bytes for the 8-byte lists) and what follows, generously
constexpr uint64_t kWindow = 0x40000;  // the list arena beyond its cursor that one call may fill
// The member calls are list builders (0x6a86a0 / 0x6ad940 / 0x6ad970 for the node list, 0x6a8700 / 0x6ad6f0 / 0x6ad720 and
// 0x6a8760 / 0x6ad850 / 0x6ad8a0 for the leaves; docs/re/grass.md): each appends its argument to the block its object is (count +0,
// entries, member pointer +24 = the next state), takes a new block from the arena of [owner+48] (base +0x7150, u32 cursor +0x7160)
// when full and stores it in [Q+48] / [Q+56]. So both runs call them for real: with the cursor, the current blocks and the window
// past the cursor restored, the second run rewrites the same slots, and a different call (order, argument, alpha) shows in the bytes.
bool add_arena(Plan &p, uint64_t owner) {
    const uint64_t ar = rd64(owner + 48);
    if (!mapped(ar + 0x7150, 0x18)) return false;
    for (uint64_t cu : p.cursors)
        if (cu == ar + 0x7160) return true;
    const uint64_t base = rd64(ar + 0x7150);
    const int32_t cur = rd<int32_t>(ar + 0x7160);
    if (!base || cur < 0 || !mapped(base + cur, kWindow)) return false;
    p.cursors.push_back(ar + 0x7160);
    p.rs.push_back({ar + 0x7160, 4});
    p.rs.push_back({base + static_cast<uint64_t>(cur), kWindow});
    return true;
}
// A layer record Q (64 bytes) and what the cull writes through it: the count +32, the histograms [Q+16] (and [Q+0] for leaves), the
// list blocks [Q+56] (and [Q+48]) and their arena.
bool add_q(Plan &p, uint64_t Q, uint64_t owner, bool leaf) {
    for (const Region &r : p.rs)
        if (r.a == Q) return true;
    if (!mapped(Q, 64)) return false;
    p.rs.push_back({Q, 64});
    for (int h = leaf ? 0 : 1; h < 2; ++h) {
        const uint64_t a = rd64(Q + 16 * h);
        if (!mapped(a, 32)) return false;
        p.rs.push_back({a, 32});
    }
    for (int o = leaf ? 0 : 1; o < 2; ++o) {
        const uint64_t obj = rd64(Q + 48 + 8 * o);
        if (!mapped(obj, kBlock)) return false;
        p.rs.push_back({obj, kBlock});
        if (!add_arena(p, member(owner, obj, o ? 32 : 24).self)) return false;
    }
    return true;
}
bool plan_nl(::Ctx *c, Plan &p) {
    const uint64_t G = c->x[0], R = c->x[2];
    const uint32_t groups = rd32(rd64(G));
    uint64_t nodes = 0;
    for (uint64_t g = 0; static_cast<int32_t>(groups) >= 1 && g != groups; ++g) {
        uint64_t node = rd64(rd64(G + 344) + 8 * g);
        if (!node) continue;
        if (!add_q(p, rd64(R + 32) + (static_cast<uint64_t>(rd<uint8_t>(rd64(G + 8) + 12 * g + 4)) << 6), R, false)) return false;
        for (; node; node = rd64(node + 40)) {
            if (++nodes > 200000 || !mapped(node, 48)) return false;
            p.rs.push_back({node, 48});
        }
    }
    return true;
}
bool plan_lc(::Ctx *c, Plan &p) {
    const uint64_t O = c->x[0], P = c->x[2], T = c->x[3];
    p.rs.push_back({O + 8, 16});
    const uint64_t F = rd64(P + 40);   // the fade tracker
    if (mapped(F, 24)) {
        const uint32_t n = rd32(F + 16);
        if (n > 1000000) return false;
        p.rs.push_back({F, 24});
        if (n) {
            if (!mapped(rd64(F), 16ull * n) || !mapped(rd64(F + 8), 8ull * n)) return false;
            p.rs.push_back({rd64(F), 16ull * n});
            p.rs.push_back({rd64(F + 8), 8ull * n});
        }
    }
    // Every leaf's layer, the whole BVH (read only).
    std::vector<uint64_t> todo;
    const int32_t roots = static_cast<int32_t>(rd32(T + 24));
    for (int32_t i = 0; i < roots; ++i) todo.push_back(rd64(T + 8) + 32ull * i);
    uint64_t seen = 0;
    while (!todo.empty()) {
        const uint64_t N = todo.back();
        todo.pop_back();
        if (++seen > 500000 || !mapped(N, 32)) return false;
        if (rd16(N + 24)) {
            if (!add_q(p, rd64(P + 32) + (static_cast<uint64_t>(rd16(N + 28)) << 6), P, true)) return false;
            continue;
        }
        const uint64_t list = rd64(T + 16) + rd32(N + 20);
        for (uint32_t j = 0, n = rd16(N + 26); j < n; ++j) todo.push_back(rd64(T + 8) + (static_cast<uint64_t>(rd16(list + 2 * j)) << 5));
    }
    return true;
}

struct Ab {
    std::vector<uint8_t> pre, ref, stack;
    // since start, per function (0 node list, 1 layer cull)
    uint64_t compared[2] = {}, skipped[2] = {}, bad_mem[2] = {}, bad_regs[2] = {}, calls[2] = {};
    // this second
    uint64_t w_calls[2] = {};
    int64_t w_lifted_ns[2] = {}, w_native_ns[2] = {};
    Stats w;
    int64_t w_start = 0;
    int lines = 0;
    std::vector<uint64_t> targets;
};
thread_local Ab t_ab;

void note(Ab &a, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
void note(Ab &a, const char *fmt, ...) {
    if (a.lines >= 40) return;
    ++a.lines;
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    NXLOG_W(kTag, "grass cull ab: %s", buf);
}

void ab_tick(Ab &a, int64_t now) {
    if (!a.w_start) a.w_start = now;
    if (now - a.w_start < 1000000000ll) return;
    const Stats &w = a.w;
    NXLOG_I(kTag, "grass cull ab: last second node list %llu calls (%llu nodes, %llu visible, %llu instances) lifted %.2f ms, native "
            "%.2f ms; layer cull %llu calls (%llu BVH nodes, %llu items, %llu appended) lifted %.2f ms, native %.2f ms; %llu member calls; "
            "since start node list %llu compared (%llu skipped), layer cull %llu compared (%llu skipped), %llu member calls; differ: "
            "memory %llu/%llu bytes, registers %llu/%llu",
            (unsigned long long)a.w_calls[0], (unsigned long long)w.nodes, (unsigned long long)w.visible, (unsigned long long)w.inst,
            a.w_lifted_ns[0] / 1e6, a.w_native_ns[0] / 1e6, (unsigned long long)a.w_calls[1], (unsigned long long)w.bvh,
            (unsigned long long)w.items, (unsigned long long)w.appended, a.w_lifted_ns[1] / 1e6, a.w_native_ns[1] / 1e6,
            (unsigned long long)w.calls, (unsigned long long)a.compared[0], (unsigned long long)a.skipped[0],
            (unsigned long long)a.compared[1], (unsigned long long)a.skipped[1], (unsigned long long)(a.calls[0] + a.calls[1]),
            (unsigned long long)a.bad_mem[0], (unsigned long long)a.bad_mem[1],
            (unsigned long long)a.bad_regs[0], (unsigned long long)a.bad_regs[1]);
    a.w_start = now;
    a.w = Stats{};
    a.w_calls[0] = a.w_calls[1] = 0;
    a.w_lifted_ns[0] = a.w_lifted_ns[1] = a.w_native_ns[0] = a.w_native_ns[1] = 0;
}

// Bytes of the regions that differ from `ref` (logged as lifted / native by `lifted_is_ref`).
uint64_t compare(const std::vector<Region> &rs, const std::vector<uint8_t> &ref, bool lifted_is_ref, Ab &a, const char *what, uint64_t n) {
    uint64_t bad = 0;
    size_t at = 0;
    for (size_t i = 0; i < rs.size(); ++i) {
        const Region &r = rs[i];
        const uint8_t *p = reinterpret_cast<const uint8_t *>(r.a);
        if (std::memcmp(p, ref.data() + at, r.n) != 0) {
            for (size_t j = 0; j < r.n; ++j) {
                if (p[j] == ref[at + j]) continue;
                ++bad;
                const size_t w = j & ~static_cast<size_t>(3);
                uint32_t rv = 0, nv = 0;
                std::memcpy(&rv, ref.data() + at + w, std::min<size_t>(4, r.n - w));
                std::memcpy(&nv, p + w, std::min<size_t>(4, r.n - w));
                note(a, "%s %llu: region %zu (0x%llx, %zu bytes) offset 0x%zx: lifted %08x, native %08x", what, (unsigned long long)n, i,
                     (unsigned long long)r.a, r.n, j, lifted_is_ref ? rv : nv, lifted_is_ref ? nv : rv);
                j = w + 3;
            }
        }
        at += r.n;
    }
    return bad;
}

// One call both ways. kind 0 = node list, 1 = layer cull. Returns 1 (the function's work is done).
int ab_run(::Ctx *c, int kind) {
    Ab &a = t_ab;
    Plan p;
    const bool ok = kind ? plan_lc(c, p) : plan_nl(c, p);
    Stats k;
    if (!ok) {   // not comparable: the game gets its own code, or the host code
        ++a.skipped[kind];
        if (!g_native) {
            ++t_in;
            (kind ? g_lc_orig : g_nl_orig)(c);
            --t_in;
        } else {
            (kind ? lc_run : nl_run)(c, nullptr, k);
        }
        return 1;
    }
    gather(p.rs, a.pre);
    const std::vector<Region> stack = {{c->x[31] - 0x4000, 0x4000}};
    gather(stack, a.stack);
    const ::Ctx before = *c;
    Rec rec;
    std::vector<int32_t> cur0;
    for (uint64_t cu : p.cursors) cur0.push_back(rd<int32_t>(cu));
    int64_t tl = 0, tn = 0;
    const auto run_lifted = [&] {
        ++t_in;
        const int64_t t0 = now_ns();
        (kind ? g_lc_orig : g_nl_orig)(c);
        tl = now_ns() - t0;
        --t_in;
    };
    const auto run_native = [&] {
        const int64_t t0 = now_ns();
        (kind ? lc_run : nl_run)(c, &rec, k);
        tn = now_ns() - t0;
    };
    // The reference first, the version the game keeps second: with native_grass_cull the host code, else the game's code.
    if (g_native) run_lifted();
    else run_native();
    const ::Ctx first = *c;
    gather(p.rs, a.ref);
    uint64_t used = 0;   // the arenas filled within the window?
    for (size_t i = 0; i < p.cursors.size(); ++i)
        used = std::max<uint64_t>(used, static_cast<uint64_t>(static_cast<int64_t>(rd<int32_t>(p.cursors[i])) - cur0[i]));
    restore_changed(p.rs, a.pre, a.ref);
    scatter(stack, a.stack);
    *c = before;
    if (g_native) run_native();
    else run_lifted();
    for (size_t i = 0; i < p.cursors.size(); ++i)
        used = std::max<uint64_t>(used, static_cast<uint64_t>(static_cast<int64_t>(rd<int32_t>(p.cursors[i])) - cur0[i]));
    const char *what = kind ? "layer cull" : "node list";
    if (used + kBlock > kWindow) {
        ++a.skipped[kind];
        note(a, "%s: the member calls used 0x%llx bytes of their arena, more than the window: not compared", what, (unsigned long long)used);
        return 1;
    }
    const uint64_t n = ++a.compared[kind];
    const uint64_t bad = compare(p.rs, a.ref, g_native, a, what, n);
    for (const Call &l : rec.calls) {
        if (a.targets.size() >= 8) break;
        bool seen = false;
        for (uint64_t t : a.targets) seen |= t == l.fn;
        if (seen) continue;
        a.targets.push_back(l.fn);
        NXLOG_I(kTag, "grass cull ab: %s member call target 0x%llx (main+0x%llx)", what, (unsigned long long)l.fn,
                (unsigned long long)(l.fn - g_main));
    }
    // What the caller can read afterwards: the callee-saved registers, sp, x29, x30 (x0..x18 and v0..v7 are dead after both calls:
    // the callers 0x742de0 / 0x69f89c set every one they read; docs/re/grass.md).
    uint64_t bad_regs = 0;
    for (int r = 19; r <= 31; ++r)
        if (first.x[r] != c->x[r]) {
            ++bad_regs;
            note(a, "%s %llu: x%d first run 0x%llx, second 0x%llx", what, (unsigned long long)n, r, (unsigned long long)first.x[r],
                 (unsigned long long)c->x[r]);
        }
    for (int r = 8; r <= 15; ++r)
        if (first.v[r].d[0] != c->v[r].d[0]) {
            ++bad_regs;
            note(a, "%s %llu: d%d first run 0x%llx, second 0x%llx", what, (unsigned long long)n, r, (unsigned long long)first.v[r].d[0],
                 (unsigned long long)c->v[r].d[0]);
        }
    a.bad_mem[kind] += bad;
    a.bad_regs[kind] += bad_regs;
    a.calls[kind] += rec.calls.size();
    ++a.w_calls[kind];
    a.w_lifted_ns[kind] += tl;
    a.w_native_ns[kind] += tn;
    a.w.nodes += k.nodes;
    a.w.visible += k.visible;
    a.w.inst += k.inst;
    a.w.bvh += k.bvh;
    a.w.items += k.items;
    a.w.appended += k.appended;
    a.w.calls += k.calls;
    ab_tick(a, now_ns());
    return 1;
}

// ---- hooks -------------------------------------------------------------------------------------------------------------------------
int nl_hook(::Ctx *c, uint64_t, void *) {
    if (t_in) return 0;
    if (!g_first_nl.exchange(1))
        NXLOG_I(kTag, "grass cull: first node list cull of main+0x%llx through its entry hook: host code runs it%s",
                static_cast<unsigned long long>(kNL), g_ab ? " ([xc1de] grass_cull_ab: also lifted, compared)" : "");
    if (g_ab) return ab_run(c, 0);
    Stats k;
    nl_run(c, nullptr, k);
    return 1;
}
int lc_hook(::Ctx *c, uint64_t, void *) {
    if (t_in) return 0;
    if (!g_first_lc.exchange(1))
        NXLOG_I(kTag, "grass cull: first layer cull of main+0x%llx through its entry hook: host code runs it%s",
                static_cast<unsigned long long>(kLC), g_ab ? " ([xc1de] grass_cull_ab: also lifted, compared)" : "");
    if (g_ab) return ab_run(c, 1);
    Stats k;
    lc_run(c, nullptr, k);
    return 1;
}

uint64_t fnv(uint64_t a, uint64_t b) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (const uint8_t *p = reinterpret_cast<const uint8_t *>(a), *end = reinterpret_cast<const uint8_t *>(b); p != end; ++p)
        h = (h ^ *p) * 0x100000001b3ull;
    return h;
}

}  // namespace

bool active() { return g_native && !g_ab && g_first_nl.load(std::memory_order_acquire) && g_first_lc.load(std::memory_order_acquire); }

void install(uint64_t main_base) {
    // A dense grass range past 2.5x needs this version (issue 0056: it holds the layer's u16 count at 65535, the game's wraps), so the
    // range turns it on unless the ini says otherwise.
    const bool range_needs_it = xc1de_fx_arena::rules::parse_dense(nxrt::config_get_str("xc1de", "grass_dense", "auto").c_str()) > 2.5;
    g_native = nxrt::config_get_bool("xc1de", "native_grass_cull", range_needs_it && !nxrt::config_has("xc1de", "native_grass_cull"));
    g_ab = nxrt::config_get_bool("xc1de", "grass_cull_ab", false);
    if (!g_native && !g_ab) {
        NXLOG_I(kTag, "grass cull: [xc1de] native_grass_cull = 0: the game's own code");
        return;
    }
    for (const Code &k : kCode) {
        if (!nxrt::mem::is_mapped(main_base + k.a, k.b - k.a)) {
            NXLOG_W(kTag, "grass cull: main+0x%llx is not mapped: not armed", static_cast<unsigned long long>(k.a));
            return;
        }
        if (fnv(main_base + k.a, main_base + k.b) != k.h) {
            NXLOG_W(kTag, "grass cull: main+0x%llx is not the expected code (another build?): not armed", static_cast<unsigned long long>(k.a));
            return;
        }
    }
    if (!nxrt::mem::is_mapped(main_base + kRenderer, 8)) {
        NXLOG_W(kTag, "grass cull: the renderer pointer main+0x%llx is not mapped: not armed", static_cast<unsigned long long>(kRenderer));
        return;
    }
    g_main = main_base;
    g_nl_orig = nxrt::fn_lookup(main_base + kNL);
    g_lc_orig = nxrt::fn_lookup(main_base + kLC);
    g_fade_get = nxrt::fn_lookup(main_base + kFadeGet);
    g_fade_snap = nxrt::fn_lookup(main_base + kFadeSnap);
    g_sqrtf = nxrt::fn_lookup(main_base + kSqrtf);
    if (!g_nl_orig || !g_lc_orig || !g_fade_get || !g_fade_snap || !g_sqrtf) {
        NXLOG_W(kTag, "grass cull: the culls or their callees are not lifted functions of this build: not armed");
        return;
    }
    nxrt::hook_add_entry(main_base + kNL, nl_hook);
    nxrt::hook_add_entry(main_base + kLC, lc_hook);
    NXLOG_I(kTag, "grass cull: host code for the node list cull main+0x%llx and the layer cull main+0x%llx (needs the sites entryhook "
            "71006a6700 / 71006a6ec0 in sites-main.txt: without them the game's own code runs, and no `first` line follows)%s",
            static_cast<unsigned long long>(kNL), static_cast<unsigned long long>(kLC),
            g_ab ? (g_native ? "; [xc1de] grass_cull_ab = 1 (debug): the game gets the host result"
                             : "; [xc1de] grass_cull_ab = 1 (debug) with native_grass_cull = 0: the game gets the lifted result")
                 : "");
}

}  // namespace xc1de_grass_cull
