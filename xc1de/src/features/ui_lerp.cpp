// SPDX-License-Identifier: GPL-3.0-or-later
// The UI of XC1 DE NS2 above 60 fps: the UI's fades and slides are interpolated between the game's 30 Hz steps ([xc1de] ui_lerp).
#include "features/ui_lerp.h"

#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <utility>

#include "nxrt/config.h"
#include "nxrt/dispatch.h"
#include "nxrt/hooks.h"
#include "nxrt/log.h"
#include "nxrt/memory.h"
#include "nxrt/runtime.h"

#include "features/framerate.h"
#include "features/ui_lerp_state.h"

// ---- UI interpolation, XC1 DE NS2 ([xc1de] ui_lerp, on by default) -------------------------------------------------------------
// The layout animations (menu fades and slides) are stepped on the game's 30 Hz tick (their setters write a ring indexed by device
// +0x1a9), while the UI itself is drawn every frame: measured at 116 fps, a node's drawn matrix and colour change once every 4 frames.
// So each drawn node's last two tick values are kept and the draw gets the lerp between them over one tick period of host time: one
// tick (~33 ms) of extra latency, motion at the draw rate. Nodes whose values change on consecutive frames (already per frame), nodes
// not drawn the frame before (new, or shown again) and jumps over [xc1de] ui_lerp_snap (in the matrix's units, about screen fractions)
// are drawn as they are. The arguments are put back after the call.
// Pass-through wrappers on functions reached by indirect calls only: no re-lift. The wrapped functions: the per-frame commit
// dispatcher (main+0x5880, counts frames) and the eight node types' draw (virtual +0x50: node, ctx, 2x3 matrix, colour rgba). The
// default +0x50 (main+0x7b40f0) is a bare ret shared with other slots, so it is left alone.
namespace xc1de_ui_lerp {
namespace {

struct Target {
    uint64_t off;
    const char *name;
};
constexpr Target kTargets[] = {
    {0x5880, "app+0x60 frame commit"},
    {0x7a75f0, "+0x50 a"}, {0x7aa000, "+0x50 b"}, {0x7ac3a0, "+0x50 c"}, {0x7acae0, "+0x50 d"},
    {0x7ad600, "+0x50 e"}, {0x7add80, "+0x50 f"}, {0x7ae3f0, "+0x50 g"}, {0x7ae9d0, "+0x50 h"},
};
constexpr int kN = static_cast<int>(sizeof(kTargets) / sizeof(kTargets[0]));
constexpr int kFrame = 0, kDraw50First = 1;

nxrt::GuestFn g_orig[kN] = {};
std::atomic<uint64_t> g_frames{0};   // calls of the frame commit
std::atomic<bool> g_live{false};     // the wrappers are installed and the interpolation applies
std::atomic<bool> g_ab_off{false};   // F10 (debug mode): drawn as the game steps it, for an A/B look
float g_lerp_snap = 0.25f;
std::mutex g_lerp_mu;
std::unordered_map<uint64_t, LerpState> g_lerp_nodes;

// Fills out[] and returns true when the node is to be drawn with something other than v.
bool lerp_node(uint64_t node, uint64_t frame, const float *v, float *out) {
    const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    std::lock_guard<std::mutex> lk(g_lerp_mu);
    if (g_lerp_nodes.size() > 100000) g_lerp_nodes.clear();
    auto [it, fresh] = g_lerp_nodes.try_emplace(node);
    return lerp_step(it->second, fresh, frame, now, v, out, g_lerp_snap);
}

void draw50(::Ctx *c, int i) {
    const uint64_t node = c->x[0], m = c->x[2], col = c->x[3];
    if (!nxrt::mem::is_mapped(m, 24) || !nxrt::mem::is_mapped(col, 16)) {
        g_orig[i](c);
        return;
    }
    float v[10];
    std::memcpy(v, reinterpret_cast<const void *>(m), 6 * sizeof(float));
    std::memcpy(v + 6, reinterpret_cast<const void *>(col), 4 * sizeof(float));
    float out[10];
    if (g_live.load(std::memory_order_relaxed) && !g_ab_off.load(std::memory_order_relaxed) && lerp_node(node, g_frames.load(std::memory_order_relaxed), v, out)) {
        std::memcpy(reinterpret_cast<void *>(m), out, 6 * sizeof(float));
        std::memcpy(reinterpret_cast<void *>(col), out + 6, 4 * sizeof(float));
        g_orig[i](c);
        // Put the original values back, but only where the memory still holds what was written above: the draw itself, or the 30 Hz
        // tick thread, may have written a new value meanwhile, and restoring the old one would undo it. In place on the guest words (a
        // host scratch buffer would not be seen by the draw, which reads them through guest addresses).
        uint32_t wrote[10], orig[10];
        std::memcpy(wrote, out, sizeof(wrote));
        std::memcpy(orig, v, sizeof(orig));
        restore_unchanged(reinterpret_cast<uint32_t *>(m), wrote, orig, 6);
        restore_unchanged(reinterpret_cast<uint32_t *>(col), wrote + 6, orig + 6, 4);
        return;
    }
    g_orig[i](c);
}

template <int I>
void wrap(::Ctx *c) {
    if constexpr (I == kFrame) {
        g_frames.fetch_add(1, std::memory_order_relaxed);
        g_orig[I](c);
    } else {
        draw50(c, I);
    }
}
template <int... Is>
constexpr std::array<nxrt::GuestFn, sizeof...(Is)> make_wraps(std::integer_sequence<int, Is...>) { return {&wrap<Is>...}; }
constexpr auto kWraps = make_wraps(std::make_integer_sequence<int, kN>{});

}  // namespace

void toggle_lerp() {
    if (!g_live.load()) {
        NXLOG_I("xc1de", "ui lerp: F10 does nothing: not armed ([xc1de] ui_lerp off, fps 60 or below, or another build of main)");
        return;
    }
    const bool off = !g_ab_off.load();
    g_ab_off.store(off);
    NXLOG_I("xc1de", "ui lerp: F10 -> %s", off ? "OFF" : "ON");
}

void install(uint64_t main_base) {
    // On by default, and only armed with [xc1de] fps above 60: at 30 and 60 fps every tick is drawn as it is, so there is nothing to
    // interpolate and the wrappers would only cost time.
    if (!nxrt::config_get_bool("xc1de", "ui_lerp", true) || nxrt::config_get_int("xc1de", "fps", 0) <= 60) return;
    g_lerp_snap = static_cast<float>(nxrt::config_get_double("xc1de", "ui_lerp_snap", 0.25));
    std::thread([main_base] {
        if (!xc1de_framerate::wait_for_build(main_base)) {
            NXLOG_W("xc1de", "ui lerp: not armed (main is not the XC1 DE NS2 build these addresses were found in)");
            return;
        }
        for (int i = 0; i < kN; ++i) {
            g_orig[i] = nxrt::fn_lookup(main_base + kTargets[i].off);
            if (!g_orig[i]) {
                NXLOG_W("xc1de", "ui lerp: main+0x%llx (%s) is not a lifted function; not armed", static_cast<unsigned long long>(kTargets[i].off),
                        kTargets[i].name);
                return;
            }
        }
        for (int i = 0; i < kN; ++i) nxrt::fn_register(main_base + kTargets[i].off, kWraps[i]);
        g_live.store(true);
        NXLOG_I("xc1de", "ui lerp: on (snap over %.3f); UI draws interpolated between 30 Hz ticks",
                static_cast<double>(g_lerp_snap));
    }).detach();
}

}  // namespace xc1de_ui_lerp
