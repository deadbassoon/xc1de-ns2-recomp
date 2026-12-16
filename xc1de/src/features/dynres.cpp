// SPDX-License-Identifier: GPL-3.0-or-later
// RE notes for this area (addresses, layouts, what is known and open): docs/re/framerate.md
// The game's dynamic-resolution controller, held at its top rung (issue 0035).
//
// The controller D is a 0x48-byte object at [renderer+0x9d8], renderer = [main+0xc0fd10]. Its update (main+0x65c520, once a frame,
// a direct call from main+0x67806c) measures a load % (the meter, main+0x9790d0) and steps the level (D+0x38, 0 = top) down after 3
// frames at 84 % or more. On PC the meter's timer is the runtime's replay-thread clock against a 120 fps budget, so it steps down at
// random, and with the runtime's ladder lock the lower rungs buy nothing; the only relief is rung 4 (960x540), which the lock cannot
// hold. The result is a 1 Hz swing. The controller has a "fixed level" switch the game itself never sets: byte D+0x44 = 1 makes the
// update skip the measuring and apply level D+0x38 (clamped 0..4).
// The update is a direct call (no hook point without a re-lift), but the meter is a device vtable call (slot +0x108), so the wrapper
// sits on the meter: it sets the two fields before the update reads them (main+0x65c538 meter, then 0x65c574 the switch) and runs
// the original. Its callers: the update (until the switch is set) and a debug text (main+0x9a83f4); main+0x979120 / 0x979138 are calls the
// meter makes itself (framerate.cpp). The wrapper writes only when a field differs and keeps the controller pointer cached, with no
// mapped-memory query on the hot path. When the renderer is re-created the constructor
// (main+0x65c280) zeroes the switch and the next meter call sets it again. The game's "force lowest rung"
// flag (renderer+0x3944) still wins in the apply function; that is the game's own request for a scene and stays alone.
// [xc1de] dynamic_res: auto (default) holds the top rung exactly when the runtime locks the ladder (render_quality_locks_ladder); off always holds it;
// console leaves the game's ladder alone. [xc1de] trace_dynres (debug) logs each level change.
#include "features/dynres.h"

#include <atomic>
#include <cctype>
#include <cstring>
#include <string>
#include <thread>

#include "nxrt/config.h"
#include "nxrt/dispatch.h"
#include "nxrt/gfx_tuning.h"
#include "nxrt/log.h"
#include "nxrt/memory.h"
#include "nxrt/render_quality.h"
#include "nxrt/runtime.h"

#include "features/framerate.h"

