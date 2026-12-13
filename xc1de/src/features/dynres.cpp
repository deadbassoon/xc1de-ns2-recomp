// SPDX-License-Identifier: GPL-3.0-or-later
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
// the original. Once the switch is set the update stops calling the meter; when the renderer is re-created the constructor
// (main+0x65c280) zeroes the switch, the update calls the meter again, and the wrapper sets it again. The game's "force lowest rung"
// flag (renderer+0x3944) still wins in the apply function; that is the game's own request for a scene and stays alone.
// [xc1de] dynamic_res: auto (default) holds the top rung unless [upscale] render_quality is `console`; off always holds it;
// console leaves the game's ladder alone. [xc1de] trace_dynres (debug) logs each level change.
#include "features/dynres.h"

#include <cctype>
#include <cstring>
#include <string>
#include <thread>

#include "nxrt/config.h"
#include "nxrt/dispatch.h"
#include "nxrt/log.h"
#include "nxrt/memory.h"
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

nxrt::GuestFn g_orig = nullptr;
uint64_t g_main = 0;
bool g_hold = false;
bool g_trace = false;

template <typename T>
bool rd(uint64_t a, T *out) {
    if (!nxrt::mem::is_mapped(a, sizeof(T))) return false;
    std::memcpy(out, reinterpret_cast<const void *>(a), sizeof(T));
    return true;
}

void wrap_meter(::Ctx *c) {
    uint64_t renderer = 0, d = 0;
    const bool have = rd(g_main + kRendererPtr, &renderer) && renderer && rd(renderer + kCtlOffset, &d) && d &&
                      nxrt::mem::is_mapped(d, kCtlSize);
    if (have && g_hold) {
        *reinterpret_cast<int32_t *>(d + kLevelOffset) = 0;
        *reinterpret_cast<uint8_t *>(d + kFixedOffset) = 1;
    }
    if (g_orig) g_orig(c);
    if (!g_trace || !have) return;
    static int32_t last = -1000;
    static bool said_force = false;
    int32_t lvl = 0;
    if (!rd(d + kLevelOffset, &lvl)) return;
    if (lvl != last) {
        NXLOG_I("xc1de", "dynres: level %d -> %d (fixed %u, hold %s)", last, lvl, static_cast<unsigned>(*reinterpret_cast<uint8_t *>(d + kFixedOffset)),
                g_hold ? "on" : "off");
        last = lvl;
    }
    uint8_t force = 0;
    if (!said_force && rd(renderer + kForceLowestOffset, &force) && force) {
        said_force = true;
        NXLOG_I("xc1de", "dynres: the game's force-lowest flag (renderer+0x3944) is set (%u)", static_cast<unsigned>(force));
    }
}

}  // namespace

void install(uint64_t main_base) {
    std::string mode = nxrt::config_get_str("xc1de", "dynamic_res", "auto");
    for (char &ch : mode) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    bool hold = false;
    if (mode == "off") {
        hold = true;
    } else if (mode == "auto" || mode.empty()) {
        // The runtime's ladder lock (any render_quality but console; an unset one follows [upscale] lock_render_size, default on).
        std::string rq = nxrt::config_get_str("upscale", "render_quality", "");
        for (char &ch : rq) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        hold = rq.empty() ? nxrt::config_get_bool("upscale", "lock_render_size", true) : rq != "console";
    } else if (mode != "console") {
        NXLOG_W("xc1de", "dynres: [xc1de] dynamic_res = %s is not 'auto', 'off' or 'console': treated as console", mode.c_str());
    }
    const bool trace = nxrt::config_get_bool("xc1de", "trace_dynres", false);
    if (!hold && !trace) return;
    g_main = main_base;
    std::thread([main_base, hold, trace] {
        if (!xc1de_framerate::wait_for_build(main_base)) {
            NXLOG_W("xc1de", "dynres: not armed (main is not the XC1 DE NS2 build these addresses were found in)");
            return;
        }
        g_orig = nxrt::fn_lookup(main_base + kFnMeter);
        if (!g_orig) {
            NXLOG_W("xc1de", "dynres: main+0x9790d0 is not a lifted function; not armed");
            return;
        }
        g_hold = hold;
        g_trace = trace;
        nxrt::fn_register(main_base + kFnMeter, wrap_meter);
        NXLOG_I("xc1de", "dynres: load meter main+0x9790d0 hooked; top rung %s%s", hold ? "held" : "left to the game",
                trace ? " (tracing level changes)" : "");
    }).detach();
}

}  // namespace xc1de_dynres
