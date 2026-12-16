// SPDX-License-Identifier: GPL-3.0-or-later
// RE notes for this area: docs/re/animation.md
// Issue 0075: the pose blend main+0x19e20 (anim::Pose::Blend) in host SSE/FMA code, bit for bit the lifted function's output for
// finite inputs. Header-only and free of the runtime so that xc1de/tests/pose_blend_equiv_test.cpp can compare it with the lifted
// function on random poses. The guest's sinf / acosf are passed in (`Trig`: float sinf(float), float acosf(float)).
//
// Per bone: T, S and k of the two poses are blended by fma(t, b, (1-t)*a), the three quaternions by a slerp (normalise with the Arm
// reciprocal-square-root estimate and two Newton steps, zero under a squared length of 1e-5, shortest arc, acosf, linear under theta
// 1e-6, else sinf weights), and each of the blended, B's and A's local transforms becomes M2 * (D * (M1 * M0)), D = diag(k,k,k,0),
// Mi = T * (R(q) * S), as full 4x4 products, the way the game's code computes them (the 0 * x terms stay: they decide signed zeros).
#pragma once

#include <immintrin.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include <nxrecomp/fpexact.h>

#pragma clang fp contract(off)   // every multiply-add is fused only where the game's is

#define NPB_FMA __attribute__((target("fma,avx")))