namespace xc1de_dynres {
namespace {

constexpr uint64_t kFnMeter = 0x9790d0;
constexpr uint64_t kRendererPtr = 0xc0fd10;     // pointer to the renderer
constexpr uint64_t kCtlOffset = 0x9d8;          // renderer + this: pointer to D
constexpr uint64_t kForceLowestOffset = 0x3944; // renderer + this: the game's "force lowest rung" flag
constexpr uint64_t kLevelOffset = 0x38;         // D: int level, 0 = top
constexpr uint64_t kFixedOffset = 0x44;         // D: byte, 1 = fixed level
constexpr uint64_t kCtlSize = 0x48;


enum class Mode { console, off, automatic };
nxrt::GuestFn g_orig = nullptr;
uint64_t g_main = 0;
Mode g_mode = Mode::console;
bool g_trace = false;
std::atomic<int> g_hold{-1};   // -1 not decided yet, 0 / 1 after the first meter call

// The hold decision. `auto` follows the runtime's ladder lock (nxrt::render_quality_locks_ladder, the rule RT's ladder_lock_active
// uses). Decided at the first meter call, on the game thread, when the game module has set game_handles_render_quality.
bool decide_hold() {
    if (g_mode == Mode::off) return true;
    if (g_mode == Mode::console) return false;
    return nxrt::render_quality_locks_ladder(nxrt::config_get_str("upscale", "render_quality", "").c_str(),
                                             nxrt::config_get_bool("upscale", "lock_render_size", true),
                                             nxrt::gfx::tuning().game_handles_render_quality.load(std::memory_order_relaxed));
}

template <typename T>
T ld(uint64_t a) {
    T v;
    std::memcpy(&v, reinterpret_cast<const void *>(a), sizeof(T));
    return v;
}

// The controller of the current renderer, or 0. Hot path: two plain loads against the cached pair; the mapped checks run only when
// the renderer or the controller pointer changes.
uint64_t controller(uint64_t *renderer_out) {
    thread_local uint64_t c_renderer = 0, c_ctl = 0;
    const uint64_t renderer = ld<uint64_t>(g_main + kRendererPtr);   // main's image: always mapped once the build is recognised
    *renderer_out = renderer;
    if (!renderer) return 0;
    if (renderer == c_renderer) {
        const uint64_t d = ld<uint64_t>(renderer + kCtlOffset);
        if (d == c_ctl) return d;
    }
    c_renderer = 0;
    c_ctl = 0;
    if (!nxrt::mem::is_mapped(renderer + kCtlOffset, 8)) return 0;
    const uint64_t d = ld<uint64_t>(renderer + kCtlOffset);
    if (!d || !nxrt::mem::is_mapped(d, kCtlSize) || !nxrt::mem::is_mapped(renderer + kForceLowestOffset, 1)) return 0;
    c_renderer = renderer;
    c_ctl = d;
    return d;
}

void wrap_meter(::Ctx *c) {
    int hold = g_hold.load(std::memory_order_relaxed);
    if (hold < 0) {
        hold = decide_hold() ? 1 : 0;
        g_hold.store(hold, std::memory_order_relaxed);
        NXLOG_I("xc1de", "dynres: top rung %s", hold ? "held" : "left to the game");
    }
    uint64_t renderer = 0;
    const uint64_t d = (hold || g_trace) ? controller(&renderer) : 0;
    if (d && hold) {
        if (ld<uint8_t>(d + kFixedOffset) != 1) *reinterpret_cast<uint8_t *>(d + kFixedOffset) = 1;
        if (ld<int32_t>(d + kLevelOffset) != 0) *reinterpret_cast<int32_t *>(d + kLevelOffset) = 0;
    }
    if (g_orig) g_orig(c);
    if (!g_trace || !d) return;
    static int32_t last = -1000;
    static bool said_force = false;
    const int32_t lvl = ld<int32_t>(d + kLevelOffset);
    if (lvl != last) {
        NXLOG_I("xc1de", "dynres: level %d -> %d (fixed %u, hold %s)", last, lvl, static_cast<unsigned>(ld<uint8_t>(d + kFixedOffset)),
                hold ? "on" : "off");
        last = lvl;
    }
    if (!said_force && ld<uint8_t>(renderer + kForceLowestOffset)) {
        said_force = true;
        NXLOG_I("xc1de", "dynres: the game's force-lowest flag (renderer+0x3944) is set");
    }
}

}  // namespace

void install(uint64_t main_base) {
    std::string mode = nxrt::config_get_str("xc1de", "dynamic_res", "auto");
    for (char &ch : mode) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    if (mode == "off") {
        g_mode = Mode::off;
    } else if (mode == "auto" || mode.empty()) {
        g_mode = Mode::automatic;
    } else if (mode != "console") {
        NXLOG_W("xc1de", "dynres: [xc1de] dynamic_res = %s is not 'auto', 'off' or 'console': treated as console", mode.c_str());
    }
    g_trace = nxrt::config_get_bool("xc1de", "trace_dynres", false);
    if (g_mode == Mode::console && !g_trace) return;
    g_main = main_base;
    std::thread([main_base, mode] {
        if (!xc1de_framerate::wait_for_build(main_base)) {
            NXLOG_W("xc1de", "dynres: not armed (main is not the XC1 DE NS2 build these addresses were found in)");
            return;
        }
        g_orig = nxrt::fn_lookup(main_base + kFnMeter);
        if (!g_orig) {
            NXLOG_W("xc1de", "dynres: main+0x9790d0 is not a lifted function; not armed");
            return;
        }
        nxrt::fn_register(main_base + kFnMeter, wrap_meter);
        NXLOG_I("xc1de", "dynres: load meter main+0x9790d0 hooked (%s%s)", mode.c_str(), g_trace ? ", tracing level changes" : "");
    }).detach();
}

}  // namespace xc1de_dynres
