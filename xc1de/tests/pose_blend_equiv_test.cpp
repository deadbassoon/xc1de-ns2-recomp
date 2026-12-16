// SPDX-License-Identifier: GPL-3.0-or-later
// No-game equivalence test of the host pose blend (features/pose_blend_core.h) against the lifted function main+0x19e20 (issue 0075).
// The lifted function is game-derived and never committed: CMake copies it out of the local lift (xc1de/tests/extract_lifted_fn.py,
// $XC1DE_LIFT_DIR or F:/Games/XB/build/lift/main) into the build folder. Without the lift this prints SKIPPED and exits 0.
//   cmake --build <build> --target xc1de_pose_blend_equiv_test && ctest --test-dir <build> -R xc1de_pose_blend_equiv
#include <intrin.h>

#include <nxrecomp/cxx.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>

#include "features/pose_blend_core.h"

extern "C" const int have_lift;
extern "C" void lifted_blend_ref(Ctx *__restrict c);

// The two maths imports of the game (SDK sinf / acosf): one reference for both sides.
extern "C" void f_71009d1360(Ctx *__restrict c) { float x = c->v[0].f[0]; std::memset(&c->v[0], 0, 16); c->v[0].f[0] = ::sinf(x); }
extern "C" void f_71009d1390(Ctx *__restrict c) { float x = c->v[0].f[0]; std::memset(&c->v[0], 0, 16); c->v[0].f[0] = ::acosf(x); }
extern "C" void call_indirect(Ctx *, uint64_t a) { std::fprintf(stderr, "call_indirect %llx\n", (unsigned long long)a); std::abort(); }
extern "C" void host_import(Ctx *, uint32_t id) { std::fprintf(stderr, "host_import %u\n", id); std::abort(); }
extern "C" void guest_trap(const char *w, uint64_t a) { std::fprintf(stderr, "trap %s %llx\n", w, (unsigned long long)a); std::abort(); }
extern "C" void guest_unimpl(uint64_t pc, uint32_t, const char *w) { std::fprintf(stderr, "unimpl %s %llx\n", w, (unsigned long long)pc); std::abort(); }
extern "C" void guest_svc(Ctx *, uint32_t) { std::abort(); }
extern "C" uint64_t guest_mrs(Ctx *, uint32_t) { std::abort(); }
extern "C" void guest_msr(Ctx *, uint32_t, uint64_t) { std::abort(); }
extern "C" __declspec(dllimport) void *__stdcall VirtualAlloc(void *, size_t, unsigned long, unsigned long);