namespace xc1de_pose_blend {

constexpr size_t kLocal = 0xa0, kBone = 0xe0;

struct Mat {
    __m256 lo, hi;   // columns 0 | 1 and 2 | 3
};

#define NPB_LANE(v, i) _mm_shuffle_ps((v), (v), _MM_SHUFFLE(i, i, i, i))

NPB_FMA inline __m256 join(__m128 lo, __m128 hi) { return _mm256_insertf128_ps(_mm256_castps128_ps256(lo), hi, 1); }
NPB_FMA inline __m128 col(const Mat &m, int j) {
    const __m256 h = j < 2 ? m.lo : m.hi;
    return (j & 1) ? _mm256_extractf128_ps(h, 1) : _mm256_castps256_ps128(h);
}

// r = a * b as the game computes it: column j of the result = a0*b[0][j], then fused a1*b[1][j], a2*b[2][j], a3*b[3][j]
// (two columns at a time: the same operations in each 128-bit half).
NPB_FMA inline __m256 mul_pair(__m256 a0, __m256 a1, __m256 a2, __m256 a3, __m256 b) {
    __m256 r = _mm256_mul_ps(a0, _mm256_permute_ps(b, 0x00));
    r = _mm256_fmadd_ps(a1, _mm256_permute_ps(b, 0x55), r);
    r = _mm256_fmadd_ps(a2, _mm256_permute_ps(b, 0xaa), r);
    return _mm256_fmadd_ps(a3, _mm256_permute_ps(b, 0xff), r);
}
NPB_FMA inline Mat mul(const Mat &a, const Mat &b) {
    const __m256 a0 = _mm256_permute2f128_ps(a.lo, a.lo, 0x00), a1 = _mm256_permute2f128_ps(a.lo, a.lo, 0x11);
    const __m256 a2 = _mm256_permute2f128_ps(a.hi, a.hi, 0x00), a3 = _mm256_permute2f128_ps(a.hi, a.hi, 0x11);
    Mat r;
    r.lo = mul_pair(a0, a1, a2, a3, b.lo);
    r.hi = mul_pair(a0, a1, a2, a3, b.hi);
    return r;
}

inline float f0(__m128 v) { return _mm_cvtss_f32(v); }
inline float f1(__m128 v) { return _mm_cvtss_f32(NPB_LANE(v, 1)); }
inline float f2(__m128 v) { return _mm_cvtss_f32(NPB_LANE(v, 2)); }
inline float f3(__m128 v) { return _mm_cvtss_f32(NPB_LANE(v, 3)); }

// (x*x' + z*z') + (y*y' + w*w'), every product rounded (fmul, ext + faddp in the game's code)
inline float dot4(__m128 a, __m128 b) {
    const __m128 p = _mm_mul_ps(a, b);
    return (f0(p) + f2(p)) + (f1(p) + f3(p));
}

// FRSQRTE of a positive normal float by table: the Arm estimate depends only on the exponent's parity and the top mantissa bits
// (fpexact.h's rsqrte_f recomputes it with a loop); other inputs take rsqrte_f itself.
struct RsqrtTable {
    uint8_t est[512];
    RsqrtTable() {
        for (uint32_t i = 0x80; i < 0x200; ++i) est[i] = static_cast<uint8_t>(recip_sqrt_estimate(i) & 0xff);
    }
};
inline float rsqrte_fast(float x) {
    static const RsqrtTable tab;
    uint32_t b;
    std::memcpy(&b, &x, 4);
    const uint32_t exp = b >> 23, frac = b & 0x7fffff;
    if (exp == 0 || exp >= 255) return rsqrte_f(x);   // zero, subnormal, negative (sign bit in exp), inf, NaN
    const uint32_t scaled = (exp & 1) == 0 ? 0x100 | (frac >> 15) : 0x80 | (frac >> 16);
    const uint32_t rexp = (380 - exp) / 2;
    const uint32_t r = (rexp << 23) | (static_cast<uint32_t>(tab.est[scaled]) << 15);
    std::memcpy(&x, &r, 4);
    return x;
}

// normalise: zero under a squared length of 1e-5 (0x3727c5ac), else q * r, r from the Arm estimate and two FRSQRTS steps
inline __m128 normalise(__m128 q) {
    const float s = dot4(q, q);
    if (s < 1.00000001e-5f) return _mm_setzero_ps();   // bit pattern 0x3727c5ac
    const float e = rsqrte_fast(s);
    const float r1 = e * fp_rsqrts32(e, s * e);
    const float r = r1 * fp_rsqrts32(r1, s * r1);
    return _mm_mul_ps(q, _mm_set1_ps(r));
}

template <class Trig> NPB_FMA inline __m128 slerp(__m128 ra, __m128 rb, float t, float u, Trig &trig) {
    const __m128 na = normalise(ra);
    __m128 nb = normalise(rb);
    const float d = dot4(na, nb);
    float c = d;
    if (d < 0.0f) {
        nb = _mm_xor_ps(nb, _mm_set1_ps(-0.0f));
        c = -d;
    }
    const float theta = c < 1.0f ? trig.acosf(c) : 0.0f;
    if (std::fabs(theta) < 9.99999997e-7f)   // 0x358637bd
        return _mm_add_ps(_mm_mul_ps(na, _mm_set1_ps(u)), _mm_mul_ps(nb, _mm_set1_ps(t)));
    const float inv = 1.0f / trig.sinf(theta);
    const float wa = trig.sinf(u * theta) * inv;
    const float wb = trig.sinf(theta * t) * inv;
    return _mm_fmadd_ps(na, _mm_set1_ps(wa), _mm_mul_ps(nb, _mm_set1_ps(wb)));
}

// T * R(q) * S as 4x4 products
NPB_FMA inline Mat local_mat(__m128 T, __m128 q, __m128 S) {
    const float x = f0(q), y = f1(q), z = f2(q), w = f3(q);
    const float x2 = x + x, y2 = y + y, z2 = z + z;
    const float xx = x * x2, xy = x * y2, xz = x * z2, yy = y * y2, yz = y * z2, zz = z * z2;
    const float wx = x2 * w, wy = y2 * w, wz = w * z2;
    Mat R, Tm, Sm;
    R.lo = join(_mm_setr_ps(1.0f - (yy + zz), xy + wz, xz - wy, 0.0f), _mm_setr_ps(xy - wz, 1.0f - (xx + zz), yz + wx, 0.0f));
    R.hi = join(_mm_setr_ps(xz + wy, yz - wx, 1.0f - (xx + yy), 0.0f), _mm_setr_ps(0.0f, 0.0f, 0.0f, 1.0f));
    const __m128 t3 = _mm_blend_ps(T, _mm_set1_ps(1.0f), 8);
    Tm.lo = _mm256_setr_ps(1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f);
    Tm.hi = join(_mm_setr_ps(0.0f, 0.0f, 1.0f, 0.0f), t3);
    Sm.lo = _mm256_setr_ps(f0(S), 0.0f, 0.0f, 0.0f, 0.0f, f1(S), 0.0f, 0.0f);
    Sm.hi = _mm256_setr_ps(0.0f, 0.0f, f2(S), 0.0f, 0.0f, 0.0f, 0.0f, 1.0f);
    // T * (R * S); the translation column is T's own (no zero terms added to it: a -0 stays -0, as in the game's code)
    Mat m = mul(Tm, mul(R, Sm));
    m.hi = join(_mm256_castps256_ps128(m.hi), t3);
    return m;
}

NPB_FMA inline void store_mat(uint8_t *p, const Mat &m) {
    _mm256_storeu_ps(reinterpret_cast<float *>(p), m.lo);
    _mm256_storeu_ps(reinterpret_cast<float *>(p + 32), m.hi);
}

// M2 * (D * (M1 * M0)) with D = diag(k, k, k, 0): the game's result has no translation of the last transform and a zero w row
NPB_FMA inline Mat chain(const Mat &m0, const Mat &m1, const Mat &m2, float k) {
    Mat D;
    D.lo = _mm256_setr_ps(k, 0.0f, 0.0f, 0.0f, 0.0f, k, 0.0f, 0.0f);
    D.hi = _mm256_setr_ps(0.0f, 0.0f, k, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    return mul(m2, mul(D, mul(m1, m0)));
}

inline __m128 ld4(const uint8_t *p) { return _mm_loadu_ps(reinterpret_cast<const float *>(p)); }

// Does any float the blend reads (T, R, S of the three transforms, k) have exponent 0xff? Those inputs run the game's code.
inline bool inputs_finite(const uint8_t *L, size_t n) {
    const __m128i exp = _mm_set1_epi32(0x7f800000);
    const __m128i full = _mm_set1_epi32(-1), none = _mm_setzero_si128();
    const __m128i m3 = _mm_setr_epi32(-1, -1, -1, 0), m1 = _mm_setr_epi32(-1, 0, 0, 0);
    __m128i bad = _mm_setzero_si128();
    (void)full;
    for (size_t i = 0; i < n; ++i, L += kLocal) {
        for (int s = 0; s < 9; ++s) {
            // slots: 0 T0, 1 R0, 2 S0, 3 T1, 4 R1, 5 S1, 6 T2, 7 R2, 8 S2; the quaternions (1, 4, 7) have four lanes
            const __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i *>(L + s * 16));
            const __m128i m = (s % 3 == 1) ? full : m3;
            bad = _mm_or_si128(bad, _mm_and_si128(_mm_cmpeq_epi32(_mm_and_si128(v, exp), exp), m));
        }
        const __m128i k = _mm_loadu_si128(reinterpret_cast<const __m128i *>(L + 0x90));
        bad = _mm_or_si128(bad, _mm_and_si128(_mm_cmpeq_epi32(_mm_and_si128(k, exp), exp), m1));
        // k = +-0 (a uniform scale of zero: never in play) is left to the game's code: the sign of every zero the products make
        // depends on its summation order, which is not reproduced here
        bad = _mm_or_si128(bad, _mm_and_si128(_mm_cmpeq_epi32(_mm_and_si128(k, _mm_set1_epi32(0x7fffffff)), none), m1));
    }
    return _mm_movemask_epi8(bad) == 0;
}

// Is any float of the n output records' three matrices a NaN?
inline bool outputs_nan(const uint8_t *O, size_t n) {
    __m128i bad = _mm_setzero_si128();
    for (size_t i = 0; i < n; ++i, O += kBone)
        for (int s = 2; s < 14; ++s) {
            const __m128i v = _mm_and_si128(_mm_loadu_si128(reinterpret_cast<const __m128i *>(O + s * 16)), _mm_set1_epi32(0x7fffffff));
            bad = _mm_or_si128(bad, _mm_cmpgt_epi32(v, _mm_set1_epi32(0x7f800000)));
        }
    return _mm_movemask_epi8(bad) != 0;
}

// The blend itself: A, B = local arrays, out = the n bone records. No checks.
// Returns false (outputs not complete) when a blended k came out zero.
template <class Trig> NPB_FMA bool blend_core(const uint8_t *A, const uint8_t *B, uint8_t *out, size_t n, float t, Trig &trig) {
    const float u = 1.0f - t;
    const __m128 vt = _mm_set1_ps(t), vu = _mm_set1_ps(u);
    for (size_t i = 0; i < n; ++i, A += kLocal, B += kLocal, out += kBone) {
        __m128 ta[3], ra[3], sa[3], tb[3], rb[3], sb[3];
        for (int j = 0; j < 3; ++j) {
            ta[j] = ld4(A + j * 0x30);
            ra[j] = ld4(A + j * 0x30 + 0x10);
            sa[j] = ld4(A + j * 0x30 + 0x20);
            tb[j] = ld4(B + j * 0x30);
            rb[j] = ld4(B + j * 0x30 + 0x10);
            sb[j] = ld4(B + j * 0x30 + 0x20);
        }
        const float ka = ld4(A + 0x90)[0], kb = ld4(B + 0x90)[0];
        Mat bl[3], ma[3], mb[3];
        for (int j = 0; j < 3; ++j) {
            const __m128 tl = _mm_fmadd_ps(vt, tb[j], _mm_mul_ps(vu, ta[j]));
            const __m128 sl = _mm_fmadd_ps(vt, sb[j], _mm_mul_ps(vu, sa[j]));
            const __m128 ql = slerp(ra[j], rb[j], t, u, trig);
            bl[j] = local_mat(tl, ql, sl);
            ma[j] = local_mat(ta[j], ra[j], sa[j]);
            mb[j] = local_mat(tb[j], rb[j], sb[j]);
        }
        const float kl = ::fmaf(t, kb, u * ka);
        if (kl == 0.0f) return false;
        store_mat(out + 0x20, chain(bl[0], bl[1], bl[2], kl));
        store_mat(out + 0x60, chain(mb[0], mb[1], mb[2], kb));
        store_mat(out + 0xa0, chain(ma[0], ma[1], ma[2], ka));
    }
    return true;
}

// What the replacement does for one call: the host version for finite inputs, the game's own code (`lifted()`) when an input is
// not finite, or when a NaN came out (an overflow to infinity and then 0 * inf: the game's NaN rules differ from the host's, and
// the lifted function rewrites the same bytes). Returns true when the host version's result stands.
template <class Trig, class Lifted>
NPB_FMA bool blend_entry(const uint8_t *A, const uint8_t *B, uint8_t *out, size_t n, float t, Trig &trig, Lifted &&lifted) {
    if (!inputs_finite(A, n) || !inputs_finite(B, n) || !(t - t == 0.0f)) {
        lifted();
        return false;
    }
    if (!blend_core(A, B, out, n, t, trig) || outputs_nan(out, n)) {
        lifted();
        return false;
    }
    return true;
}

}  // namespace xc1de_pose_blend
