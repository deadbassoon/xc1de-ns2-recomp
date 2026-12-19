// SPDX-License-Identifier: GPL-3.0-or-later
// RE notes for this area (addresses, layouts, what is known and open): docs/re/grass.md
// Issue 0110: grass placement in host code (XC1 DE NS2 2.0.0), the work of a camera cut.
//
// At a camera cut the frame builder rebuilds the whole grass grid in one frame (grass::GridWalkGroups 0x69fc60, every group, no
// per-walk cap): at the user's grass distance 4 / dense x2.5 that is ~130k ground samples of the dense ring, ~0.36 us each lifted,
// a 57 ms frame (issue 0110). Two pieces of it run here, the same work in the same order, bit for bit:
//
// 1. grass::GroundTriTest main+0x6a11c0 (entry hook): one sample ([G+0xd0], [G+0xd8]) against one terrain triangle T: the mask
//    test, three edge cross products, then on a hit the height (plane of T), the normal, and the colour interpolated from the two
//    edges the sample's x crosses, kept with a probability from its alpha (the game's random number, main+0x99a9c0). It runs for the
//    callers that stay lifted (kind-2 walks 0x6a1ee0, 0x6a5368..0x6a5fc8).
// 2. The per-sample loop of grass::CellWalkKind3 main+0x6a3ba0 (0x6a3fe4..0x6a43a4): jitter (two random floats, 0x99ab00), every
//    terrain mesh whose box holds the sample, its grid BVH down to a leaf, the leaf's triangles (1, inline), the mesh's instance
//    BVH (0x6a2260, lifted), then per height found the colour variation (0x99a8e0) and the height bin (0x6a2d40, lifted). Taken over
//    by mid-function hooks at the two places the loop passes between samples (0x6a3fcc after a sample with ground, 0x6a4394 after
//    one without): the hook runs the cell's remaining samples and hands back a state from which the lifted code leaves the loop.
//    The first sample of each cell runs lifted (it is entered from the cell set-up, not through either place).
// The random numbers are the game's Mersenne twister (state at main+0xc245e8, count +0xc24fa8, pointer +0xc24fb0) drawn in the
// same order; its refill (0x652b00) is the lifted function. Scratch the game keeps on its stack (the triangle test's two edge
// crossings) lives at the same guest stack addresses, so even a degenerate triangle reads what the game would.
//
// `[xc1de] grass_place_ab` (debug) proves it: each triangle test from lifted code runs lifted and native on the same input (outputs,
// stack scratch, random state, result compared); each cell's sample loop runs lifted to its end (a third mid-function hook at
// 0x6a43a4 stops the lifted continuation there), its writes are kept, the input restored, then the host loop runs and every
// region the loop can write is compared (the grid, the height list, the five height bins, the random state, the pool header,
// the whole cell pool and the cell's node list head and tail). Timed both ways.
#include "features/grass_place.h"

#include <immintrin.h>
#include <intrin.h>

#include <atomic>
#include <chrono>
#include <climits>
#include <cstdint>
#include <cstring>
#include <vector>

#include "nxrt/abi.h"
#include "nxrt/config.h"
#include "nxrt/dispatch.h"
#include "nxrt/hooks.h"
#include "nxrt/log.h"
#include "nxrt/memory.h"

#pragma clang fp contract(off)   // every multiply-add below is fused only where it says so (the comparison is bit for bit)

#define NGP_FMA __attribute__((target("fma")))