namespace {

struct RefTrig {
    float sinf(float x) { return ::sinf(x); }
    float acosf(float x) { return ::acosf(x); }
};

struct Pose {
    std::vector<uint8_t> a, b, out;
    uint8_t objA[0x40], objB[0x40], objO[0x40];
};

std::vector<uint8_t> g_stack(1 << 20);

float bits_f(uint32_t b) { float f; std::memcpy(&f, &b, 4); return f; }

void rand_quat(std::mt19937 &g, float *q, int kind) {
    std::normal_distribution<float> n(0.f, 1.f);
    for (int i = 0; i < 4; i++) q[i] = n(g);
    float l = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    for (int i = 0; i < 4; i++) q[i] /= l;
    if (kind == 1) for (int i = 0; i < 4; i++) q[i] *= 1e-4f;          // under the squared-length floor
    else if (kind == 2) for (int i = 0; i < 4; i++) q[i] *= 0.5f + 1.5f * (std::uniform_int_distribution<int>(0, 1000)(g) / 1000.f);
    else if (kind == 3) for (int i = 0; i < 4; i++) q[i] = 0.f;        // exactly zero
    else if (kind == 4) for (int i = 0; i < 4; i++) q[i] = (q[i] < 0 ? -0.f : 0.f);   // signed zeros
}

void fill(std::mt19937 &g, Pose &p, int bones, bool wild) {
    std::uniform_real_distribution<float> u(-2.f, 2.f);
    std::uniform_int_distribution<int> k(0, 19), z(0, 15);
    p.a.assign(bones * 0xa0, 0); p.b.assign(bones * 0xa0, 0); p.out.assign(bones * 0xe0, 0);
    for (int i = 0; i < bones; i++) {
        float *ra = reinterpret_cast<float *>(&p.a[i * 0xa0]), *rb = reinterpret_cast<float *>(&p.b[i * 0xa0]);
        for (int j = 0; j < 40; j++) { ra[j] = u(g); rb[j] = u(g); }
        for (int j = 0; j < 36; j++) {   // zeros, negative zeros, huge and tiny values among the translations, scales and k
            const int w = z(g);
            if (w == 0) ra[j] = 0.f; else if (w == 1) ra[j] = -0.f; else if (w == 2 && wild) ra[j] = 1e6f; else if (w == 3 && wild) ra[j] = 1e-30f;
            const int v = z(g);
            if (v == 0) rb[j] = 0.f; else if (v == 1) rb[j] = -0.f; else if (v == 2 && wild) rb[j] = -1e6f; else if (v == 3 && wild) rb[j] = 1e-30f;
        }
        for (int qo : {4, 16, 28}) {   // quaternions at 0x10, 0x40, 0x70
            const int kind = k(g);
            rand_quat(g, ra + qo, kind == 5 ? 1 : kind == 6 ? 2 : kind == 7 ? 3 : kind == 8 ? 4 : 0);
            if (kind == 9) std::memcpy(rb + qo, ra + qo, 16);                                         // equal: linear branch
            else if (kind == 10) for (int j = 0; j < 4; j++) rb[qo + j] = -ra[qo + j];               // opposite
            else if (kind == 11) { std::memcpy(rb + qo, ra + qo, 16); rb[qo] = std::nextafterf(rb[qo], 1e9f); }   // 1 ulp apart
            else if (kind == 12) { std::memcpy(rb + qo, ra + qo, 16); rb[qo + 1] += 1e-4f; }          // 1e-4 apart
            else rand_quat(g, rb + qo, kind == 13 ? 1 : kind == 14 ? 2 : kind == 15 ? 3 : kind == 16 ? 4 : 0);
        }
        if (z(g) == 0 && k(g) == 0) ra[36] = 0.f;   // k = 0 is rare in play: the gate sends it to the lifted function
        if (z(g) == 0 && k(g) == 0) rb[36] = -0.f;
        // junk in the unread lanes (the fourth word of the vector slots, the tail of the record)
        for (int off : {3, 11, 15, 23, 27, 35}) { ra[off] = bits_f(0x7fc00001u); rb[off] = bits_f(0xff800000u); }
        ra[39] = 123.f; rb[39] = bits_f(0x7fc00000u);
    }
    std::memset(p.objA, 0, sizeof p.objA); std::memset(p.objB, 0, sizeof p.objB); std::memset(p.objO, 0, sizeof p.objO);
    uint64_t pa = reinterpret_cast<uint64_t>(p.a.data()), pb = reinterpret_cast<uint64_t>(p.b.data());
    uint64_t o0 = reinterpret_cast<uint64_t>(p.out.data()), o1 = o0 + p.out.size();
    std::memcpy(p.objA + 0x28, &pa, 8); std::memcpy(p.objB + 0x28, &pb, 8);
    std::memcpy(p.objO + 8, &o0, 8); std::memcpy(p.objO + 16, &o1, 8);
    for (size_t i = 0; i < p.out.size(); i++) p.out[i] = static_cast<uint8_t>(0xa5 ^ i);   // bytes the blend must leave alone
}

void setup(Ctx &c, Pose &p, float t, std::mt19937 &g) {
    std::memset(&c, 0, sizeof c);
    std::uniform_int_distribution<uint64_t> r;
    for (int i = 0; i < 31; i++) c.x[i] = r(g);
    for (int i = 0; i < 32; i++) { c.v[i].d[0] = r(g); c.v[i].d[1] = r(g); }
    c.x[0] = reinterpret_cast<uint64_t>(p.objA);
    c.x[1] = reinterpret_cast<uint64_t>(p.objO);
    c.x[2] = reinterpret_cast<uint64_t>(p.objB);
    c.x[31] = (reinterpret_cast<uint64_t>(g_stack.data()) + g_stack.size() - 4096) & ~uint64_t(15);
    c.v[0].f[0] = t;
}

int g_printed = 0;
long g_tally[3][16];   // differing floats by matrix (blended, B, A) and element

bool a_alone_differs(const float *rec, bool show) {   // rec: 40 floats of A (and B = A)
    Pose p;
    std::mt19937 g0(1);
    fill(g0, p, 1, false);
    std::memcpy(p.a.data(), rec, 0xa0);
    p.b = p.a;
    Ctx c;
    setup(c, p, 0.5f, g0);
    lifted_blend_ref(&c);
    const std::vector<uint8_t> want = p.out;
    RefTrig trig;
    xc1de_pose_blend::blend_core(p.a.data(), p.b.data(), p.out.data(), 1, 0.5f, trig);
    const bool d = std::memcmp(&want[0xa0], &p.out[0xa0], 0x40) != 0;
    if (d && show) {
        const float *o = reinterpret_cast<const float *>(&want[0xa0]), *h = reinterpret_cast<const float *>(&p.out[0xa0]);
        for (int r = 0; r < 4; r++) {
            for (int q = 0; q < 4; q++) std::printf("%+g ", o[q * 4 + r]);
            std::printf("  |  ");
            for (int q = 0; q < 4; q++) std::printf("%+g ", h[q * 4 + r]);
            std::printf("\n");
        }
    }
    return d;
}

void minimise_mode(std::mt19937 &g) {
    int shown = 0;
    for (int n = 0; n < 20000 && shown < 4; n++) {
        Pose p;
        fill(g, p, 1, false);
        float rec[40];
        std::memcpy(rec, p.a.data(), 0xa0);
        for (int j = 0; j < 40; j++) if (j % 4 == 3 && j != 36) rec[j] = 0;
        if (rec[36] == 0.f) rec[36] = 1.5f;
        if (!a_alone_differs(rec, false)) continue;
        for (int pass = 0; pass < 2; pass++)
            for (int j = 0; j < 37; j++) {
                if (j % 4 == 3 && j != 36) continue;
                for (float cand : {0.f, 1.f, -1.f, -0.f, 2.f}) {
                    if (j == 36 && cand == 0.f) continue;
                    float keep = rec[j];
                    rec[j] = cand;
                    if (a_alone_differs(rec, false)) break;
                    rec[j] = keep;
                }
            }
        std::printf("minimal A record:\n");
        const char *nm[] = {"T0", "R0", "S0", "T1", "R1", "S1", "T2", "R2", "S2"};
        for (int s = 0; s < 9; s++) std::printf("  %s %+g %+g %+g %+g\n", nm[s], rec[s * 4], rec[s * 4 + 1], rec[s * 4 + 2], rec[s * 4 + 3]);
        std::printf("  k %+g\n", rec[36]);
        a_alone_differs(rec, true);
        ++shown;
    }
}

}  // namespace

