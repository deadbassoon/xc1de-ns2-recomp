// SPDX-License-Identifier: GPL-3.0-or-later
// The hotkeys of XC1 DE NS2: F12 screenshots (any time), F4 (destination picker) and F9 / Ctrl+F11 (frame trace). Polled by the
// live input source (input.cpp) while it runs; the state that used to be LiveInput's members lives here. Moved out of
// xc1de_boot.cpp.
#include "features/debug_keys.h"

#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "nxrt/config.h"
#include "nxrt/gfx.h"
#include "nxrt/log.h"
#include "nxrt/nvn_backend.h"
#include "nxrt/play.h"

#include "common.h"
#include "features/ui_lerp.h"

namespace {

using xc1de::key_down;
using xc1de::key_tapped;

nxrt::gfx::Renderer *g_renderer = nullptr;   // for the F12 screenshot hotkey

// F12's state (LiveInput's members before the split; there is one live source)
unsigned shots = 0;
int f12_left = 0;              // frames still to write from one F12 press (NXRT_SHOT_BURST)
std::vector<uint8_t> shot_raw_buf;     // NXRT_SHOT_RAW: the last captured frame, RGBA
uint32_t shot_raw_w = 0, shot_raw_h = 0;
bool shot_raw_have = false;
unsigned shot_raw_idx = 0;
bool f12_was_down = false;
bool f11_was_down = false;

// Half resolution, raw RGBA, header of two uint32 (w, h): a burst that comes out in order and consecutive.
void write_raw_frame() {
    if (shot_raw_w < 2 || shot_raw_h < 2) return;
    // The capture fills the vector and the dimensions together; anything else means a frame was skipped and the two no
    // longer describe each other. Reading it without this check faulted at once (2026-11-21).
    const size_t want = static_cast<size_t>(shot_raw_w) * shot_raw_h * 4;
    if (shot_raw_buf.size() != want) {
        static bool said = false;
        if (!said) {
            said = true;
            NXLOG_E("input", "raw burst: buffer %zu bytes, but %ux%u needs %zu: skipped", shot_raw_buf.size(), shot_raw_w, shot_raw_h, want);
        }
        return;
    }
    const uint32_t w = shot_raw_w / 2, h = shot_raw_h / 2;
    std::vector<uint8_t> half(static_cast<size_t>(w) * h * 4);
    for (uint32_t y = 0; y < h; ++y) {
        const uint8_t* r0 = shot_raw_buf.data() + static_cast<size_t>(2 * y) * shot_raw_w * 4;
        const uint8_t* r1 = r0 + static_cast<size_t>(shot_raw_w) * 4;
        uint8_t* o = half.data() + static_cast<size_t>(y) * w * 4;
        for (uint32_t x = 0; x < w; ++x)
            for (int c = 0; c < 4; ++c)
                o[x * 4 + c] = static_cast<uint8_t>((r0[static_cast<size_t>(2 * x) * 4 + c] + r0[static_cast<size_t>(2 * x + 1) * 4 + c] +
                                                     r1[static_cast<size_t>(2 * x) * 4 + c] + r1[static_cast<size_t>(2 * x + 1) * 4 + c]) / 4);
    }
    CreateDirectoryA("shots_raw", nullptr);
    char path[64];
    std::snprintf(path, sizeof path, "shots_raw\\frame_%04u.bin", shot_raw_idx++);
    if (FILE* f = std::fopen(path, "wb")) {
        const uint32_t head[2] = {w, h};
        std::fwrite(head, sizeof head, 1, f);
        std::fwrite(half.data(), 1, half.size(), f);
        std::fclose(f);
    }
}

}  // namespace