namespace xc1de_grass_place {
namespace {

constexpr const char *kTag = "xc1de.grass";

// The code this module replaces or relies on, checked by FNV-1a 64 before anything is armed.
constexpr uint64_t kTri = 0x6a11c0, kTriEnd = 0x6a1790, kTriHash = 0x4e899b8e8274284full;      // grass::GroundTriTest (+ padding)
constexpr uint64_t kWalk = 0x6a3ba0, kWalkEnd = 0x6a46cc, kWalkHash = 0xd43ca8db286d7857ull;   // grass::CellWalkKind3
constexpr uint64_t kRng = 0x99a8e0, kRngEnd = 0x99ab90, kRngHash = 0x7985ae4750420f58ull;      // the random number functions
// Mid-function hook sites in 0x6a3ba0: between samples after one with ground (x23 = the bins' failure bits), after one without,
// and the loop's exit (only the A/B check acts there).
constexpr uint64_t kAtHits = 0x6a3fcc, kAtNoHit = 0x6a4394, kAtExit = 0x6a43a4;
constexpr uint64_t kInstWalk = 0x6a2260, kBin = 0x6a2d40, kRefill = 0x652b00;
constexpr uint64_t kRngTable = 0xc245e8, kRngCount = 0xc24fa8, kRngPtr = 0xc24fb0, kRngBlock = 0xc24fb8 - 0xc245e8;
// Return addresses of the calls the host code stands in for (x30 as the game's code sets it, for stack walks).
constexpr uint64_t kRetJit1 = 0x6a4000, kRetJit2 = 0x6a4014, kRetTri = 0x6a41c4, kRetInst = 0x6a4250, kRetBin = 0x6a42c0;
constexpr uint64_t kRetVar[3] = {0x6a42f8, 0x6a4318, 0x6a4338};
constexpr uint64_t kRetRand[4] = {0x6a1514, 0x6a1584, 0x6a15f4, 0x6a166c};   // in the triangle test, per colour path
constexpr uint64_t kRetRandV[3] = {0x6a16cc, 0x6a1704, 0x6a173c};            // the vertex-colour paths
constexpr uint32_t kPoolBytes = 0x380000;

nxrt::GuestFn g_bin = nullptr, g_inst = nullptr, g_refill = nullptr, g_tri_orig = nullptr;
nxrt::GuestFn g_cont_hits = nullptr, g_cont_nohit = nullptr;   // the lifted code from each site on (A/B reference)
uint64_t g_main = 0;
bool g_ab = false, g_loop = false, g_native = true;   // g_native: the game gets the host result (else, with the A/B, the lifted one)
std::atomic<int> g_first_tri{0}, g_first_loop{0};
thread_local int t_in = 0;          // inside our own run of the lifted code: every hook of this module passes
thread_local bool t_stopped = false;   // the A/B reference reached the loop's exit

template <class T> inline T rd(uint64_t a) {
    T v;
    std::memcpy(&v, reinterpret_cast<const void *>(a), sizeof v);
    return v;
}
template <class T> inline void wr(uint64_t a, T v) { std::memcpy(reinterpret_cast<void *>(a), &v, sizeof v); }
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
inline float fneg(float a) { return bf(fb(a) ^ 0x80000000u); }
inline float fabs32(float a) { return bf(fb(a) & 0x7fffffffu); }
NGP_FMA inline float fma32(float a, float b, float c) { return __builtin_fmaf(a, b, c); }
// fcvtzs w, s: toward zero, saturating, NaN -> 0.
inline int32_t cvtzs(float f) {
    const double v = f;
    if (v != v) return 0;
    if (v >= 2147483647.0) return INT_MAX;
    if (v <= -2147483648.0) return INT_MIN;
    return static_cast<int32_t>(v);
}
inline uint32_t sdiv32(uint32_t a, uint32_t b) {
    if (!b) return 0;
    if (a == 0x80000000u && b == 0xffffffffu) return a;
    return static_cast<uint32_t>(static_cast<int32_t>(a) / static_cast<int32_t>(b));
}
// fcmp a, b then the condition the game's code tests (unordered: N=0 Z=0 C=1 V=1).
inline bool c_lt(float a, float b) { return !(a >= b); }   // b.lt
inline bool c_gt(float a, float b) { return a > b; }       // b.gt
inline bool c_mi(float a, float b) { return a < b; }       // b.mi
inline bool c_le(float a, float b) { return !(a > b); }    // b.le
inline bool c_ge(float a, float b) { return a >= b; }      // b.ge
inline bool c_pl(float a, float b) { return !(a < b); }    // b.pl
inline bool c_ls(float a, float b) { return a <= b; }      // b.ls

struct V4 {
    float f[4];
};
inline V4 vmul(const V4 &a, float s) { return {{a.f[0] * s, a.f[1] * s, a.f[2] * s, a.f[3] * s}}; }
inline V4 vadd(const V4 &a, const V4 &b) { return {{a.f[0] + b.f[0], a.f[1] + b.f[1], a.f[2] + b.f[2], a.f[3] + b.f[3]}}; }

// ---- the game's random numbers (main+0x99a8e0 / 0x99a9c0 / 0x99ab00) --------------------------------------------------------------
// One tempered word of the twister. `sp` / `fpv` are the caller's stack and frame pointers at the call, `frame` the function's frame
// size, `ret` the function's own return address of its refill call, `caller_ret` the call's: the refill (lifted) then runs where,
// and with the frame records, the game's would.
uint32_t rng_word(::Ctx *c, uint64_t sp, uint64_t fpv, uint64_t frame, uint64_t ret, uint64_t caller_ret) {
    const uint64_t cnt = g_main + kRngCount, ptr = g_main + kRngPtr;
    const int32_t old = rd<int32_t>(cnt);
    wr<uint32_t>(cnt, static_cast<uint32_t>(old) - 1u);
    if (!(old > 1)) {   // b.gt after subs w9, w9, #1: refill when the count was 1 or less
        const uint64_t sp0 = c->x[31], fp0 = c->x[29];
        c->x[31] = sp - frame;
        wr<uint64_t>(c->x[31], fpv);   // the function's frame record, as its prologue writes it
        wr<uint64_t>(c->x[31] + 8, g_main + caller_ret);
        c->x[29] = c->x[31];
        c->x[0] = g_main + kRngTable;
        c->x[30] = g_main + ret;
        g_refill(c);
        c->x[31] = sp0;
        c->x[29] = fp0;
    }
    const uint64_t p = rd<uint64_t>(ptr);
    wr<uint64_t>(ptr, p + 4);
    uint32_t y = rd<uint32_t>(p);
    y ^= y >> 11;
    y ^= (y << 7) & 0x9d2c5680u;
    y ^= (y << 15) & 0xefc60000u;
    return y;
}
// 0x99ab00: a float in [0, 1]: y * (1 / (2^32 - 1)) in double (MT19937's genrand_real1; the constant is the double 0x3df0000000100000,
// not 2^-32: with 2^-32 a tie between two floats rounds to even where the game rounds up), then to float.
inline float rng_float(::Ctx *c, uint64_t sp, uint64_t fpv, uint64_t caller_ret) {
    uint32_t y = rng_word(c, sp, fpv, 16, 0x99ab2c, caller_ret);
    y ^= y >> 18;
    constexpr uint64_t kRealBits = 0x3df0000000100000ull;
    double k;
    std::memcpy(&k, &kRealBits, 8);
    return static_cast<float>(static_cast<double>(y) * k);
}
// 0x99a8e0: 31 bits.
inline uint32_t rng_u31(::Ctx *c, uint64_t sp, uint64_t fpv, uint64_t caller_ret) {
    const uint32_t y = rng_word(c, sp, fpv, 16, 0x99a90c, caller_ret);
    return ((y >> 19) & 0x1fffu) ^ (y >> 1);
}
// 0x99a9c0 with w0 = 250.
inline uint32_t rng_250(::Ctx *c, uint64_t sp, uint64_t fpv, uint64_t caller_ret) {
    const uint32_t y = rng_word(c, sp, fpv, 32, 0x99a9fc, caller_ret);
    const uint32_t r = ((y >> 19) & 0x1fffu) ^ (y >> 1);
    return r - sdiv32(r, 250) * 250;
}

// ---- 1. grass::GroundTriTest main+0x6a11c0 -------------------------------------------------------------------------------------------
// G = the grid (x0), T = the triangle (x1), sp = the caller's stack pointer. Returns w0 (0 or 1). Same operations in the same order
// as the game's code; `fma32` where it has fmadd / fmsub / fnmsub. The edge crossings go to the game's own stack slots
// (x29 - 8: alphas, x29 - 48: colours, x29 - 56: z, with x29 = sp - 64).
NGP_FMA uint32_t tri_test(::Ctx *c, uint64_t G, uint64_t T, uint64_t sp) {
    if (!(rd<uint32_t>(T + 0x20) & rd<uint32_t>(G + 0x70))) return 0;
    const uint64_t M = rd<uint64_t>(G + 0x58);
    const uint64_t vb = rd<uint64_t>(M + 0x18);
    const uint64_t A = vb + (static_cast<uint64_t>(rd<uint32_t>(T)) << 3), B = vb + (static_cast<uint64_t>(rd<uint32_t>(T + 4)) << 3),
                   C = vb + (static_cast<uint64_t>(rd<uint32_t>(T + 8)) << 3);
    const float px = rd<float>(G + 0xd0), pz = rd<float>(G + 0xd8);
    const float s1 = rd<float>(A) - px, s2 = rd<float>(A + 4) - pz;
    const float s6 = rd<float>(B) - px, s5 = rd<float>(B + 4) - pz;
    const float s4 = rd<float>(C) - px, s3 = rd<float>(C + 4) - pz;
    const float cab = fma32(s2, s6, fneg(s1 * s5));
    const float cbc = fma32(s5, s4, fneg(s6 * s3));
    if (c_lt(cab * cbc, 0.0f)) return 0;
    const float cca = fma32(s3, s1, fneg(s4 * s2));
    if (c_lt(cab * cca, 0.0f)) return 0;
    if (c_lt(cca * cbc, 0.0f)) return 0;

    // Inside: height from the triangle's plane, the normal, then the colour.
    const uint64_t P = rd<uint64_t>(M + 0x20) + static_cast<uint64_t>(rd<uint32_t>(T + 0x18)) * 12;
    const uint64_t N = rd<uint64_t>(M + 0x28) + static_cast<uint64_t>(rd<uint32_t>(T + 0x1c)) * 12;
    float h = fma32(rd<float>(P), s1, rd<float>(P + 8));
    h = fma32(rd<float>(P + 4), s2, h);
    wr<float>(G + 0xd4, h);
    wr<uint32_t>(G + 0xe0, rd<uint32_t>(N) ^ 0x80000000u);
    wr<uint32_t>(G + 0xe4, rd<uint32_t>(N + 4));
    wr<uint32_t>(G + 0xe8, rd<uint32_t>(N + 8) ^ 0x80000000u);
    const uint64_t cols = rd<uint64_t>(M + 0x30);
    const uint64_t ca = cols + (static_cast<uint64_t>(rd<uint32_t>(T + 0xc)) << 2),
                   cb = cols + (static_cast<uint64_t>(rd<uint32_t>(T + 0x10)) << 2),
                   cc = cols + (static_cast<uint64_t>(rd<uint32_t>(T + 0x14)) << 2);
    const uint8_t a0 = rd<uint8_t>(ca), a1 = rd<uint8_t>(ca + 1), a2 = rd<uint8_t>(ca + 2), a3 = rd<uint8_t>(ca + 3);
    const uint8_t b0 = rd<uint8_t>(cb), b1 = rd<uint8_t>(cb + 1), b2 = rd<uint8_t>(cb + 2), b3 = rd<uint8_t>(cb + 3);
    const uint8_t c0 = rd<uint8_t>(cc), c1 = rd<uint8_t>(cc + 1), c2 = rd<uint8_t>(cc + 2), c3 = rd<uint8_t>(cc + 3);
    const V4 VA{{static_cast<float>(a0), static_cast<float>(a1), static_cast<float>(a2), 0.0f}};
    const V4 VB{{static_cast<float>(b0), static_cast<float>(b1), static_cast<float>(b2), 0.0f}};
    const V4 VC{{static_cast<float>(c0), static_cast<float>(c1), static_cast<float>(c2), 0.0f}};
    const float fa3 = a3, fb3 = b3, fc3 = c3;
    const float one = 1.0f, lo = bf(0xba83126fu), hi = bf(0x3a83126fu);   // -0.001, 0.001

    const uint64_t fp = sp - 64;   // the function's x29
    const uint64_t EA = fp - 8, VS = fp - 48, ZS = fp - 56;
    const uint64_t fsp = sp - 192;   // its sp (the random call's frame goes below)

    V4 res;
    float wa = 0.0f, wb = 0.0f;   // the two weights of the result's colours
    int32_t alpha = 0;
    int path = 0;       // which random call (return address) a probability test uses
    const float pab = s1 * s6, pbc = s6 * s4;
    uint32_t k = 0;
    if (c_ls(pab, 0.0f)) {
        if (c_ge(pab, lo)) {   // 0x6a1538: x on (or within 0.001 of) A or B
            const float d0 = fabs32(s2), d1 = fabs32(s5);
            const float sum = d0 + d1;
            if (sum == 0.0f) {   // 0x6a16b8: A's colour
                if (a3 <= 249) {
                    if (static_cast<int32_t>(rng_250(c, fsp, fp, kRetRandV[0])) > static_cast<int32_t>(a3)) return 0;
                }
                wr<uint8_t>(G + 0xdc, a0);
                wr<uint8_t>(G + 0xdd, a1);
                wr<uint8_t>(G + 0xde, a2);
                return 1;
            }
            const float inv = one / sum;
            const float w1 = fma32(fneg(d1), inv, one), w4 = fma32(fneg(d0), inv, one);
            alpha = cvtzs(fma32(fa3, w4, w1 * fb3));
            path = 1;
            if (alpha < 250 && static_cast<int32_t>(rng_250(c, fsp, fp, kRetRand[path])) > alpha) return 0;
            res = vadd(vmul(VA, w4), vmul(VB, w1));
            goto colour;
        }
        {   // A-B crossing into slot 0
            const float a1f = fabs32(s1), a6 = fabs32(s6);
            k = 1;
            const float inv = one / (a1f + a6);
            const float wA = fma32(fneg(a6), inv, one), wB = fma32(fneg(a1f), inv, one);
            const float t = a1f * inv;
            const float bY = rd<float>(B + 4);
            wr<float>(EA, fma32(fa3, wB, wA * fb3));
            const V4 v = vadd(vmul(VA, wB), vmul(VB, wA));
            std::memcpy(reinterpret_cast<void *>(VS), v.f, 16);
            const float aY = rd<float>(A + 4);
            wr<float>(ZS, fma32(t, bY - aY, aY));
        }
    }
    // 0x6a13b8: the B-C edge
    if (!c_pl(pbc, 0.0f)) {
        if (c_ge(pbc, lo)) {   // 0x6a161c: x within 0.001 of B or C
            const float d0 = fabs32(s5), d1 = fabs32(s3);
            const float sum = d0 + d1;
            if (sum == 0.0f) {   // 0x6a1728: B's colour
                if (b3 <= 249) {
                    if (!(static_cast<int32_t>(rng_250(c, fsp, fp, kRetRandV[2])) <= static_cast<int32_t>(b3))) return 0;
                }
                wr<uint8_t>(G + 0xdc, b0);
                wr<uint8_t>(G + 0xdd, b1);
                wr<uint8_t>(G + 0xde, b2);
                return 1;
            }
            const float inv = one / sum;
            const float w1 = fma32(fneg(d1), inv, one), w4 = fma32(fneg(d0), inv, one);
            alpha = cvtzs(fma32(fb3, w4, w1 * fc3));
            path = 3;
            if (alpha < 250 && static_cast<int32_t>(rng_250(c, fsp, fp, kRetRand[path])) > alpha) return 0;
            res = vadd(vmul(VB, w4), vmul(VC, w1));
            goto colour;
        }
        const float a6 = fabs32(s6), a4 = fabs32(s4);
        const float inv = one / (a6 + a4);
        const float wB = fma32(fneg(a4), inv, one), wC = fma32(fneg(a6), inv, one);
        const float t = a6 * inv;
        wr<float>(EA + 4 * k, fma32(fb3, wC, wB * fc3));
        const V4 v = vadd(vmul(VC, wB), vmul(VB, wC));
        std::memcpy(reinterpret_cast<void *>(VS + 16 * k), v.f, 16);
        const float cY = rd<float>(C + 4), bY = rd<float>(B + 4);
        wr<float>(ZS + 4 * k, fma32(t, cY - bY, bY));
        if (c_ls(pab, 0.0f)) goto both;
        k = 1;
    }
    // 0x6a1458: the C-A edge
    if (c_ls(fabs32(pbc), hi)) {   // 0x6a15a8: x within 0.001 of C (or B)
        const float d0 = fabs32(s3), d1 = fabs32(s2);
        const float sum = d1 + d0;
        if (sum == 0.0f) {   // 0x6a16f0: C's colour
            if (c3 <= 249) {
                if (static_cast<int32_t>(rng_250(c, fsp, fp, kRetRandV[1])) > static_cast<int32_t>(c3)) return 0;
            }
            wr<uint8_t>(G + 0xdc, c0);
            wr<uint8_t>(G + 0xdd, c1);
            wr<uint8_t>(G + 0xde, c2);
            return 1;
        }
        const float inv = one / sum;
        const float w1 = fma32(fneg(d1), inv, one), w4 = fma32(fneg(d0), inv, one);
        alpha = cvtzs(fma32(fc3, w4, w1 * fa3));
        path = 2;
        if (alpha < 250 && static_cast<int32_t>(rng_250(c, fsp, fp, kRetRand[path])) > alpha) return 0;
        res = vadd(vmul(VC, w4), vmul(VA, w1));
        goto colour;
    }
    {
        const float a4 = fabs32(s4), a1f = fabs32(s1);
        const float inv = one / (a1f + a4);
        const float wC = fma32(fneg(a1f), inv, one), wA = fma32(fneg(a4), inv, one);
        const float t = a4 * inv;
        wr<float>(EA + 4 * k, fma32(fc3, wA, wC * fa3));
        const V4 v = vadd(vmul(VA, wC), vmul(VC, wA));
        std::memcpy(reinterpret_cast<void *>(VS + 16 * k), v.f, 16);
        const float aY = rd<float>(A + 4), cY = rd<float>(C + 4);
        wr<float>(ZS + 4 * k, fma32(t, aY - cY, cY));
    }
both: {   // 0x6a14cc: between the two crossings, by z
    const float d0 = fabs32(rd<float>(ZS) - pz), d1 = fabs32(rd<float>(ZS + 4) - pz);
    const float inv = one / (d0 + d1);
    wa = fma32(fneg(d0), inv, one);
    wb = fma32(fneg(d1), inv, one);
    alpha = cvtzs(fma32(rd<float>(EA), wa, rd<float>(EA + 4) * wb));
    path = 0;
    if (alpha < 250 && static_cast<int32_t>(rng_250(c, fsp, fp, kRetRand[path])) > alpha) return 0;
    V4 v0, v1;
    std::memcpy(v0.f, reinterpret_cast<const void *>(VS), 16);
    std::memcpy(v1.f, reinterpret_cast<const void *>(VS + 16), 16);
    res = vadd(vmul(v0, wa), vmul(v1, wb));
}
colour:   // 0x6a1690
    wr<uint8_t>(G + 0xdc, static_cast<uint8_t>(cvtzs(res.f[0])));
    wr<uint8_t>(G + 0xdd, static_cast<uint8_t>(cvtzs(res.f[1])));
    wr<uint8_t>(G + 0xde, static_cast<uint8_t>(cvtzs(res.f[2])));
    return 1;
}

// ---- 2. the sample loop of main+0x6a3ba0 -------------------------------------------------------------------------------------------
struct Cell {
    uint64_t G, sp, fp;
    uint32_t side;
    float step, nstep, xb, zb, merge;   // v13, v12, [x29-80], v11, v10 of the game's loop
};
struct Counts {
    uint64_t samples = 0, tris = 0, hits = 0;
};

inline void call(::Ctx *c, nxrt::GuestFn f, uint64_t ret) {
    c->x[30] = g_main + ret;
    f(c);
}

// The terrain meshes of one sample: grid BVH, leaf triangles, instance BVH. Fills the height list [G+240] / count [G+248].
NGP_FMA void meshes(::Ctx *c, const Cell &e, Counts &k) {
    const uint64_t G = e.G;
    for (int64_t m = 0;;) {
        const uint64_t M = rd<uint64_t>(rd<uint64_t>(G + 96) + static_cast<uint64_t>(m) * 8);
        const float px = rd<float>(G + 208);
        wr<uint64_t>(G + 88, M);
        if (c_gt(rd<float>(M + 8), px) || c_mi(rd<float>(M), px)) goto next;
        {
            const float pz = rd<float>(G + 216);
            if (c_gt(rd<float>(M + 12), pz) || c_mi(rd<float>(M + 4), pz)) goto next;
            const uint64_t n0 = rd<uint64_t>(M + 56);
            if (n0) {
                const uint32_t mask = rd<uint32_t>(G + 112);
                if (mask & rd<uint16_t>(n0 + 8)) {
                    const uint64_t base = rd<uint64_t>(M + 80);
                    uint64_t node = n0;
                    for (;;) {
                        const uint64_t a = base + (static_cast<uint64_t>(rd<uint16_t>(node + 6)) << 3);
                        const uint64_t b = base + (static_cast<uint64_t>(rd<uint16_t>(node + 4)) << 3);
                        const int32_t ix = cvtzs((px - rd<float>(a)) * rd<float>(b));
                        if (ix < 0) break;
                        const uint32_t dx = rd<uint8_t>(node + 10);
                        if (static_cast<uint32_t>(ix) >= dx) break;
                        const int32_t iz = cvtzs((pz - rd<float>(a + 4)) * rd<float>(b + 4));
                        if (iz < 0) break;
                        const uint32_t dz = rd<uint8_t>(node + 11);
                        if (static_cast<uint32_t>(iz) >= dz) break;
                        const uint32_t idx = static_cast<uint32_t>(iz) + dz * static_cast<uint32_t>(ix) + rd<uint32_t>(node);
                        const uint32_t v = rd<uint32_t>(rd<uint64_t>(M + 72) + (static_cast<uint64_t>(idx) << 2));
                        if (!v) break;
                        if (v & 0x80000000u) {   // a leaf: its triangles
                            uint64_t cur = rd<uint64_t>(M + 64) + (static_cast<uint64_t>(v & 0x7fffffffu) << 2);
                            const int32_t cnt = rd<int32_t>(cur);
                            if (cnt < 1) break;
                            for (uint32_t j = 0;;) {
                                const uint64_t tris = rd<uint64_t>(rd<uint64_t>(G + 88) + 16);
                                cur += 4;
                                const uint64_t T = tris + static_cast<uint64_t>(rd<uint32_t>(cur)) * 0x24;
                                ++k.tris;
                                if (tri_test(c, G, T, e.sp) & 1) {
                                    const int32_t hc = rd<int32_t>(G + 248);
                                    if (!(hc > 9)) {
                                        bool add = true;
                                        uint64_t hl = 0;
                                        if (hc > 0) {   // merge with a height within `merge` (2.0): keep the higher
                                            const float hh = rd<float>(G + 212);
                                            hl = rd<uint64_t>(G + 240);
                                            const uint64_t n8 = static_cast<uint64_t>(static_cast<uint32_t>(hc)) << 3;
                                            for (uint64_t off = 0; off != n8; off += 8) {
                                                const float ev = rd<float>(hl + off);
                                                if (c_mi(fabs32(hh - ev), e.merge)) {
                                                    add = false;
                                                    if (!c_le(hh - ev, 0.0f)) {
                                                        wr<uint32_t>(hl + off + 4, rd<uint32_t>(G + 220));
                                                        wr<uint32_t>(rd<uint64_t>(G + 240) + off, rd<uint32_t>(G + 212));
                                                    }
                                                    break;
                                                }
                                            }
                                        } else {
                                            hl = rd<uint64_t>(G + 240);
                                        }
                                        if (add) {   // 0x6a4170
                                            wr<uint32_t>(hl + (static_cast<uint64_t>(static_cast<int64_t>(hc)) << 3) + 4, rd<uint32_t>(G + 220));
                                            const uint32_t hb = rd<uint32_t>(G + 212);
                                            const int64_t n = rd<int32_t>(G + 248);
                                            wr<uint32_t>(rd<uint64_t>(G + 240) + (static_cast<uint64_t>(n) << 3), hb);
                                            wr<uint32_t>(G + 248, rd<uint32_t>(G + 248) + 1);
                                        }
                                    }
                                }
                                if (++j == static_cast<uint32_t>(cnt)) break;
                            }
                            break;
                        }
                        node = n0 + static_cast<uint64_t>(v) * 12;
                        if (!(mask & rd<uint16_t>(node + 8))) break;
                    }
                }
            }
            // 0x6a423c: the mesh's instances (their own BVH and models), lifted
            const uint64_t Mi = rd<uint64_t>(G + 88);
            if (rd<uint64_t>(Mi + 88)) {
                c->x[0] = G;
                c->x[1] = rd<uint64_t>(Mi + 96);
                call(c, g_inst, kRetInst);
            }
        }
    next:
        ++m;
        if (m >= static_cast<int64_t>(rd<int32_t>(G + 104))) break;
    }
}

// One sample (0x6a3fe4..0x6a42d4). Returns true if it found ground (then *acc = the bins' failure bits).
NGP_FMA bool sample(::Ctx *c, const Cell &e, uint32_t i, uint32_t *acc, Counts &k) {
    const uint64_t G = e.G;
    const uint32_t row = sdiv32(i, e.side), col = i - row * e.side;
    ++k.samples;
    float x = fma32(static_cast<float>(col), e.step, e.xb);
    x = fma32(e.nstep, rng_float(c, e.sp, e.fp, kRetJit1), x);
    wr<float>(G + 208, x);
    float z = fma32(static_cast<float>(static_cast<int32_t>(row)), e.step, e.zb);
    z = fma32(e.nstep, rng_float(c, e.sp, e.fp, kRetJit2), z);
    const int32_t nm = rd<int32_t>(G + 104);
    wr<uint32_t>(G + 236, 0);
    wr<uint32_t>(G + 248, 0);
    wr<float>(G + 216, z);
    if (nm < 1) {   // 0x6a438c
        wr<uint8_t>(G + 223, static_cast<uint8_t>(rd<uint32_t>(G + 120)));
        return false;
    }
    meshes(c, e, k);
    // 0x6a4260: each height found goes to its bin
    const int32_t hc = rd<int32_t>(G + 248);
    wr<uint8_t>(G + 223, static_cast<uint8_t>(rd<uint32_t>(G + 120)));
    if (hc < 1) return false;
    uint32_t a = 0;
    for (int64_t n = 0, off = 0;; ++n, off += 8) {
        const uint32_t var = rd<uint8_t>(rd<uint64_t>(G + 72) + 2);
        uint32_t last;
        if (!var) {
            const uint64_t h = rd<uint64_t>(G + 240) + static_cast<uint64_t>(off);
            wr<uint8_t>(G + 220, static_cast<uint8_t>(rd<uint8_t>(h + 4) >> 1));
            wr<uint8_t>(G + 221, static_cast<uint8_t>(rd<uint8_t>(h + 5) >> 1));
            last = rd<uint8_t>(h + 6) >> 1u;
        } else {   // colour variation: each channel + 4 * (rand % (2 var)) - 4 var, clamped to 0..511, halved
            const uint32_t d = var << 1;
            uint32_t t[3];
            for (int ch = 0; ch < 3; ++ch) {
                const uint32_t cv = rd<uint8_t>(rd<uint64_t>(G + 240) + static_cast<uint64_t>(off) + 4 + ch);
                const uint32_t r = rng_u31(c, e.sp, e.fp, kRetVar[ch]);
                const uint32_t q = sdiv32(r, d);
                t[ch] = (cv - (var << 2)) + ((r - q * d) << 2);
            }
            for (uint32_t &v : t) {
                v = v & ~static_cast<uint32_t>(static_cast<int32_t>(v) >> 31);
                if (!(static_cast<int32_t>(v) < 511)) v = 0x1ff;
            }
            wr<uint8_t>(G + 220, static_cast<uint8_t>(t[0] >> 1));
            wr<uint8_t>(G + 221, static_cast<uint8_t>(t[1] >> 1));
            last = t[2] >> 1;
        }
        wr<uint8_t>(G + 222, static_cast<uint8_t>(last));
        wr<uint32_t>(G + 212, rd<uint32_t>(rd<uint64_t>(G + 240) + static_cast<uint64_t>(off)));
        ++k.hits;
        c->x[0] = G;
        call(c, g_bin, kRetBin);
        a |= static_cast<uint32_t>(c->x[0]);
        if (n + 1 >= static_cast<int64_t>(rd<int32_t>(G + 248))) break;
    }
    *acc = a;
    return true;
}

// The cell's remaining samples from a place between samples (x22 = the last one done). Leaves x22 / x23 so that the game's code at
// that place leaves the loop. False: nothing was left to do (nothing changed).
NGP_FMA bool run_loop(::Ctx *c, uint64_t addr, Counts &k) {
    const uint32_t n = rd<uint32_t>(c->x[29] - 88);
    uint32_t i = static_cast<uint32_t>(c->x[22]);
    // x23 = the bin failure bits of the last sample that found ground. The game tests its bit 0 only at 0x6a3fcc (after a ground
    // sample); at 0x6a4394 the incoming x23 is dead (the mesh walk of the next sample overwrites it, lift c_001a.cpp L_71006a3fe4 on),
    // so the loop starts from 0 there.
    uint32_t acc = addr == kAtHits ? static_cast<uint32_t>(c->x[23]) : 0;
    bool stop = acc & 1;
    if (i + 1 >= n || stop) return false;
    Cell e;
    e.G = c->x[19];
    e.sp = c->x[31];
    e.fp = c->x[29];
    e.side = rd<uint32_t>(c->x[29] - 76);
    e.xb = rd<float>(c->x[29] - 80);
    e.step = c->v[13].f[0];
    e.nstep = c->v[12].f[0];
    e.zb = c->v[11].f[0];
    e.merge = c->v[10].f[0];
    do {
        ++i;
        uint32_t a = 0;
        if (sample(c, e, i, &a, k)) {
            acc = a;
            stop = acc & 1;
        }
    } while (!(i + 1 >= n || stop));
    c->x[22] = n - 1;   // at either place the game's code now adds 1, finds n, and leaves the loop (x22 is dead after it)
    c->x[23] = acc;
    return true;
}

// ---- [xc1de] grass_place_ab (debug) ----------------------------------------------------------------------------------------------------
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
// Bytes that differ, per region; logs the first few.
uint64_t compare(const std::vector<Region> &rs, const std::vector<uint8_t> &ref, const char *what, uint64_t call, int &lines,
                 const char *names) {
    uint64_t bad = 0;
    size_t at = 0;
    for (size_t i = 0; i < rs.size(); ++i) {
        const Region &r = rs[i];
        const uint8_t *p = reinterpret_cast<const uint8_t *>(r.a);
        if (std::memcmp(p, ref.data() + at, r.n) != 0) {
            for (size_t j = 0; j < r.n; ++j) {
                if (p[j] == ref[at + j]) continue;
                if (lines < 40) {
                    ++lines;
                    const size_t w = j & ~static_cast<size_t>(3);
                    uint32_t lv, nv;
                    std::memcpy(&lv, ref.data() + at + w, 4);
                    std::memcpy(&nv, p + w, 4);
                    // the lifted 32-byte block around it (address & ~31), to tell the field
                    const uint64_t blk = (r.a + w) & ~static_cast<uint64_t>(31);
                    uint32_t b[8];
                    for (int q = 0; q < 8; ++q) {
                        const uint64_t ga = blk + 4 * q;
                        if (ga >= r.a && ga + 4 <= r.a + r.n) std::memcpy(&b[q], ref.data() + at + (ga - r.a), 4);
                        else b[q] = 0;
                    }
                    NXLOG_W(kTag, "grass place ab: %s %llu differs: region %zu (%s) offset 0x%zx (address 0x%llx): lifted %08x, native "
                            "%08x; lifted block 0x%llx: %08x %08x %08x %08x %08x %08x %08x %08x", what,
                            static_cast<unsigned long long>(call), i, names, j, static_cast<unsigned long long>(r.a + w), lv, nv,
                            static_cast<unsigned long long>(blk), b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7]);
                    j = w + 3;   // one line per word
                }
                ++bad;
            }
        }
        at += r.n;
    }
    return bad;
}

constexpr uint64_t kAbStack = 0x2000;   // guest stack bytes below the loop's sp that ab_loop restores

struct Ab {
    std::vector<Region> rs;
    std::vector<uint8_t> pre, ref, stack, stack_lifted, frame_pre, frame_ref;
    // since start
    uint64_t cells = 0, cells_bad = 0, cells_skipped = 0, bytes_bad = 0, tri_calls = 0, tri_bad = 0, samples = 0, tris = 0, hits = 0;
    // this second
    uint64_t w_cells = 0, w_samples = 0, w_tris = 0, w_tri_calls = 0;
    int64_t w_lifted_ns = 0, w_native_ns = 0, w_tri_lifted_ns = 0, w_tri_native_ns = 0, w_start = 0;
    int lines = 0;
};
thread_local Ab t_ab;

void ab_tick(Ab &a, int64_t now) {
    if (!a.w_start) a.w_start = now;
    if (now - a.w_start < 1000000000ll) return;
    NXLOG_I(kTag, "grass place ab: last second %llu cells (%llu samples, %llu triangle tests) lifted %.2f ms, native %.2f ms; %llu "
            "triangle tests from lifted callers lifted %.2f ms, native %.2f ms; since start %llu cells compared (%llu skipped), "
            "%llu samples, %llu triangle tests, %llu heights, %llu cells differ (%llu bytes); %llu triangle tests compared, %llu differ",
            static_cast<unsigned long long>(a.w_cells), static_cast<unsigned long long>(a.w_samples),
            static_cast<unsigned long long>(a.w_tris), static_cast<double>(a.w_lifted_ns) / 1e6, static_cast<double>(a.w_native_ns) / 1e6,
            static_cast<unsigned long long>(a.w_tri_calls), static_cast<double>(a.w_tri_lifted_ns) / 1e6,
            static_cast<double>(a.w_tri_native_ns) / 1e6, static_cast<unsigned long long>(a.cells),
            static_cast<unsigned long long>(a.cells_skipped), static_cast<unsigned long long>(a.samples),
            static_cast<unsigned long long>(a.tris), static_cast<unsigned long long>(a.hits), static_cast<unsigned long long>(a.cells_bad),
            static_cast<unsigned long long>(a.bytes_bad), static_cast<unsigned long long>(a.tri_calls),
            static_cast<unsigned long long>(a.tri_bad));
    a.w_start = now;
    a.w_cells = a.w_samples = a.w_tris = a.w_tri_calls = 0;
    a.w_lifted_ns = a.w_native_ns = a.w_tri_lifted_ns = a.w_tri_native_ns = 0;
}

// The cell's loop both ways. 1 = the lifted continuation ran to the function's end (cannot happen: the stop is at the loop's exit).
NGP_FMA int ab_loop(::Ctx *c, uint64_t addr) {
    Ab &a = t_ab;
    const uint64_t G = c->x[19];
    const uint64_t X = rd<uint64_t>(G + 360), pool = rd<uint64_t>(X + 0x130);
    // Every free node of the pool must lie in the pool block (no [memory] grass_extra_mb sets): the comparison restores only that.
    bool inside = true;
    uint64_t nodes = 0;
    for (uint64_t f = rd<uint64_t>(X + 288); f && inside; f = rd<uint64_t>(f + 40)) {
        inside = f >= pool && f < pool + kPoolBytes && ++nodes < 1000000;
    }
    const uint32_t n = rd<uint32_t>(c->x[29] - 88);
    const uint32_t i0 = static_cast<uint32_t>(c->x[22]);
    if (!inside || i0 + 1 >= n || (addr == kAtHits && (c->x[23] & 1))) {
        if (!inside) ++a.cells_skipped;
        if (!g_native) return 0;
        Counts k;
        run_loop(c, addr, k);
        return 0;
    }
    a.rs.clear();
    a.rs.push_back({G, 0x170});
    a.rs.push_back({rd<uint64_t>(G + 240), 80});
    for (int b = 0; b < 5; ++b) a.rs.push_back({rd<uint64_t>(G + 264 + 8 * b), 1536});
    a.rs.push_back({g_main + kRngTable, kRngBlock});
    a.rs.push_back({X + 0x100, 0x80});
    a.rs.push_back({pool, kPoolBytes});
    // The cell's node list (head [G+344][i], tail [G+352][i], i = [G+124]): 0x6a1030 appends each flushed bin node to it.
    const int64_t cell = rd<int32_t>(G + 124);
    a.rs.push_back({rd<uint64_t>(G + 344) + 8 * cell, 8});
    a.rs.push_back({rd<uint64_t>(G + 352) + 8 * cell, 8});
    static const char *kNames = "0 grid, 1 heights, 2-6 bins, 7 random state, 8 pool header, 9 pool, 10 list head, 11 list tail";
    gather(a.rs, a.pre);
    // The guest stack below the loop's frame (callee frames, the triangle test's edge-crossing slots, which a degenerate triangle
    // reads from an earlier call): restored for the host run so it starts from what the lifted run saw, not compared (the host code
    // skips frame records and register saves the lifted callees write there).
    const std::vector<Region> stack = {{c->x[31] - kAbStack, kAbStack}};
    gather(stack, a.stack);
    // The loop's own frame [sp, x29): the post-loop code reads it back.
    const std::vector<Region> frame = {{c->x[31], c->x[29] - c->x[31]}};
    gather(frame, a.frame_pre);
    const ::Ctx before = *c;
    t_stopped = false;
    ++t_in;
    const int64_t t0 = now_ns();
    (addr == kAtHits ? g_cont_hits : g_cont_nohit)(c);
    const int64_t t1 = now_ns();
    --t_in;
    if (!t_stopped) {   // the continuation returned from 0x6a3ba0 itself: its work is done, tell the caller so
        NXLOG_W(kTag, "grass place ab: the lifted loop did not stop at main+0x%llx: not compared", static_cast<unsigned long long>(kAtExit));
        return 1;
    }
    gather(a.rs, a.ref);
    gather(frame, a.frame_ref);
    gather(stack, a.stack_lifted);
    scatter(a.rs, a.pre);
    scatter(stack, a.stack);
    scatter(frame, a.frame_pre);
    *c = before;
    Counts k;
    const int64_t t2 = now_ns();
    run_loop(c, addr, k);
    const int64_t t3 = now_ns();
    ++a.cells;
    ++a.w_cells;
    a.samples += k.samples;
    a.tris += k.tris;
    a.hits += k.hits;
    a.w_samples += k.samples;
    a.w_tris += k.tris;
    a.w_lifted_ns += t1 - t0;
    a.w_native_ns += t3 - t2;
    uint64_t bad = compare(a.rs, a.ref, "cell", a.cells, a.lines, kNames);
    bad += compare(frame, a.frame_ref, "cell frame", a.cells, a.lines, "0 frame [sp, x29)");
    // x22 / x23 at the loop's exit are dead: every path from 0x6a43a4 sets x23 (L_71006a4558's `x23 = 0`, the epilogue reload) before
    // reading it, and x22 is reloaded from the frame at 0x6a43a4 itself (lift c_001a.cpp, L_71006a43a4 to the epilogue).
    if (!g_native) {   // the kill switch is off: the game continues with what its own code made (memory; x22/x23 from run_loop leave the loop)
        scatter(a.rs, a.ref);
        scatter(frame, a.frame_ref);
        scatter(stack, a.stack_lifted);
    }
    a.bytes_bad += bad;
    a.cells_bad += bad != 0;
    ab_tick(a, t3);
    return 0;
}

// One triangle test from lifted code both ways.
NGP_FMA int ab_tri(::Ctx *c) {
    Ab &a = t_ab;
    const uint64_t G = c->x[0], sp = c->x[31];
    std::vector<Region> rs;
    rs.reserve(3);
    rs.push_back({G + 0xd0, 0x20});
    rs.push_back({sp - 120, 56});   // the edge-crossing slots
    if (rd<int32_t>(g_main + kRngCount) > 1) rs.push_back({g_main + kRngCount, 16});
    else rs.push_back({g_main + kRngTable, kRngBlock});
    std::vector<uint8_t> pre, ref;
    gather(rs, pre);
    const ::Ctx before = *c;
    ++t_in;
    const int64_t t0 = now_ns();
    g_tri_orig(c);
    const int64_t t1 = now_ns();
    --t_in;
    const uint32_t w0 = static_cast<uint32_t>(c->x[0]);
    gather(rs, ref);
    const ::Ctx lifted = *c;
    scatter(rs, pre);
    *c = before;
    const int64_t t2 = now_ns();
    const uint32_t r = tri_test(c, c->x[0], c->x[1], c->x[31]);
    const int64_t t3 = now_ns();
    c->x[0] = r;
    if (!g_native) {   // the kill switch is off: the game gets the lifted result
        scatter(rs, ref);
        *c = lifted;
    }
    ++a.tri_calls;
    ++a.w_tri_calls;
    a.w_tri_lifted_ns += t1 - t0;
    a.w_tri_native_ns += t3 - t2;
    uint64_t bad = compare(rs, ref, "triangle test", a.tri_calls, a.lines, "0 outputs, 1 stack slots, 2 random state");
    if (r != w0) {
        ++bad;
        if (a.lines < 40) {
            ++a.lines;
            NXLOG_W(kTag, "grass place ab: triangle test %llu: lifted w0 %u, native %u", static_cast<unsigned long long>(a.tri_calls), w0, r);
        }
    }
    a.tri_bad += bad != 0;
    ab_tick(a, t3);
    return 1;
}

// ---- hooks -------------------------------------------------------------------------------------------------------------------------
NGP_FMA int tri_hook(::Ctx *c, uint64_t, void *) {
    if (t_in) return 0;
    if (!g_first_tri.exchange(1))
        NXLOG_I(kTag, "grass place: first triangle test of main+0x%llx through its entry hook: host code runs it%s",
                static_cast<unsigned long long>(kTri), g_ab ? " ([xc1de] grass_place_ab: also lifted, compared)" : "");
    if (g_ab) return ab_tri(c);
    c->x[0] = tri_test(c, c->x[0], c->x[1], c->x[31]);
    return 1;
}

NGP_FMA int loop_hook(::Ctx *c, uint64_t addr, void *) {
    if (t_in) return 0;
    if (!g_first_loop.exchange(1))
        NXLOG_I(kTag, "grass place: first cell sample loop of main+0x%llx through its mid-function hooks: host code runs it%s",
                static_cast<unsigned long long>(kWalk), g_ab ? " ([xc1de] grass_place_ab: also lifted, compared)" : "");
    if (g_ab && g_cont_hits && g_cont_nohit) return ab_loop(c, addr);
    if (!g_native) return 0;   // A/B without a lifted continuation, kill switch off: the game's own code
    Counts k;
    run_loop(c, addr, k);
    return 0;
}

int exit_hook(::Ctx *, uint64_t, void *) {
    if (t_in != 1) return 0;   // only the A/B reference stops here (ours, not one nested in it)
    t_stopped = true;
    return 1;
}

__attribute__((target("xsave"))) bool cpu_has_fma() {
    int r[4];
    __cpuid(r, 1);
    const bool osxsave = (r[2] >> 27) & 1, avx = (r[2] >> 28) & 1, fma = (r[2] >> 12) & 1;
    return osxsave && avx && fma && (_xgetbv(0) & 6) == 6;
}

uint64_t fnv(uint64_t a, uint64_t b) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (const uint8_t *p = reinterpret_cast<const uint8_t *>(a), *end = reinterpret_cast<const uint8_t *>(b); p != end; ++p)
        h = (h ^ *p) * 0x100000001b3ull;
    return h;
}

}  // namespace

