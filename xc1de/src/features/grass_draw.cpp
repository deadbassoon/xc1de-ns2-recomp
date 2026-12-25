// SPDX-License-Identifier: GPL-3.0-or-later
// RE notes for this area (addresses, layouts, what is known and open): docs/re/grass.md
// Issue 0060: the dense grass group's per-frame draw, main+0x6aa520 (XC1 DE NS2 2.0.0), in host code.
//
// The function (2088 instructions, called once per frame and grass group from fn 0x6a00c0 on the frame builder) writes one 0x38-byte
// record per visible grass instance into the frame's instance stream: a 3x3 rotation (the instance's ground normal against a global
// axis, then a turn about that axis by an angle hashed from the instance's address) times a hashed scale, and the position. Lifted
// that is ~0.85 ms a frame for the ~5100 instances of a grass field at the console's ring and 2.3 ms at x1.5 (issues 0057, 0060):
// each float operation goes through the guest register file with the console's NaN rules, and sinf / cosf are the guest's own.
//
// Arguments: x0 = the grid, x1 = the group's list L, x2 = a camera object, x3 = the stream writer W, x4 = list 1 (nodes {s32 n;
// cells*; next at +0x10}), x5 = list 2 (the same, next at +0x18), s0 = a scale term. A cell is {u16 count at +0, f32 radius at +0x10,
// f32 alpha at +0x20, instances at +0x58}, an instance 0x20 bytes {pos xyz, u32 tag, normal xyz, f32 fade}.
// The function has four loops: list 1 and list 2, each for an unsplit stream region or (bit 2 of u16 [L+0x22]) one split into a
// 0x80-byte header and 16 buckets chosen by a hash of the instance's address. In Colony 9's grass every call is split and list 1
// holds no instance (8395 of 8395 calls), so this module replaces exactly that case, whole: the head (bucket layout, the counts in
// L, the writer), and list 2's loop with its fade state machine (an instance fades in while its distance to the camera is inside
// the cell's radius, out otherwise; a fully faded-in one of an opaque cell goes to the front of its bucket, a fading one to the
// back with its alpha in the tag). Any other call (unsplit, or instances in list 1) runs the lifted function.
//
// The result is bit for bit the lifted one for inputs without NaNs: the same operations in the same order, fused where the game's
// code is fused, and sin / cos from a 256-entry table filled by the guest's own sinf / cosf (the angle has only 256 values).
// `[xc1de] grass_draw_ab` (debug) proves it per call (run lifted, keep everything it wrote, restore, run this, compare) and times both.
//
// The function is reached by direct calls only: the hook needs `entryhook 71006aa520` in xc1de/sites/sites-main.txt and a re-lift.
#include "features/grass_draw.h"
#include "features/grass_draw_rules.h"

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
#include "nxrt/config_value.h"
#include "nxrt/dispatch.h"
#include "nxrt/hooks.h"
#include "nxrt/log.h"
#include "nxrt/memory.h"

#pragma clang fp contract(off)   // every multiply-add below is fused only where it says so (the comparison is bit for bit)

#define NGD_FMA __attribute__((target("fma")))

namespace xc1de_grass_draw {
namespace {

constexpr const char *kTag = "xc1de.grass";

constexpr uint64_t kFn = 0x6aa520, kFnEnd = 0x6ac5a4;   // pacibsp .. retab
constexpr uint64_t kFnHash = 0x2524972a7a2edb03ull;      // FNV-1a 64 of that code
constexpr uint64_t kSinf = 0x9d1360, kCosf = 0x9d1370;   // main's import stubs
constexpr uint64_t kAxisPtr = 0xbce538;                  // -> the global axis (4 floats), read per instance as the game does
constexpr uint32_t kSlot = 0x38, kInst = 0x20, kCellHdr = 0x58, kSplitHdr = 0x80, kBuckets = rules::kBuckets;
constexpr uint64_t kGlobalPtr = 0xc0fd10;                // what fn 0x675bb0 returns: [G+0x3b1c] u8 switch, [G+0x38f4] f32 fade rate

nxrt::GuestFn g_orig = nullptr, g_sinf = nullptr, g_cosf = nullptr;
uint64_t g_main = 0;
bool g_ab = false;
const nxrt::DebugFlag g_probe{"xc1de", "grass_probe"};   // issue 0056: the largest list of a probe interval
std::atomic<uint32_t> g_max_sum{0};
std::atomic<int> g_table{0};   // 0 none, 1 being filled, 2 ready
struct SinCos {
    float s, c;
};
SinCos g_sc[256];
thread_local bool t_in = false;   // inside our own call of the lifted function

template <class T> inline T ld(const uint8_t *p) {
    T v;
    std::memcpy(&v, p, sizeof v);
    return v;
}
template <class T> inline T rd(uint64_t a) { return ld<T>(reinterpret_cast<const uint8_t *>(a)); }
inline uint8_t *hp(uint64_t a) { return reinterpret_cast<uint8_t *>(a); }
inline float fbits(uint32_t b) {
    float f;
    std::memcpy(&f, &b, 4);
    return f;
}
NGD_FMA inline float fma32(float a, float b, float c) { return __builtin_fmaf(a, b, c); }
inline float sqrt32(float x) { return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(x))); }
inline uint32_t bucket_of(uint32_t p32) { return ((p32 >> 8) + (p32 >> 16) + (p32 >> 24)) & 0xf; }

struct Env {
    uint64_t self;         // x0
    const uint8_t *axis;   // the global axis
    float f0, k;           // s0, and (s0 + s0) * 0.03125
    const uint8_t *pts;    // the push-point grid, read once per call (the call writes nothing there)
    uint64_t npts;
};