namespace xc1de_debug_keys {

void install(nxrt::gfx::Renderer *renderer) { g_renderer = renderer; }

void poll(bool focused) {
    if (focused) {
        // F12: write the next presented frame as shots_manual/shot_NNNN.png (RGBA8). Works any time, also mid-cutscene.
        // NXRT_SHOT_BURST=N makes one press take the next N frames: a flicker that lasts a few frames cannot be caught by
        // hand, and a run of consecutive PNGs shows whether a part vanishes, moves or tears.
        static const int shot_burst = [] {
            const char* s = std::getenv("NXRT_SHOT_BURST");
            const int n = s ? std::atoi(s) : 1;
            return n > 0 ? n : 1;
        }();
        // NXRT_SHOT_RAW=1: the burst writes half-resolution raw RGBA instead of PNG. A 1440p PNG takes 200-300 ms to encode
        // and the capture is one slot, so at 60 fps only every tenth frame of a burst survives; raw frames come out in order
        // and consecutive, which is what a flicker that alternates per frame needs.
        static const bool shot_raw = std::getenv("NXRT_SHOT_RAW") != nullptr;
        const bool f12 = key_down(VK_F12) || key_tapped(VK_F12);
        if (f12 && !f12_was_down) {
            f12_left = shot_burst;
            shot_raw_have = false;
            shot_raw_idx = 0;
            NXLOG_I("input", "F12: %d frame(s) into %s", shot_burst, shot_raw ? "shots_raw" : "shots_manual");
        }
        f12_was_down = f12;
        static bool f4_was_down = false;
        const bool f4 = key_down(VK_F4) || key_tapped(VK_F4);
        if (f4 && !f4_was_down) nxrt::play::toggle_picker();
        f4_was_down = f4;
        // Debugging hotkeys (F10, F9 / Ctrl+F11 below) only in debug mode ([debug] enabled, the launcher's "Debug mode").
        static const bool debug_mode = nxrt::config_debug_enabled();
        static bool f10_was_down = false;
        const bool f10 = debug_mode && (key_down(VK_F10) || key_tapped(VK_F10));
        if (f10 && !f10_was_down) xc1de_ui_lerp::toggle_lerp();   // UI interpolation A/B (carried)
        f10_was_down = f10;
        if (shot_raw) {
            if (f12_left > 0 && shot_raw_have) {
                write_raw_frame();     // the buffer filled at the end of the previous frame
                --f12_left;
            }
            if (f12_left > 0 && g_renderer) {
                g_renderer->capture_next_frame(&shot_raw_buf, &shot_raw_w, &shot_raw_h);
                shot_raw_have = true;
                if (f12_left == 1) NXLOG_I("input", "F12: %d raw frame(s) written", shot_raw_idx);
            }
        } else if (f12_left > 0 && g_renderer) {
            char path[64];
            std::snprintf(path, sizeof path, "shots_manual\\shot_%04u.png", ++shots);
            CreateDirectoryA("shots_manual", nullptr);
            g_renderer->request_screenshot(path);
            if (--f12_left == 0) NXLOG_I("input", "F12: %u screenshots written", shots);
        }
        // F9 or Ctrl+F11: trace the next presented frame (plain F11 is fullscreen toggle in play mode).
        const bool trace_key = debug_mode && ((key_down(VK_F9) || key_tapped(VK_F9)) || (key_down(VK_CONTROL) && (key_down(VK_F11) || key_tapped(VK_F11))));
        if (trace_key && !f11_was_down) {
            static const int trace_span = static_cast<int>(nxrt::config_get_int("nvn", "trace_span", 0));   // the key the runtime reads for the span's snapshot names
            if (trace_span > 0) {
                nxrt::nvn::backend_trace_frames(trace_span);
                NXLOG_I("input", "F9/Ctrl+F11: tracing the next %d frames", trace_span);
            } else {
                nxrt::nvn::backend_trace_next_frame();
                NXLOG_I("input", "F9/Ctrl+F11: tracing the next frame (render targets -> trace_t<id>_<fmt>.png here)");
            }
        }
        f11_was_down = trace_key;
    } else if (key_down(VK_F12) || (key_down(VK_F9) && nxrt::config_debug_enabled())) {
        // a hotkey is held but the window does not have the focus: say so once, so a session log can tell it apart from
        // "the hotkey is broken"
        static bool said = false;
        if (!said) {
            said = true;
            NXLOG_I("input", "hotkey seen, but the game window is not the foreground window: click the window first");
        }
    }
}

}  // namespace xc1de_debug_keys