int main(int argc, char **argv) {
    if (!have_lift) {
        std::printf("pose_blend_equiv: SKIPPED (no local lift of main: set XC1DE_LIFT_DIR or install the game)\n");
        return 0;
    }
    const int cases = argc > 1 ? std::atoi(argv[1]) : 4000;
    void *ro = VirtualAlloc(reinterpret_cast<void *>(0x7100a00000ull), 0x10000, 0x3000, 0x04);   // 64 KB granularity: the page is inside
    if (ro != reinterpret_cast<void *>(0x7100a00000ull)) { std::printf("cannot map main+0xa00000\n"); return 2; }
    float row[4] = {0.f, 0.f, 0.f, 1.f};
    if (const char *e = std::getenv("ROW_W")) row[3] = static_cast<float>(std::atof(e));
    std::memcpy(reinterpret_cast<uint8_t *>(0x7100a07490ull), row, 16);
    if (std::getenv("SHOW_RO")) std::printf("ro %p, at 0x7100a07490: %g %g %g %g\n", ro, ((float *)0x7100a07490ull)[0], ((float *)0x7100a07490ull)[1], ((float *)0x7100a07490ull)[2], ((float *)0x7100a07490ull)[3]);

    std::mt19937 g(12345);
    std::uniform_real_distribution<float> ut(0.f, 1.f);
    if (argc > 4 && !std::strcmp(argv[2], "replay")) {   // debug: one bone from a log line "A/B" hex words (argv[3] file, argv[4] t)
        Pose p;
        fill(g, p, 1, false);
        float *a = reinterpret_cast<float *>(p.a.data()), *b = reinterpret_cast<float *>(p.b.data());
        std::memset(a, 0, 0xa0); std::memset(b, 0, 0xa0);
        FILE *f = std::fopen(argv[3], "r");
        char w1[32];
        for (int i = 0; i < 37 && f && std::fscanf(f, "%31s", w1) == 1; i++) {
            uint32_t x, y;
            std::sscanf(w1, "%x/%x", &x, &y);
            std::memcpy(a + i, &x, 4); std::memcpy(b + i, &y, 4);
        }
        const float t = static_cast<float>(std::atof(argv[4]));
        Ctx c;
        setup(c, p, t, g);
        lifted_blend_ref(&c);
        std::vector<uint8_t> want = p.out;
        RefTrig trig;
        xc1de_pose_blend::blend_core(p.a.data(), p.b.data(), p.out.data(), 1, t, trig);
        for (int m = 0; m < 3; m++) {
            std::printf("matrix %d (blended, B, A), lifted | host:\n", m);
            const float *o = reinterpret_cast<const float *>(&want[0x20 + m * 0x40]), *h = reinterpret_cast<const float *>(&p.out[0x20 + m * 0x40]);
            for (int r = 0; r < 4; r++) {
                for (int q = 0; q < 4; q++) std::printf("%+9.5f ", o[q * 4 + r]);
                std::printf("  |  ");
                for (int q = 0; q < 4; q++) std::printf("%+9.5f ", h[q * 4 + r]);
                std::printf("\n");
            }
        }
        return 0;
    }
    if (argc > 2 && !std::strcmp(argv[2], "min")) { minimise_mode(g); return 0; }
    if (argc > 5) {   // debug: one bone, R identity, S = 1 except the y of each transform, T all (tx, 0, 0): argv[2] k, [3..5] S.y of M0, M1, M2, [6] tx
        Pose p;
        fill(g, p, 1, false);
        float *a = reinterpret_cast<float *>(p.a.data());
        std::memset(a, 0, 0xa0);
        for (int j = 0; j < 3; j++) {
            a[j * 12 + 7] = 1;
            a[j * 12 + 8] = a[j * 12 + 10] = 1;
            a[j * 12 + 9] = static_cast<float>(std::atof(argv[3 + j]));
            if (argc > 6) a[j * 12] = static_cast<float>(std::atof(argv[6]));
            if (const char *e = std::getenv("DUMP_T3")) a[j * 12 + 3] = static_cast<float>(std::atof(e));
            if (const char *e = std::getenv("DUMP_S3")) a[j * 12 + 11] = static_cast<float>(std::atof(e));
        }
        a[36] = static_cast<float>(std::atof(argv[2]));
        p.b = p.a;
        Ctx c;
        setup(c, p, 0.5f, g);
        lifted_blend_ref(&c);
        std::vector<uint8_t> want = p.out;
        RefTrig trig;
        xc1de_pose_blend::blend_core(p.a.data(), p.b.data(), p.out.data(), 1, 0.5f, trig);
        const float *o = reinterpret_cast<const float *>(want.data()), *h = reinterpret_cast<const float *>(p.out.data());
        std::printf("matrix A alone, lifted | host (rows), signs shown:\n");
        for (int r = 0; r < 4; r++) {
            for (int q = 0; q < 4; q++) std::printf("%+g ", o[40 + q * 4 + r]);
            std::printf("  |  ");
            for (int q = 0; q < 4; q++) std::printf("%+g ", h[40 + q * 4 + r]);
            std::printf("\n");
        }
        return 0;
    }
    int bad = 0, native_calls = 0, fell_back = 0;
    uint64_t bones_total = 0;
    for (int n = 0; n < cases; n++) {
        Pose p;
        const int bones = 1 + (n % 97);
        fill(g, p, bones, n % 5 == 4);
        float t;
        switch (n % 9) {
            case 0: t = 0.f; break;
            case 1: t = 1.f; break;
            case 2: t = 0.5f; break;
            case 3: t = 1.f - 30.f * (1.f / 30.f) * (float)(n % 30) / 30.f; break;
            case 4: t = -0.1f; break;
            case 5: t = 1.1f; break;
            default: t = ut(g); break;
        }
        std::mt19937 g1 = g;
        Ctx c1;
        setup(c1, p, t, g1);
        g = g1;
        const std::vector<uint8_t> pa = p.a, pb = p.b, pre = p.out;
        lifted_blend_ref(&c1);
        const std::vector<uint8_t> want = p.out;
        p.out = pre;
        RefTrig trig;
        // the entry logic of the module: host version, or the lifted one on a non-finite input / NaN output
        Ctx c2 = c1;
        setup(c2, p, t, g1);
        const bool native = xc1de_pose_blend::blend_entry(p.a.data(), p.b.data(), p.out.data(), bones, t, trig,
                                                          [&] { Ctx cc = c2; lifted_blend_ref(&cc); });
        native_calls += native;
        fell_back += !native;
        bones_total += bones;
        for (size_t i = 0; i + 4 <= want.size(); i += 4) {
            const size_t o = i % 0xe0;
            if (o >= 0x20 && std::memcmp(&want[i], &p.out[i], 4)) ++g_tally[(o - 0x20) / 0x40][((o - 0x20) % 0x40) / 4];
        }
        const bool ok = want == p.out && pa == p.a && pb == p.b;
        if (!ok && bad++ < 8) {
            std::printf("case %d (%d bones, t %g, %s): output DIFFERS\n", n, bones, t, native ? "host" : "fell back");
            int shown = 0;
            for (size_t i = 0; i + 4 <= want.size() && shown < 6; i += 4)
                if (std::memcmp(&want[i], &p.out[i], 4)) {
                    uint32_t w, h;
                    std::memcpy(&w, &want[i], 4); std::memcpy(&h, &p.out[i], 4);
                    std::printf("  bone %zu +0x%02zx: lifted %08x host %08x\n", i / 0xe0, i % 0xe0, w, h);
                    if (!shown && std::getenv("POSE_BLEND_TEST_DUMP")) {
                        const size_t bone = i / 0xe0;
                        const float *fa = reinterpret_cast<const float *>(&pa[bone * 0xa0]), *fb = reinterpret_cast<const float *>(&pb[bone * 0xa0]);
                        std::printf("  A: "); for (int q = 0; q < 37; q++) std::printf("%g ", fa[q]);
                        std::printf("\n  B: "); for (int q = 0; q < 37; q++) std::printf("%g ", fb[q]);
                        std::printf("\n");
                    }
                    ++shown;
                }
        }
    }
    std::printf("%d cases, %llu bones, %d ran on the host version, %d fell back to the lifted function, %d differ\n", cases,
                (unsigned long long)bones_total, native_calls, fell_back, bad);
    (void)g_printed;
    for (int m = 0; m < 3; m++) {
        std::printf("%s differing floats by element:", m == 0 ? "blended" : m == 1 ? "B alone" : "A alone");
        for (int e = 0; e < 16; e++) std::printf(" %ld", g_tally[m][e]);
        std::printf("\n");
    }

    // the table version of FRSQRTE against fpexact.h's, on every float exponent and a spread of mantissas
    {
        uint64_t differ = 0;
        for (uint32_t e = 0; e < 256; ++e)
            for (uint32_t m = 0; m < (1u << 23); m += 997) {
                const float x = bits_f((e << 23) | m), y = bits_f((1u << 31) | (e << 23) | m);
                const float a = xc1de_pose_blend::rsqrte_fast(x), b = rsqrte_f(x), c = xc1de_pose_blend::rsqrte_fast(y), d = rsqrte_f(y);
                uint32_t ab, bb, cb, db;
                std::memcpy(&ab, &a, 4); std::memcpy(&bb, &b, 4); std::memcpy(&cb, &c, 4); std::memcpy(&db, &d, 4);
                differ += (ab != bb) + (cb != db);
            }
        if (differ) { std::printf("FAILED: rsqrte_fast differs from rsqrte_f on %llu inputs\n", (unsigned long long)differ); ++bad; }
    }

    // non-finite inputs must be refused
    {
        Pose p;
        fill(g, p, 4, false);
        float *f = reinterpret_cast<float *>(&p.a[0xa0 + 0x44]);
        *f = bits_f(0x7f800000u);   // inf in the second bone's second quaternion
        if (xc1de_pose_blend::inputs_finite(p.a.data(), 4)) { std::printf("FAILED: infinity let through\n"); ++bad; }
        *f = 1.f;
        p.a[0xa0 + 0x0c] = 0xff; p.a[0xa0 + 0x0f] = 0x7f;   // a NaN in a lane that is not read
        if (!xc1de_pose_blend::inputs_finite(p.a.data(), 4)) { std::printf("FAILED: unread lane refused\n"); ++bad; }
    }

    // speed: 80 bones, t 0.37
    Pose p;
    fill(g, p, 80, false);
    RefTrig trig;
    struct CheapTrig {
        float sinf(float x) { return x * 0.5f; }
        float acosf(float x) { return 1.0f - x; }
    } cheap;
    for (int pass = 0; pass < 3; pass++) {
        double best = 1e30;
        for (int rep = 0; rep < 5; rep++) {
            Ctx tmpl;
            setup(tmpl, p, 0.37f, g);
            auto t0 = std::chrono::steady_clock::now();
            for (int it = 0; it < 500; it++) {
                if (pass == 2) xc1de_pose_blend::blend_core(p.a.data(), p.b.data(), p.out.data(), 80, 0.37f, cheap);
                else if (pass) xc1de_pose_blend::blend_core(p.a.data(), p.b.data(), p.out.data(), 80, 0.37f, trig);
                else { Ctx c = tmpl; lifted_blend_ref(&c); }
            }
            best = std::min(best, std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / 500.0);
        }
        std::printf("%s: %.2f us per call of 80 bones (%.1f ns a bone)\n", pass == 2 ? "host, trig free" : pass ? "host   " : "lifted ", best, best * 1000.0 / 80);
    }
    return bad ? 1 : 0;
}