// One record's twelve floats: main+0x6abd30..0x6ac2e0 (and its copy at 0x6abddc..0x6ac4dc). Same operations in the same order;
// `fma32` where the game's code has fmadd / fmla / fmls.
NGD_FMA inline void emit(const uint8_t *p, uint8_t *o, const Env &e) {
    const uint32_t p32 = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p));
    const uint32_t ang = (p32 + (p32 >> 1) + (p32 >> 2)) & 0xff;
    const float px = ld<float>(p), py = ld<float>(p + 4), pz = ld<float>(p + 8);
    const float nx = ld<float>(p + 0x10), ny = ld<float>(p + 0x14), nz = ld<float>(p + 0x18);

    // Pushed down near one of the grid's points (characters walking through): the first within 1 unit counts.
    float off = 0.0f;
    {
        const uint64_t n = e.npts;
        const uint8_t *q = e.pts;
        for (uint64_t i = 0; i < n; ++i, q += 16) {
            const float dx = ld<float>(q) - px, dy = ld<float>(q + 4) - py, dz = ld<float>(q + 8) - pz;
            const float xx = dx * dx, yy = dy * dy, zz = dz * dz;
            const float xy = xx + yy;
            const float d = xy + zz;
            if (d <= 1.0f) {
                if (d <= fbits(0x3e23d70b)) {   // 0.16
                    off = fbits(0xbf4ccccd);    // -0.8
                } else {
                    const float r = sqrt32(d);
                    const float a = r + fbits(0xbecccccd);   // -0.4
                    const float t = a / fbits(0xbf19999a);   // -0.6
                    const float u = t + 1.0f;
                    off = u * fbits(0xbf4ccccd);
                }
                break;
            }
        }
    }
    const float sc = fma32(static_cast<float>(bucket_of(p32)), e.k, 1.0f) - e.f0;
    const float y_out = py + off;

    // Q: the rotation that takes the axis onto the normal.
    const float r0 = ld<float>(e.axis), r1 = ld<float>(e.axis + 4), r2 = ld<float>(e.axis + 8);
    float qx = 0.0f, qy = 1.0f, qz = 0.0f, qw = 0.0f;
    const float m0 = nx * r0, m1 = ny * r1, m2 = nz * r2;
    const float m01 = m0 + m1;
    const float dot = m01 + m2;
    if (!(dot < fbits(0xbf7ff972))) {   // -0.9999
        const float a0 = r0 * r0, a1 = r1 * r1, a2 = r2 * r2;
        const float a01 = a0 + a1;
        const float len = sqrt32(a2 + a01);
        if (!(len <= fbits(0x358637bd))) {   // 1e-6; a NaN length takes this branch too (b.hi)
            const float d1 = dot + 1.0f;
            const float w = sqrt32(d1 + d1);
            const float cx = fma32(-ny, r2, nz * r1);
            const float cy = fma32(-nz, r0, nx * r2);
            const float cz = fma32(-nx, r1, ny * r0);
            const float inv = 1.0f / w;
            qx = cx * inv;
            qy = cy * inv;
            qz = cz * inv;
            qw = w * 0.5f;
        } else if (!(dot < 0.0f)) {
            qy = 0.0f;
            qw = 1.0f;
        }
    }
    // P = Q x Y, Y = (0, sin, 0, cos) of half the hashed angle. The zeros are multiplied as the game's code does (signs of zero).
    const float y0 = 0.0f, y1 = g_sc[ang].s, y2 = 0.0f, yw = g_sc[ang].c;
    float p0 = qx * yw, p1 = qy * yw, p2 = qz * yw, p3 = qw * yw;
    p0 = p0 + y0 * qw;
    p1 = p1 + y1 * qw;
    p2 = p2 + y2 * qw;
    p3 = p3 - y0 * qx;
    p0 = p0 + y1 * qz;
    p1 = p1 + y2 * qx;
    p2 = p2 + y0 * qy;
    p3 = p3 - y1 * qy;
    p0 = fma32(-qy, y2, p0);
    p1 = fma32(-qz, y0, p1);
    p2 = fma32(-qx, y1, p2);
    p3 = fma32(-qz, y2, p3);

    const float x2 = p0 + p0, y2d = p1 + p1, z2 = p2 + p2;
    const float xx = p0 * x2, xw = x2 * p3, xy = y2d * p0, xz = z2 * p0, yy = y2d * p1, yz = z2 * p1, zz = z2 * p2, yw2 = y2d * p3,
                zw = z2 * p3;
    float r[12];
    r[0] = sc * (1.0f - (yy + zz));
    r[1] = sc * (xy + zw);
    r[2] = sc * (xz - yw2);
    r[3] = px;
    r[4] = sc * (xy - zw);
    r[5] = sc * (1.0f - (xx + zz));
    r[6] = sc * (yz + xw);
    r[7] = y_out;
    r[8] = sc * (xz + yw2);
    r[9] = sc * (yz - xw);
    r[10] = sc * (1.0f - (xx + yy));
    r[11] = pz;
    std::memcpy(o, r, 0x30);   // the tag at +0x30 is the caller's; bytes 0x34..0x37 of a record are never written
}

// ---- the same record, eight instances at a time (AVX2): identical operations per lane in the same order; branches become masks ----
#define NGD_AVX2 __attribute__((target("avx2,fma")))
struct Job {
    const uint8_t *p;
    uint8_t *o;
};
bool g_avx2 = false;

NGD_AVX2 inline __m256 mask_f(__m256 a, __m256 b, __m256 m) { return _mm256_blendv_ps(a, b, m); }   // m ? b : a