void install(uint64_t main_base) {
    const bool on = nxrt::config_get_bool("xc1de", "native_grass_place", true);
    g_ab = nxrt::config_get_bool("xc1de", "grass_place_ab", false);
    g_native = on;
    if (!on && !g_ab) {
        NXLOG_I(kTag, "grass place: [xc1de] native_grass_place = 0: the game's own code");
        return;
    }
    struct Code {
        uint64_t a, b, h;
    };
    for (const Code &k : {Code{kTri, kTriEnd, kTriHash}, Code{kWalk, kWalkEnd, kWalkHash}, Code{kRng, kRngEnd, kRngHash}}) {
        if (!nxrt::mem::is_mapped(main_base + k.a, k.b - k.a)) {
            NXLOG_W(kTag, "grass place: main+0x%llx is not mapped: not armed", static_cast<unsigned long long>(k.a));
            return;
        }
        if (fnv(main_base + k.a, main_base + k.b) != k.h) {
            NXLOG_W(kTag, "grass place: main+0x%llx is not the expected code (another build?): not armed", static_cast<unsigned long long>(k.a));
            return;
        }
    }
    if (!nxrt::mem::is_mapped(main_base + kRngTable, kRngBlock)) {
        NXLOG_W(kTag, "grass place: the random state main+0x%llx is not mapped: not armed", static_cast<unsigned long long>(kRngTable));
        return;
    }
    if (!cpu_has_fma()) {
        NXLOG_I(kTag, "grass place: this processor has no FMA: the game's own code");
        return;
    }
    g_main = main_base;
    g_tri_orig = nxrt::fn_lookup(main_base + kTri);
    g_bin = nxrt::fn_lookup(main_base + kBin);
    g_inst = nxrt::fn_lookup(main_base + kInstWalk);
    g_refill = nxrt::fn_lookup(main_base + kRefill);
    if (!g_tri_orig || !g_bin || !g_inst || !g_refill) {
        NXLOG_W(kTag, "grass place: main+0x%llx or its callees are not lifted functions of this build: not armed",
                static_cast<unsigned long long>(kWalk));
        return;
    }
    // Lifted functions that start at the mid-function hook sites (the lifter makes one per site): present only in an exe lifted
    // with them, needed only by the A/B check.
    g_cont_hits = nxrt::fn_lookup(main_base + kAtHits);
    g_cont_nohit = nxrt::fn_lookup(main_base + kAtNoHit);
    nxrt::hook_add_entry(main_base + kTri, tri_hook);
    nxrt::hook_add_mid(main_base + kAtHits, loop_hook);
    nxrt::hook_add_mid(main_base + kAtNoHit, loop_hook);
    if (g_ab) nxrt::hook_add_mid(main_base + kAtExit, exit_hook);
    g_loop = true;
    NXLOG_I(kTag, "grass place: host code for the ground triangle test main+0x%llx and the cell sample loop of main+0x%llx (needs the "
            "sites entryhook 71006a11c0, midhook 71006a3fcc / 71006a4394 / 71006a43a4 in sites-main.txt: without them the game's own code "
            "runs, and no `first` line follows)%s",
            static_cast<unsigned long long>(kTri), static_cast<unsigned long long>(kWalk),
            g_ab ? (g_cont_hits && g_cont_nohit ? "; [xc1de] grass_place_ab = 1 (debug)"
                                                : "; [xc1de] grass_place_ab = 1 but this exe has no lifted continuation at the sites: "
                                                  "only the triangle tests are compared")
                 : "");
}

}  // namespace xc1de_grass_place
