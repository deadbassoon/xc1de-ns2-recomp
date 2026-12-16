// SPDX-License-Identifier: GPL-3.0-or-later
// RE notes for this area (addresses, layouts, what is known and open): docs/re/animation.md
// Issue 0075: the pose blend main+0x19e20 (XC1 DE NS2 2.0.0) registered over the lifted function with a host SSE/FMA version
// (features/pose_blend_core.h, bit for bit the lifted output for finite inputs; the guest's own sinf / acosf are called).
// Called only through the pose vtable (main+0xb82670 slot 1) from main+0x19c30: fn_register needs no re-lift.
//
// `[xc1de] native_blend` (default 0) turns it on. `[xc1de] native_blend_check` (debug) runs both versions on every call, compares
// every byte the function writes, keeps the lifted result (so the game is unaffected) and logs `pose blend check:` once a second.
#include "features/pose_blend.h"
#include "features/pose_blend_core.h"

#include <immintrin.h>
#include <intrin.h>

#include <atomic>
#include <cstdio>
#include <chrono>
#include <vector>

#include "nxrt/abi.h"
#include "nxrt/config.h"
#include "nxrt/dispatch.h"
#include "nxrt/log.h"
#include "nxrt/memory.h"

namespace xc1de_pose_blend {
namespace {

constexpr const char *kTag = "xc1de.anim";

constexpr uint64_t kFn = 0x19e20, kFnEnd = 0x1b0c4;   // pacibsp .. retab (+4)
constexpr uint64_t kFnHash = 0x8fc4804cd31ad7b8ull;   // FNV-1a 64 of that code
constexpr uint64_t kSinf = 0x9d1360, kAcosf = 0x9d1390;   // main's import stubs (SDK sinf, acosf)
constexpr uint64_t kRow = 0xa07490;                   // (0, 0, 0, 1)
constexpr size_t kMaxBones = 4096;
constexpr uint64_t kBone = xc1de_pose_blend::kBone, kLocal = xc1de_pose_blend::kLocal;

nxrt::GuestFn g_orig = nullptr, g_sinf = nullptr, g_acosf = nullptr;
bool g_check = false;

template <class T> inline T rd(uint64_t a) {
    T v;
    std::memcpy(&v, reinterpret_cast<const void *>(a), sizeof v);
    return v;
}
inline uint8_t *hp(uint64_t a) { return reinterpret_cast<uint8_t *>(a); }

// sinf / acosf of the guest (what the lifted function calls), on the calling thread's context
struct GuestTrig {
    ::Ctx *c;
    float call(nxrt::GuestFn f, float x) {
        std::memset(&c->v[0], 0, sizeof c->v[0]);
        c->v[0].f[0] = x;
        f(c);
        return c->v[0].f[0];
    }
    float sinf(float x) { return call(g_sinf, x); }
    float acosf(float x) { return call(g_acosf, x); }
};

std::atomic<uint64_t> g_calls{0}, g_bones{0}, g_fallbacks{0}, g_bad_calls{0}, g_bad_bytes{0}, g_lifted_ns{0}, g_native_ns{0},
    g_w_calls{0}, g_w_bones{0}, g_w_lifted_ns{0}, g_w_native_ns{0};
std::atomic<int64_t> g_w_start{0};
std::atomic<int> g_lines{0};

int64_t now_ns() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

struct Args {
    uint64_t A, O, B, begin;
    size_t n;
    float t;
};

// false: the lifted function must run (odd arguments); n == 0 means nothing to do
bool read_args(::Ctx *c, Args *a) {
    a->A = c->x[0];
    a->O = c->x[1];
    a->B = c->x[2];
    a->t = c->v[0].f[0];
    a->begin = rd<uint64_t>(a->O + 8);
    const uint64_t end = rd<uint64_t>(a->O + 0x10);
    a->n = 0;
    if (end == a->begin) return true;
    if (end < a->begin || (end - a->begin) % kBone != 0 || (end - a->begin) / kBone > kMaxBones) return false;
    a->n = static_cast<size_t>((end - a->begin) / kBone);
    return true;
}


bool overlaps(uint64_t p, uint64_t pn, uint64_t q, uint64_t qn) { return p < q + qn && q < p + pn; }

// Runs the host version on the call in *c; the lifted function (g_orig) when the call is not one it handles.
void entry(::Ctx *c) {
    Args a;
    if (!read_args(c, &a)) {
        g_orig(c);
        return;
    }
    if (a.n == 0) return;
    const uint64_t la = rd<uint64_t>(a.A + 0x28), lb = rd<uint64_t>(a.B + 0x28), ln = a.n * kLocal, on = a.n * kBone;
    if (overlaps(a.begin, on, la, ln) || overlaps(a.begin, on, lb, ln)) {
        g_orig(c);
        return;
    }
    // callee-saved registers and sp are untouched by the host code and by the guest's sinf / acosf; the arguments are rebuilt for
    // the lifted function should it have to run after the maths calls
    const uint64_t x0 = c->x[0], x1 = c->x[1], x2 = c->x[2];
    GuestTrig trig{c};
    const bool host = blend_entry(hp(la), hp(lb), hp(a.begin), a.n, a.t, trig, [&] {
        c->x[0] = x0;
        c->x[1] = x1;
        c->x[2] = x2;
        std::memset(&c->v[0], 0, sizeof c->v[0]);
        c->v[0].f[0] = a.t;
        g_orig(c);
    });
    if (!host) g_fallbacks.fetch_add(1, std::memory_order_relaxed);
}

// [xc1de] native_blend_check: both versions on the same input, compared; the lifted result stays
void entry_check(::Ctx *c) {
    Args a;
    if (!read_args(c, &a)) {
        g_orig(c);
        return;
    }
    if (a.n == 0) return;
    const uint64_t la = rd<uint64_t>(a.A + 0x28), lb = rd<uint64_t>(a.B + 0x28), ln = a.n * kLocal, on = a.n * kBone;
    if (overlaps(a.begin, on, la, ln) || overlaps(a.begin, on, lb, ln)) {
        g_orig(c);
        return;
    }
    // The lifted function runs on the game's own buffers as always (the game gets exactly its result); the host version writes a
    // private copy, which is compared with the lifted result. Nothing is restored: the game runs this function on several job
    // threads at once, and a restore of the output would race with the other threads' writes (the first version did that).
    thread_local std::vector<uint8_t> lifted, mine;
    const ::Ctx before = *c;
    const int64_t t0 = now_ns();
    g_orig(c);
    const int64_t t1 = now_ns();
    lifted.assign(hp(a.begin), hp(a.begin) + on);
    mine.assign(on, 0);
    ::Ctx cn = before;
    GuestTrig trig{&cn};
    const int64_t t2 = now_ns();
    const bool host = blend_entry(hp(la), hp(lb), mine.data(), a.n, a.t, trig, [&] {});
    const int64_t t3 = now_ns();
    g_calls.fetch_add(1, std::memory_order_relaxed);
    g_bones.fetch_add(a.n, std::memory_order_relaxed);
    g_w_calls.fetch_add(1, std::memory_order_relaxed);
    g_w_bones.fetch_add(a.n, std::memory_order_relaxed);
    g_w_lifted_ns.fetch_add(static_cast<uint64_t>(t1 - t0), std::memory_order_relaxed);
    if (!host) g_fallbacks.fetch_add(1, std::memory_order_relaxed);
    else g_w_native_ns.fetch_add(static_cast<uint64_t>(t3 - t2), std::memory_order_relaxed);
    if (host) {
        uint64_t bytes = 0;
        for (size_t bone = 0; bone < a.n; ++bone) {
            const uint8_t *x = mine.data() + bone * kBone, *y = lifted.data() + bone * kBone;
            if (std::memcmp(x + 0x20, y + 0x20, 0xc0) == 0) continue;
            for (size_t i = 0x20; i < kBone; ++i) {
                if (x[i] == y[i]) continue;
                if (!bytes && g_lines.fetch_add(1) < 40) {
                    const size_t w = i & ~static_cast<size_t>(3);
                    uint32_t lw, hw;
                    std::memcpy(&lw, y + w, 4);
                    std::memcpy(&hw, x + w, 4);
                    char buf[700];
                    int n = 0;
                    for (int k = 0; k < 37; ++k) {
                        uint32_t u, v;
                        std::memcpy(&u, hp(la) + bone * kLocal + k * 4, 4);
                        std::memcpy(&v, hp(lb) + bone * kLocal + k * 4, 4);
                        n += std::snprintf(buf + n, sizeof buf - n, "%08x/%08x ", u, v);
                    }
                    NXLOG_W(kTag, "pose blend check: DIFFERS: %zu bones, t %g, bone %zu offset 0x%zx: lifted %08x, host %08x; inputs A/B by word: %s",
                            a.n, static_cast<double>(a.t), bone, w, lw, hw, buf);
                }
                ++bytes;
            }
        }
        if (bytes) {
            g_bad_calls.fetch_add(1);
            g_bad_bytes.fetch_add(bytes);
        }
    }
    int64_t w0 = g_w_start.load();
    if (!w0) {
        g_w_start.compare_exchange_strong(w0, t0);
    } else if (t3 - w0 >= 1000000000ll && g_w_start.compare_exchange_strong(w0, t3)) {
        const uint64_t wc = g_w_calls.exchange(0), wb = g_w_bones.exchange(0), wl = g_w_lifted_ns.exchange(0), wn = g_w_native_ns.exchange(0);
        NXLOG_I(kTag, "pose blend check: %llu calls (%llu bones) in the last second, lifted %.2f ms, host %.2f ms (CPU, summed over threads); "
                "since start %llu calls (%llu bones), %llu ran the lifted function instead (non-finite input or NaN out), %llu calls differ (%llu bytes)",
                static_cast<unsigned long long>(wc), static_cast<unsigned long long>(wb), static_cast<double>(wl) / 1e6,
                static_cast<double>(wn) / 1e6, static_cast<unsigned long long>(g_calls.load()),
                static_cast<unsigned long long>(g_bones.load()), static_cast<unsigned long long>(g_fallbacks.load()),
                static_cast<unsigned long long>(g_bad_calls.load()), static_cast<unsigned long long>(g_bad_bytes.load()));
    }
}

__attribute__((target("xsave"))) bool cpu_has_fma() {
    int r[4];
    __cpuid(r, 1);
    const bool osxsave = (r[2] >> 27) & 1, avx = (r[2] >> 28) & 1, fma = (r[2] >> 12) & 1;
    return osxsave && avx && fma && (_xgetbv(0) & 6) == 6;
}

}  // namespace

void install(uint64_t main_base) {
    const bool on = nxrt::config_get_bool("xc1de", "native_blend", false);
    g_check = nxrt::config_get_bool("xc1de", "native_blend_check", false);
    if (!on && !g_check) return;   // the default: the game's own code, nothing registered
    if (!nxrt::mem::is_mapped(main_base + kFn, kFnEnd - kFn) || !nxrt::mem::is_mapped(main_base + kRow, 16)) {
        NXLOG_W(kTag, "pose blend: main+0x%llx is not mapped: not armed", static_cast<unsigned long long>(kFn));
        return;
    }
    uint64_t h = 0xcbf29ce484222325ull;
    for (const uint8_t *p = hp(main_base + kFn), *end = hp(main_base + kFnEnd); p != end; ++p) h = (h ^ *p) * 0x100000001b3ull;
    float row[4];
    std::memcpy(row, hp(main_base + kRow), 16);
    // The vtable slot (main+0xb82678) is relocated by the guest's loader after this runs: it is not compared here.
    if (h != kFnHash || row[0] != 0.0f || row[1] != 0.0f || row[2] != 0.0f ||
        row[3] != 1.0f || std::signbit(row[0]) || std::signbit(row[1]) || std::signbit(row[2])) {
        NXLOG_W(kTag, "pose blend: main+0x%llx is not the expected code or constant (another build?): not armed",
                static_cast<unsigned long long>(kFn));
        return;
    }
    if (!cpu_has_fma()) {
        NXLOG_I(kTag, "pose blend: this processor has no FMA: the game's own code");
        return;
    }
    g_orig = nxrt::fn_lookup(main_base + kFn);
    g_sinf = nxrt::fn_lookup(main_base + kSinf);
    g_acosf = nxrt::fn_lookup(main_base + kAcosf);
    if (!g_orig || !g_sinf || !g_acosf) {
        NXLOG_W(kTag, "pose blend: main+0x%llx or its sinf / acosf imports are not lifted functions of this build: not armed",
                static_cast<unsigned long long>(kFn));
        return;
    }
    nxrt::fn_register(main_base + kFn, g_check ? entry_check : entry);
    NXLOG_I(kTag, "pose blend: host code for the pose blend main+0x%llx%s", static_cast<unsigned long long>(kFn),
            g_check ? "; [xc1de] native_blend_check = 1 (debug): both versions run, the lifted result is kept" : "");
}

}  // namespace xc1de_pose_blend