NGD_AVX2 void emit8(const Job *j, const Env &e) {
    __m256 r[8];
    alignas(32) uint32_t lo[8];
    for (int i = 0; i < 8; ++i) {
        r[i] = _mm256_loadu_ps(reinterpret_cast<const float *>(j[i].p));
        lo[i] = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(j[i].p));
    }
    __m256 t0 = _mm256_unpacklo_ps(r[0], r[1]), t1 = _mm256_unpackhi_ps(r[0], r[1]), t2 = _mm256_unpacklo_ps(r[2], r[3]),
           t3 = _mm256_unpackhi_ps(r[2], r[3]), t4 = _mm256_unpacklo_ps(r[4], r[5]), t5 = _mm256_unpackhi_ps(r[4], r[5]),
           t6 = _mm256_unpacklo_ps(r[6], r[7]), t7 = _mm256_unpackhi_ps(r[6], r[7]);
    __m256 s0 = _mm256_shuffle_ps(t0, t2, 0x44), s1 = _mm256_shuffle_ps(t0, t2, 0xEE), s2 = _mm256_shuffle_ps(t1, t3, 0x44),
           s4 = _mm256_shuffle_ps(t4, t6, 0x44), s5 = _mm256_shuffle_ps(t4, t6, 0xEE), s6 = _mm256_shuffle_ps(t5, t7, 0x44);
    const __m256 px = _mm256_permute2f128_ps(s0, s4, 0x20), py = _mm256_permute2f128_ps(s1, s5, 0x20),
                 pz = _mm256_permute2f128_ps(s2, s6, 0x20), nx = _mm256_permute2f128_ps(s0, s4, 0x31),
                 ny = _mm256_permute2f128_ps(s1, s5, 0x31), nz = _mm256_permute2f128_ps(s2, s6, 0x31);

    const __m256i p32 = _mm256_load_si256(reinterpret_cast<const __m256i *>(lo));
    const __m256i angi = _mm256_and_si256(
        _mm256_add_epi32(_mm256_add_epi32(p32, _mm256_srli_epi32(p32, 1)), _mm256_srli_epi32(p32, 2)), _mm256_set1_epi32(0xff));
    const __m256i bki = _mm256_and_si256(
        _mm256_add_epi32(_mm256_add_epi32(_mm256_srli_epi32(p32, 8), _mm256_srli_epi32(p32, 16)), _mm256_srli_epi32(p32, 24)),
        _mm256_set1_epi32(0xf));

    // push-down: the first grid point within 1 unit of the instance
    const __m256 one = _mm256_set1_ps(1.0f), c016 = _mm256_set1_ps(fbits(0x3e23d70b)), cm08 = _mm256_set1_ps(fbits(0xbf4ccccd)),
                 cm04 = _mm256_set1_ps(fbits(0xbecccccd)), cm06 = _mm256_set1_ps(fbits(0xbf19999a));
    __m256 off = _mm256_setzero_ps(), found = _mm256_setzero_ps();
    const uint8_t *q = e.pts;
    for (uint64_t i = 0; i < e.npts; ++i, q += 16) {
        const __m256 dx = _mm256_sub_ps(_mm256_set1_ps(ld<float>(q)), px), dy = _mm256_sub_ps(_mm256_set1_ps(ld<float>(q + 4)), py),
                     dz = _mm256_sub_ps(_mm256_set1_ps(ld<float>(q + 8)), pz);
        const __m256 xy = _mm256_add_ps(_mm256_mul_ps(dx, dx), _mm256_mul_ps(dy, dy));
        const __m256 d = _mm256_add_ps(xy, _mm256_mul_ps(dz, dz));
        const __m256 hit = _mm256_andnot_ps(found, _mm256_cmp_ps(d, one, _CMP_LE_OQ));
        if (_mm256_testz_ps(hit, hit)) continue;
        const __m256 small = _mm256_cmp_ps(d, c016, _CMP_LE_OQ);
        const __m256 rr = _mm256_sqrt_ps(d);
        const __m256 a = _mm256_add_ps(rr, cm04);
        const __m256 t = _mm256_div_ps(a, cm06);
        const __m256 u = _mm256_add_ps(t, one);
        const __m256 v = _mm256_mul_ps(u, cm08);
        off = mask_f(off, mask_f(v, cm08, small), hit);
        found = _mm256_or_ps(found, hit);
        if (_mm256_movemask_ps(found) == 0xff) break;
    }
    const __m256 sc = _mm256_sub_ps(_mm256_fmadd_ps(_mm256_cvtepi32_ps(bki), _mm256_set1_ps(e.k), one), _mm256_set1_ps(e.f0));
    const __m256 y_out = _mm256_add_ps(py, off);

    const __m256 r0 = _mm256_set1_ps(ld<float>(e.axis)), r1 = _mm256_set1_ps(ld<float>(e.axis + 4)),
                 r2 = _mm256_set1_ps(ld<float>(e.axis + 8));
    const __m256 zero = _mm256_setzero_ps();
    const __m256 m0 = _mm256_mul_ps(nx, r0), m1 = _mm256_mul_ps(ny, r1), m2 = _mm256_mul_ps(nz, r2);
    const __m256 dot = _mm256_add_ps(_mm256_add_ps(m0, m1), m2);
    const __m256 nlow = _mm256_cmp_ps(dot, _mm256_set1_ps(fbits(0xbf7ff972)), _CMP_LT_OQ);   // dot < -0.9999: (0,1,0,0)
    // computed quaternion (the common case): only valid where len > 1e-6 (a per-call constant)
    const float a0 = ld<float>(e.axis), a1 = ld<float>(e.axis + 4), a2 = ld<float>(e.axis + 8);
    const float len = sqrt32(a2 * a2 + (a0 * a0 + a1 * a1));
    const bool lenok = !(len <= fbits(0x358637bd));
    __m256 qx = zero, qy = one, qz = zero, qw = zero;
    if (lenok) {
        const __m256 d1 = _mm256_add_ps(dot, one);
        const __m256 w = _mm256_sqrt_ps(_mm256_add_ps(d1, d1));
        const __m256 neg = _mm256_set1_ps(-0.0f);
        const __m256 cx = _mm256_fmadd_ps(_mm256_xor_ps(ny, neg), r2, _mm256_mul_ps(nz, r1));
        const __m256 cy = _mm256_fmadd_ps(_mm256_xor_ps(nz, neg), r0, _mm256_mul_ps(nx, r2));
        const __m256 cz = _mm256_fmadd_ps(_mm256_xor_ps(nx, neg), r1, _mm256_mul_ps(ny, r0));
        const __m256 inv = _mm256_div_ps(one, w);
        qx = mask_f(_mm256_mul_ps(cx, inv), zero, nlow);
        qy = mask_f(_mm256_mul_ps(cy, inv), one, nlow);
        qz = mask_f(_mm256_mul_ps(cz, inv), zero, nlow);
        qw = mask_f(_mm256_mul_ps(w, _mm256_set1_ps(0.5f)), zero, nlow);
    } else {
        // !(dot < 0) -> (0,0,0,1) unless dot < -0.9999 -> (0,1,0,0); else (0,1,0,0)
        const __m256 nonneg = _mm256_andnot_ps(_mm256_cmp_ps(dot, zero, _CMP_LT_OQ), _mm256_castsi256_ps(_mm256_set1_epi32(-1)));
        const __m256 sel = _mm256_andnot_ps(nlow, nonneg);
        qy = mask_f(one, zero, sel);
        qw = mask_f(zero, one, sel);
    }
    // P = Q x Y
    const __m256 y1 = _mm256_i32gather_ps(&g_sc[0].s, _mm256_slli_epi32(angi, 1), 4);
    const __m256 yw = _mm256_i32gather_ps(&g_sc[0].c, _mm256_slli_epi32(angi, 1), 4);
    const __m256 y0 = zero, y2 = zero, neg1 = _mm256_set1_ps(-0.0f);
    __m256 p0 = _mm256_mul_ps(qx, yw), p1 = _mm256_mul_ps(qy, yw), p2 = _mm256_mul_ps(qz, yw), p3 = _mm256_mul_ps(qw, yw);
    p0 = _mm256_add_ps(p0, _mm256_mul_ps(y0, qw));
    p1 = _mm256_add_ps(p1, _mm256_mul_ps(y1, qw));
    p2 = _mm256_add_ps(p2, _mm256_mul_ps(y2, qw));
    p3 = _mm256_sub_ps(p3, _mm256_mul_ps(y0, qx));
    p0 = _mm256_add_ps(p0, _mm256_mul_ps(y1, qz));
    p1 = _mm256_add_ps(p1, _mm256_mul_ps(y2, qx));
    p2 = _mm256_add_ps(p2, _mm256_mul_ps(y0, qy));
    p3 = _mm256_sub_ps(p3, _mm256_mul_ps(y1, qy));
    p0 = _mm256_fmadd_ps(_mm256_xor_ps(qy, neg1), y2, p0);
    p1 = _mm256_fmadd_ps(_mm256_xor_ps(qz, neg1), y0, p1);
    p2 = _mm256_fmadd_ps(_mm256_xor_ps(qx, neg1), y1, p2);
    p3 = _mm256_fmadd_ps(_mm256_xor_ps(qz, neg1), y2, p3);

    const __m256 x2 = _mm256_add_ps(p0, p0), y2d = _mm256_add_ps(p1, p1), z2 = _mm256_add_ps(p2, p2);
    const __m256 xx = _mm256_mul_ps(p0, x2), xw = _mm256_mul_ps(x2, p3), xy = _mm256_mul_ps(y2d, p0), xz = _mm256_mul_ps(z2, p0),
                 yy = _mm256_mul_ps(y2d, p1), yz = _mm256_mul_ps(z2, p1), zz = _mm256_mul_ps(z2, p2), yw2 = _mm256_mul_ps(y2d, p3),
                 zw = _mm256_mul_ps(z2, p3);
    alignas(32) float R[12][8];
    _mm256_store_ps(R[0], _mm256_mul_ps(sc, _mm256_sub_ps(one, _mm256_add_ps(yy, zz))));
    _mm256_store_ps(R[1], _mm256_mul_ps(sc, _mm256_add_ps(xy, zw)));
    _mm256_store_ps(R[2], _mm256_mul_ps(sc, _mm256_sub_ps(xz, yw2)));
    _mm256_store_ps(R[3], px);
    _mm256_store_ps(R[4], _mm256_mul_ps(sc, _mm256_sub_ps(xy, zw)));
    _mm256_store_ps(R[5], _mm256_mul_ps(sc, _mm256_sub_ps(one, _mm256_add_ps(xx, zz))));
    _mm256_store_ps(R[6], _mm256_mul_ps(sc, _mm256_add_ps(yz, xw)));
    _mm256_store_ps(R[7], y_out);
    _mm256_store_ps(R[8], _mm256_mul_ps(sc, _mm256_add_ps(xz, yw2)));
    _mm256_store_ps(R[9], _mm256_mul_ps(sc, _mm256_sub_ps(yz, xw)));
    _mm256_store_ps(R[10], _mm256_mul_ps(sc, _mm256_sub_ps(one, _mm256_add_ps(xx, yy))));
    _mm256_store_ps(R[11], pz);
    for (int l = 0; l < 8; ++l) {
        float v[12];
        for (int k = 0; k < 12; ++k) v[k] = R[k][l];
        std::memcpy(j[l].o, v, 0x30);
    }
}

NGD_FMA void emit_all(const std::vector<Job> &jobs, const Env &e) {
    size_t i = 0;
    if (g_avx2)
        for (; i + 8 <= jobs.size(); i += 8) emit8(&jobs[i], e);
    for (; i < jobs.size(); ++i) emit(jobs[i].p, jobs[i].o, e);
}

uint32_t count_list(uint64_t list, uint64_t next) {
    uint32_t total = 0;
    for (uint64_t node = list; node; node = rd<uint64_t>(node + next)) {
        const int32_t n = rd<int32_t>(node);
        if (n < 1) continue;
        const uint64_t cells = rd<uint64_t>(node + 8);
        for (int32_t i = 0; i < n; ++i) total += rd<uint16_t>(rd<uint64_t>(cells + static_cast<uint64_t>(i) * 8));
    }
    return total;
}

// The call's stream region before it runs: [base, base + bytes) (what the head computes at 0x6aa564..0x6aa74c).
struct Region {
    uint8_t *base = nullptr;
    uint32_t pos = 0, bytes = 0;
};
Region region_of(uint64_t L, uint64_t W) {
    Region r;
    r.pos = rd<uint32_t>(W + 8);
    if (r.pos & 31) r.pos += (0u - r.pos) & 31;
    r.base = hp(rd<uint64_t>(W + 0x18) + static_cast<uint32_t>(rd<uint32_t>(W + 0x10) + r.pos));
    const uint64_t A = rd<uint64_t>(L), B = rd<uint64_t>(L + 0x10);
    uint32_t total = 0;
    for (uint32_t i = 0; i < kBuckets; ++i) total += rd<uint16_t>(A + i * 2) + rd<uint16_t>(B + i * 2);
    r.bytes = kSplitHdr + total * kSlot;
    return r;
}

struct Counts {
    uint32_t seen = 0, front = 0, back = 0;   // list-2 instances, and the records written to the buckets' fronts and backs
};

template <class T> inline void wr(uint64_t a, T v) { std::memcpy(hp(a), &v, sizeof v); }

void call_lifted(::Ctx *c) {
    t_in = true;
    g_orig(c);
    t_in = false;
}

// The whole call for a split region with no instance in list 1. False: another case, or one whose records do not fit the buckets;
// nothing was written, the lifted function runs.
NGD_FMA bool run_native(::Ctx *c, Counts *out) {
    const uint64_t self = c->x[0], L = c->x[1], cam = c->x[2], W = c->x[3], l1 = c->x[4], l2 = c->x[5];
    if (!rd<uint16_t>(L + 0x20) || !(rd<uint16_t>(L + 0x22) & 4) || count_list(l1, 0x10)) return false;
    const float f0 = c->v[0].f[0];
    const uint64_t G = rd<uint64_t>(g_main + kGlobalPtr), axis = rd<uint64_t>(g_main + kAxisPtr);
    // fn 0x675bb0 is a plain getter (adrp; add; ldr x0, [x8]; ret) and the game dereferences both unchecked; here a null or
    // unmapped one means "not the state this was written for": lifted.
    if (!G || !axis || !nxrt::mem::is_mapped(G + 0x38f4, 0x3b1d - 0x38f4) || !nxrt::mem::is_mapped(axis, 16)) return false;
    const uint64_t A = rd<uint64_t>(L), F = rd<uint64_t>(L + 8), B = rd<uint64_t>(L + 0x10), K = rd<uint64_t>(L + 0x18);
    const float g = rd<float>(rd<uint64_t>(self + 0x38) + static_cast<uint64_t>(rd<uint16_t>(L + 0x24)) * 0x18 + 8);
    const float g25 = g * 2.5f;
    const float h = rd<uint8_t>(G + 0x3b1c) ? g25 : 0.0f;
    const float h2 = h * h;

    uint32_t total = 0;   // the records of the call (the 32-bit sum of the buckets' counts, not the list's u16 count)
    // Pass 1, nothing written: every list-2 instance's fade step and record (0x6abc38..0x6abdd8), counted per bucket. A call whose
    // records do not fit the buckets the caller counted (rules::fits) is left to the lifted function.
    static thread_local std::vector<rules::Step> steps;
    steps.clear();
    {
        rules::Plan plan;
        for (uint64_t node = l2; node; node = rd<uint64_t>(node + 0x18)) {
            const int32_t n = rd<int32_t>(node);
            if (n < 1) continue;
            const uint64_t cells = rd<uint64_t>(node + 8);
            for (int32_t i = 0; i < n; ++i) {
                const uint64_t cell = rd<uint64_t>(cells + static_cast<uint64_t>(i) * 8);
                const uint32_t m = rd<uint16_t>(cell);
                if (!m) continue;
                const float cr = rd<float>(cell + 0x10);
                const float r2 = cr * cr;
                const float alpha = rd<float>(cell + 0x20);
                const uint8_t *p = hp(cell + kCellHdr);
                for (uint32_t j = 0; j < m; ++j, p += kInst) {
                    const float dx = ld<float>(p) - rd<float>(self + 0x50), dy = ld<float>(p + 4) - rd<float>(self + 0x54),
                                dz = ld<float>(p + 8) - rd<float>(self + 0x58);
                    const float xx = dx * dx, yy = dy * dy, zz = dz * dz;
                    const float xy = xx + yy;
                    const float d2 = xy + zz;
                    const float step = rd<float>(G + 0x38f4) * fbits(0x3dcccccd);   // 0.1
                    const bool snap = rd<uint32_t>(cam + 0xae8) != 0;                // no fading this frame: 0 or 1 at once
                    const rules::Step st = rules::classify(ld<float>(p + 0x1c), step, snap, h2 < d2 && d2 < r2, alpha);
                    const uint32_t b = bucket_of(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p)));
                    if (st.rec == rules::Rec::Front) ++plan.front[b];
                    else if (st.rec == rules::Rec::Back) ++plan.back[b];
                    steps.push_back(st);
                }
            }
        }
        uint16_t a[kBuckets], b[kBuckets];
        std::memcpy(a, hp(A), sizeof a);
        std::memcpy(b, hp(B), sizeof b);
        if (!rules::fits(a, b, plan)) return false;
        for (uint32_t i = 0; i < kBuckets; ++i) total += a[i] + b[i];
    }

    // Head (0x6aa564..0x6aa7ac): the writer aligned to 32, the buckets laid out behind a 0x80-byte header, L's arrays compacted
    // to the buckets in use (A = front counts, [L+8] = front offsets, B = back counts, [L+0x18] = back offsets).
    uint32_t pos = rd<uint32_t>(W + 8);
    if (pos & 31) {
        pos += (0u - pos) & 31;
        wr<uint32_t>(W + 8, pos);
    }
    uint8_t *const base = hp(rd<uint64_t>(W + 0x18) + static_cast<uint32_t>(rd<uint32_t>(W + 0x10) + pos));
    uint8_t *front[kBuckets], *back[kBuckets];
    uint16_t used[kBuckets], slot[kBuckets];
    wr<uint16_t>(L + 0x26, 0);
    wr<uint32_t>(L + 0x28, pos);
    wr<uint32_t>(L + 0x2c, 0x40080);
    {
        uint32_t at = 0, tag = 0;
        uint8_t *hdr = base;
        for (uint32_t i = 0; i < kBuckets; ++i, tag += 2) {
            used[i] = 0;
            slot[i] = 0;
            front[i] = back[i] = nullptr;
            if (!rd<uint16_t>(A + i * 2) && !rd<uint16_t>(B + i * 2)) continue;
            front[i] = base + kSplitHdr + at;
            uint32_t n = rd<uint16_t>(L + 0x26);
            wr<uint32_t>(F + n * 4, at + pos + kSplitHdr);
            wr<uint16_t>(A + n * 2, rd<uint16_t>(A + i * 2));
            at += (static_cast<uint32_t>(rd<uint16_t>(A + i * 2)) + rd<uint16_t>(B + i * 2)) * kSlot;
            back[i] = base + kSplitHdr + at;
            n = rd<uint16_t>(L + 0x26);
            wr<uint32_t>(K + n * 4, at + pos + kSplitHdr);
            wr<uint16_t>(B + n * 2, 0);
            slot[i] = static_cast<uint16_t>(n);
            wr<uint16_t>(L + 0x26, static_cast<uint16_t>(n + 1));
            std::memcpy(hdr, &tag, 4);
            hdr += 4;
        }
    }
    // The game moves the stream on by its u16 count of the list; past 65535 that wraps and the next lists overwrite this one (issue 0056).
    wr<uint32_t>(W + 8, rd<uint32_t>(W + 8) + kSplitHdr + (total > 0xffffu ? total : rd<uint16_t>(L + 0x20)) * kSlot);
    if (!l2) return true;
    Env e;
    e.self = self;
    e.axis = hp(axis);
    e.f0 = f0;
    e.k = (f0 + f0) * 0.03125f;
    {
        const uint64_t gp = rd<uint64_t>(self + 0x30);
        const uint64_t b = gp + static_cast<uint64_t>(static_cast<int64_t>(rd<int32_t>(gp + 0x7270)) * 0x70);
        e.npts = rd<uint64_t>(b + 0x71f0);
        e.pts = hp(b + 0x7190);
    }
    static thread_local std::vector<Job> jobs;
    jobs.clear();

    // Pass 2 (0x6abb58..0x6ac4f8): the fades stored, the records written.
    bool faded = false;
    const rules::Step *st = steps.data();
    for (uint64_t node = l2; node; node = rd<uint64_t>(node + 0x18)) {
        const int32_t n = rd<int32_t>(node);
        if (n < 1) continue;
        const uint64_t cells = rd<uint64_t>(node + 8);
        for (int32_t i = 0; i < n; ++i) {
            const uint64_t cell = rd<uint64_t>(cells + static_cast<uint64_t>(i) * 8);
            const uint32_t m = rd<uint16_t>(cell);
            if (!m) continue;
            const float alpha = rd<float>(cell + 0x20);
            uint8_t *p = hp(cell + kCellHdr);
            out->seen += m;
            for (uint32_t j = 0; j < m; ++j, p += kInst, ++st) {
                std::memcpy(p + 0x1c, &st->fade, 4);
                if (st->rec == rules::Rec::None) continue;
                const uint32_t b = bucket_of(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p)));
                const uint32_t tag = ld<uint32_t>(p + 0xc);
                if (st->rec == rules::Rec::Front) {   // steady: the next record at the bucket's front
                    uint8_t *o = front[b] + static_cast<size_t>(used[b]) * kSlot;
                    ++used[b];
                    jobs.push_back({p, o});
                    std::memcpy(o + 0x30, &tag, 4);
                    wr<uint16_t>(A + slot[b] * 2, static_cast<uint16_t>(rd<uint16_t>(A + slot[b] * 2) + 1));
                    ++out->front;
                } else {                              // fading: the next record down from the bucket's back, alpha in the tag
                    uint8_t *o = back[b] - kSlot;
                    back[b] = o;
                    jobs.push_back({p, o});
                    const float a255 = st->fade * 255.0f;
                    const float af = a255 * alpha;
                    // fcvtzs: toward zero, saturating, NaN = 0
                    const int32_t ai = af != af ? 0 : af >= 2147483648.0f ? INT32_MAX : af <= -2147483648.0f ? INT32_MIN : static_cast<int32_t>(af);
                    const uint32_t t = (tag & 0x00ffffffu) | (static_cast<uint32_t>(ai) << 24);
                    std::memcpy(o + 0x30, &t, 4);
                    wr<uint32_t>(K + slot[b] * 4, rd<uint32_t>(K + slot[b] * 4) - kSlot);
                    wr<uint16_t>(B + slot[b] * 2, static_cast<uint16_t>(rd<uint16_t>(B + slot[b] * 2) + 1));
                    faded = true;
                    ++out->back;
                }
            }
        }
    }
    emit_all(jobs, e);
    if (faded) wr<uint16_t>(L + 0x22, static_cast<uint16_t>(rd<uint16_t>(L + 0x22) | 8));
    return true;
}

// ---- [xc1de] grass_draw_ab (debug): both versions on the same input, compared -----------------------------------------------------
struct Piece {
    uint8_t *p;
    size_t n;
};
struct Ab {
    std::vector<Piece> pieces;
    std::vector<uint8_t> pre, lifted;
    uint64_t calls = 0, other = 0, bad_calls = 0, bad_bytes = 0, seen = 0, front = 0, back = 0;   // since start
    uint64_t w_calls = 0, w_seen = 0, w_front = 0, w_back = 0;                                                                 // this second
    int64_t w_lifted_ns = 0, w_native_ns = 0, w_start = 0;
    int lines = 0;
};
thread_local Ab t_ab;

int64_t now_ns() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void gather(const std::vector<Piece> &pieces, std::vector<uint8_t> &to) {
    size_t n = 0;
    for (const Piece &x : pieces) n += x.n;
    to.resize(n);
    size_t at = 0;
    for (const Piece &x : pieces) {
        std::memcpy(to.data() + at, x.p, x.n);
        at += x.n;
    }
}

NGD_FMA int run_ab(::Ctx *c) {
    Ab &a = t_ab;
    const uint64_t L = c->x[1], W = c->x[3], l1 = c->x[4], l2 = c->x[5];
    if (!rd<uint16_t>(L + 0x20) || !(rd<uint16_t>(L + 0x22) & 4) || count_list(l1, 0x10)) {
        ++a.other;   // not the case this module replaces: lifted
        return 0;
    }
    const Region ly = region_of(L, W);
    // Everything the function writes: L and its four arrays, the writer, the call's stream region, the list-2 instances' fade.
    a.pieces.clear();
    a.pieces.push_back({hp(L), 0x30});
    a.pieces.push_back({hp(rd<uint64_t>(L)), 64});
    a.pieces.push_back({hp(rd<uint64_t>(L + 8)), 128});
    a.pieces.push_back({hp(rd<uint64_t>(L + 0x10)), 64});
    a.pieces.push_back({hp(rd<uint64_t>(L + 0x18)), 128});
    a.pieces.push_back({hp(W), 0x20});
    a.pieces.push_back({ly.base, ly.bytes});
    for (uint64_t node = l2; node; node = rd<uint64_t>(node + 0x18)) {
        const int32_t n = rd<int32_t>(node);
        const uint64_t cells = rd<uint64_t>(node + 8);
        for (int32_t i = 0; i < n; ++i) {
            const uint64_t cell = rd<uint64_t>(cells + static_cast<uint64_t>(i) * 8);
            a.pieces.push_back({hp(cell), kCellHdr + static_cast<size_t>(rd<uint16_t>(cell)) * kInst});
        }
    }
    gather(a.pieces, a.pre);
    const ::Ctx before = *c;

    const int64_t t0 = now_ns();
    call_lifted(c);
    const int64_t t1 = now_ns();
    gather(a.pieces, a.lifted);

    size_t at = 0;
    for (const Piece &x : a.pieces) {
        std::memcpy(x.p, a.pre.data() + at, x.n);
        at += x.n;
    }
    *c = before;
    Counts k;
    const int64_t t2 = now_ns();
    const bool ok = run_native(c, &k);
    const int64_t t3 = now_ns();
    ++a.calls;
    ++a.w_calls;
    a.w_lifted_ns += t1 - t0;
    if (!ok) {
        call_lifted(c);   // cannot happen (the same test as above); run_native wrote nothing
        ++a.other;
    } else {
        a.seen += k.seen;
        a.front += k.front;
        a.back += k.back;
        a.w_seen += k.seen;
        a.w_front += k.front;
        a.w_back += k.back;
        a.w_native_ns += t3 - t2;
        uint64_t bad = 0;
        at = 0;
        for (size_t i = 0; i < a.pieces.size(); ++i) {
            const Piece &x = a.pieces[i];
            if (std::memcmp(x.p, a.lifted.data() + at, x.n) != 0) {
                for (size_t j = 0; j < x.n; ++j) {
                    if (x.p[j] == a.lifted[at + j]) continue;
                    if (!bad && a.lines < 40) {
                        ++a.lines;
                        const size_t w = j & ~static_cast<size_t>(3);
                        NXLOG_W(kTag, "grass draw ab: call %llu differs: piece %zu (0 L, 1-4 its arrays, 5 writer, 6 stream, 7+ cells) "
                                "offset 0x%zx: lifted %08x, native %08x (%u instances, %u front, %u back)",
                                static_cast<unsigned long long>(a.calls), i, j, ld<uint32_t>(a.lifted.data() + at + w),
                                ld<uint32_t>(x.p + w), k.seen, k.front, k.back);
                    }
                    ++bad;
                }
            }
            at += x.n;
        }
        a.bad_bytes += bad;
        a.bad_calls += bad != 0;
    }
    if (!a.w_start) a.w_start = t0;
    if (t3 - a.w_start >= 1000000000ll) {
        NXLOG_I(kTag, "grass draw ab: %llu calls in the last second, %llu instances (%llu front, %llu back records), lifted %.2f ms, "
                "native %.2f ms; since start %llu calls compared (%llu other calls ran lifted only), %llu instances "
                "(%llu front, %llu back), %llu calls differ (%llu bytes)",
                static_cast<unsigned long long>(a.w_calls), static_cast<unsigned long long>(a.w_seen),
                static_cast<unsigned long long>(a.w_front), static_cast<unsigned long long>(a.w_back),
                static_cast<double>(a.w_lifted_ns) / 1e6, static_cast<double>(a.w_native_ns) / 1e6,
                static_cast<unsigned long long>(a.calls), static_cast<unsigned long long>(a.other),
                static_cast<unsigned long long>(a.seen), static_cast<unsigned long long>(a.front),
                static_cast<unsigned long long>(a.back), static_cast<unsigned long long>(a.bad_calls),
                static_cast<unsigned long long>(a.bad_bytes));
        a.w_start = t3;
        a.w_calls = a.w_seen = a.w_front = a.w_back = 0;
        a.w_lifted_ns = a.w_native_ns = 0;
    }
    return 1;
}

// sin / cos of the 256 half angles, by the guest's own functions (main's imports), on the calling guest thread's context.
bool fill_table(::Ctx *c) {
    int none = 0;
    if (!g_table.compare_exchange_strong(none, 1)) return false;   // another thread is filling it: this call runs lifted
    const ::Ctx before = *c;
    for (uint32_t i = 0; i < 256; ++i) {
        const float half = (static_cast<float>(i) * fbits(0x3cc90fdb)) * 0.5f;   // 2 pi / 256, then the function's own * 0.5
        std::memset(&c->v[0], 0, sizeof c->v[0]);
        c->v[0].f[0] = half;
        g_sinf(c);
        g_sc[i].s = c->v[0].f[0];
        std::memset(&c->v[0], 0, sizeof c->v[0]);
        c->v[0].f[0] = half;
        g_cosf(c);
        g_sc[i].c = c->v[0].f[0];
    }
    *c = before;
    g_table.store(2);
    NXLOG_I(kTag, "grass draw: first call of main+0x%llx through its entry hook: host code runs it%s",
            static_cast<unsigned long long>(kFn), g_ab ? " ([xc1de] grass_draw_ab: every call also runs lifted and is compared)" : "");
    return true;
}

NGD_FMA int hook(::Ctx *c, uint64_t, void *) {
    if (t_in) return 0;   // our own call of the function: run it
    if (g_probe) {   // issue 0056: the 32-bit sum of this list's bucket counts (the game's own count is a u16)
        const uint64_t L = c->x[1];
        const uint64_t A = rd<uint64_t>(L), B = rd<uint64_t>(L + 0x10);
        uint32_t sum = 0;
        for (uint32_t i = 0; i < kBuckets; ++i) sum += rd<uint16_t>(A + i * 2) + rd<uint16_t>(B + i * 2);
        uint32_t cur = g_max_sum.load(std::memory_order_relaxed);
        while (sum > cur && !g_max_sum.compare_exchange_weak(cur, sum, std::memory_order_relaxed)) {}
    }
    const bool ready = g_table.load(std::memory_order_acquire) == 2 || fill_table(c);
    if (ready && g_ab) return run_ab(c);
    Counts k;
    if (ready && run_native(c, &k)) return 1;
    if (!g_orig) return 0;
    // The lifted function runs, and the game's stream cursor moves on by the list's u16 count: past 65535 it is short by the wrap
    // (issue 0056). A split list is laid out by the bucket counts, so the cursor is corrected by their 32-bit sum.
    const uint64_t L = c->x[1], W = c->x[3];
    uint32_t sum = 0;
    const uint32_t cnt = rd<uint16_t>(L + 0x20);
    if (cnt && (rd<uint16_t>(L + 0x22) & 4)) {
        const uint64_t A = rd<uint64_t>(L), B = rd<uint64_t>(L + 0x10);
        for (uint32_t i = 0; i < kBuckets; ++i) sum += rd<uint16_t>(A + i * 2) + rd<uint16_t>(B + i * 2);
    }
    call_lifted(c);
    if (sum > 0xffffu && sum > cnt) wr<uint32_t>(W + 8, rd<uint32_t>(W + 8) + (sum - cnt) * kSlot);
    return 1;
}

__attribute__((target("xsave"))) bool cpu_has_fma() {
    int r[4];
    __cpuid(r, 1);
    const bool osxsave = (r[2] >> 27) & 1, avx = (r[2] >> 28) & 1, fma = (r[2] >> 12) & 1;
    return osxsave && avx && fma && (_xgetbv(0) & 6) == 6;
}

}  // namespace

bool active() { return g_table.load(std::memory_order_acquire) == 2 && !g_ab; }

uint32_t take_max_list_sum() { return g_max_sum.exchange(0, std::memory_order_relaxed); }

void install(uint64_t main_base) {
    const bool on = nxrt::config_get_bool("xc1de", "native_grass_draw", true);
    g_ab = nxrt::config_get_bool("xc1de", "grass_draw_ab", false);
    if (!on && !g_ab) {
        NXLOG_I(kTag, "grass draw: [xc1de] native_grass_draw = 0: the game's own code");
        return;
    }
    if (!nxrt::mem::is_mapped(main_base + kFn, kFnEnd - kFn) || !nxrt::mem::is_mapped(main_base + kAxisPtr, 8) ||
        !nxrt::mem::is_mapped(main_base + kGlobalPtr, 8)) {
        NXLOG_W(kTag, "grass draw: main+0x%llx is not mapped: not armed", static_cast<unsigned long long>(kFn));
        return;
    }
    uint64_t h = 0xcbf29ce484222325ull;
    for (const uint8_t *p = hp(main_base + kFn), *end = hp(main_base + kFnEnd); p != end; ++p) h = (h ^ *p) * 0x100000001b3ull;
    if (h != kFnHash) {
        NXLOG_W(kTag, "grass draw: main+0x%llx is not the expected code (another build?): not armed", static_cast<unsigned long long>(kFn));
        return;
    }
    if (!cpu_has_fma()) {
        NXLOG_I(kTag, "grass draw: this processor has no FMA: the game's own code");
        return;
    }
    g_orig = nxrt::fn_lookup(main_base + kFn);
    { int r[4]; __cpuid(r, 7); int r1[4]; __cpuid(r1, 1); g_avx2 = (r[1] & (1 << 5)) && (r1[2] & (1 << 12)) && (r1[2] & (1 << 27)) && ((_xgetbv(0) & 6) == 6); }
    g_sinf = nxrt::fn_lookup(main_base + kSinf);
    g_cosf = nxrt::fn_lookup(main_base + kCosf);
    if (!g_orig || !g_sinf || !g_cosf) {
        NXLOG_W(kTag, "grass draw: main+0x%llx or its sinf / cosf imports are not lifted functions of this build: not armed",
                static_cast<unsigned long long>(kFn));
        return;
    }
    g_main = main_base;
    nxrt::hook_add_entry(main_base + kFn, hook);
    NXLOG_I(kTag, "grass draw: host code for the dense grass draw main+0x%llx (needs the entry hook 71006aa520 in sites-main.txt: "
            "without it the game's own code runs, and no `first call` line follows)%s", static_cast<unsigned long long>(kFn),
            g_ab ? "; [xc1de] grass_draw_ab = 1 (debug)" : "");
}

}  // namespace xc1de_grass_draw
