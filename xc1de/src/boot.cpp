// SPDX-License-Identifier: GPL-3.0-or-later
// xc1de_boot: the first real runtime harness for Xenoblade Chronicles: Definitive Edition (Switch 2 Edition).
//
// It does what the console's loader does, in the order the FEFW base documents:
//   1. map the four NSOs (rtld, main, subsdk0, sdk) at the bases the lifter baked into the generated code,
//   2. register the lifted module tables with the runtime (each library carries the ABI version it was built with),
//   3. link: the runtime's linker ([boot] link = host) or the game's own rtld (link = rtld),
//   4. adopt the host main thread as the guest main thread,
//   5. enter rtld at offset 0 with x0 = 0, x1 = the main thread handle.
//
// Graphics is off in this build ([boot] nvn = 0): the goal is the first SVC / host_import, not a frame.
//
//   xc1de_boot --exefs DIR [--link host|rtld] [--max-seconds N] [--log FILE]
//
// The features live in features/, one module each with an install() this file calls: input (controls, live input,
// XC1DE_PRESS / XC1DE_ROUTE), debug_keys (F-keys), gfx_ns2 (graphics options), shader_prepare, fx_arena (effect arena),
// framerate (fps above 60 and its load guard), ui_lerp (UI interpolation), film_slot (film picture slot). Code shared
// between them goes into common.h.
#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>

#include "nxrt/config.h"
#include "nxrt/dispatch.h"
#include "nxrt/frame_limiter.h"
#include "nxrt/gfx.h"
#include "nxrt/gfx_tuning.h"
#include "nxrt/hooks.h"
#include "nxrt/kernel.h"
#include "nxrt/log.h"
#include "nxrt/memory.h"
#include "nxrt/module.h"
#include "nxrt/nvn.h"
#include "nxrt/nvn_backend.h"
#include "nxrt/nxmodule.h"
#include "nxrt/platform.h"
#include "nxrt/play.h"
#include "nxrt/runtime.h"
#include "nxrt/svc.h"

#include "features/debug_keys.h"
#include "features/film_slot.h"
#include "features/dynres.h"
#include "features/main_spin.h"
#include "features/framerate.h"
#include "features/fx_arena.h"
#include "features/mem_partitions.h"
#include "features/grass_cull.h"
#include "features/grass_draw.h"
#include "features/grass_place.h"
#include "features/pose_blend.h"
#include "features/gfx_ns2.h"
#include "features/input.h"
#include "features/prompts.h"
#include "features/shader_prepare.h"
#include "features/ui_lerp.h"
#include "xc1dens2/xc1dens2_game.h"
#include "xc1de_modules.h"

#include "play_types.h"

static const nxrt::game::Info& xc1de_game_info() {
    static const nxrt::game::Info info = [] {
        nxrt::game::Info g = nxrt::games::xc1dens2::core_info();
        g.play_defaults = &xc1de_input::play_defaults();
        g.play = &xc1de_gfx::game_play_table();   // the F1 Graphics tab's game options only (features/gfx_ns2.cpp section 2)
        return g;
    }();
    return info;
}

// The build the log reports. Both build paths fill this in: tools\build\build-boot.ps1 and xc1de\release\CMakeLists.txt
// run `git describe --tags --always --dirty`, so a player's log says which build ran (tag, commit, and whether the
// tree was dirty) instead of a literal that goes stale the moment a release ships.
#ifndef XC1DE_BUILD_STAMP
#define XC1DE_BUILD_STAMP "dev"
#endif

extern "C" {
void xc1de_opus301_install();    // opus301.cpp: hardware Opus -> the sdk's software OpusDecoder (HANDOVER 90)
void xc1de_audio301_install();   // audio301.cpp: nn::audio OutputStream -> the runtime's audio sink (HANDOVER 90)
#ifndef XC1DE_RT_DLL
// The lifted modules live in the player's exe, not in this DLL: see xc1de_modules.h.
extern const NxModule nxmod_main, nxmod_sdk, nxmod_subsdk0, nxmod_rtld;
extern const uint32_t nxmod_main_abi, nxmod_sdk_abi, nxmod_subsdk0_abi, nxmod_rtld_abi;
#ifdef XC1DE_MODULES_7
// The retail 3.0.1 ExeFS carries three more modules (HANDOVER 89): subsdk1 (42 MB, mostly a 34 MB data segment), subsdk2
// (18 MB rodata) and subsdk3. They are linked only when the build passes -Defines XC1DE_MODULES_7, so the dev/playable exe
// (4 modules) keeps building from the same source.
extern const NxModule nxmod_subsdk1, nxmod_subsdk2, nxmod_subsdk3;
extern const uint32_t nxmod_subsdk1_abi, nxmod_subsdk2_abi, nxmod_subsdk3_abi;
#endif
#endif  // XC1DE_RT_DLL
}

namespace {

static uint32_t g_main_handle = 0;   // set after main_thread_adopt; the SDK boot-parameter hook needs it

// Launch diagnostics and the [nvn] defaults, applied on every build of main before anything else is armed. They used to sit in
// the XC2 port's frame-rate code, which never ran on XC1 DE NS2, so XC1 DE NS2 ran without them (mirror_capture off, snapshots on, no
// present lead). With them, a 120 fps run on a 24 GB card went from 72-100 to ~111 fps mean (1% low ~40 -> ~75) on 2026-12-09.
static void apply_launch_defaults() {
    // [nvn] present_ahead (HANDOVER 61): the guest used to be kept from leading the replay because it rewrote data the GPU was
    // still reading (torn / scrambled parts of the picture). [nvn] mirror_capture gives every submission the buffer bytes of its own
    // submit call and the GPU no longer reads guest memory live, so the guest may lead by one frame: replay and game overlap, which
    // is what holds 60 fps. The capture needs whole-pool copies in video memory, so all three are "auto": the runtime turns the
    // capture on when the copies' budget can hold them (a 16 GB card, not a 12 GB one, an APU or a Steam Deck), and then leads by one
    // frame without A7's per-draw instance snapshots; otherwise all stays as it was (no lead, snapshots on). Settings the player made win.
    // A stamp the log can be checked against: with two ways to build the runtime (this exe or the package's xc1de_rt.dll),
    // "which binary ran" decided several tests on 2026-11-21. XC1DE_BUILD_STAMP is the tag and commit the build came from
    // (see the top of this file); the media model below still needs its own bump whenever film/decode changes.
    NXLOG_I("xc1de", "build stamp: %s media (end of stream is a separate output; the placeholder track ends with the picture)",
            XC1DE_BUILD_STAMP);
    // The NXRT_* switches this run got, one line, so a log says which launch chain produced it. 2026-11-26: a dev
    // profile that had lost NXRT_NVN_EARLYZ_FS=auto looked like a rendering regression in the code, and nothing in the
    // log said the switch was missing. Paths are left out: they say nothing about behaviour, and one under the user's folder
    // carries their account name into logs that get posted in public issues. Besides the known path keys, any value that looks
    // like a path (a drive letter, a slash or a backslash) is skipped, so a new path switch stays out without being listed here.
    {
        std::string switches;
        if (LPCH block = ::GetEnvironmentStringsA()) {
            for (const char* e = block; *e; e += std::strlen(e) + 1) {
                if (std::strncmp(e, "NXRT_", 5) != 0) continue;
                const char* eq = std::strchr(e, '=');
                if (!eq) continue;
                const std::string key(e, static_cast<std::size_t>(eq - e));
                const char* v = eq + 1;
                const bool pathlike = (std::isalpha(static_cast<unsigned char>(v[0])) && v[1] == ':') || std::strchr(v, '\\') ||
                                      std::strchr(v, '/');
                if (pathlike || key == "NXRT_NVN_SHADER_CACHE" || key == "NXRT_FS_ROMFS" || key == "NXRT_FS_SAVE_DIR" ||
                    key == "NXRT_AOC_DIR" || key == "NXRT_NVN_DUMP_MISSING" || key == "NXRT_INI" ||
                    key == "NXRT_DLSS_HOT_FILE" || key == "NXRT_NVN_SKIP_FS_FILE" || key == "NXRT_NVN_HOT_STATE_FILE")
                    continue;   // paths
                if (!switches.empty()) switches += ' ';
                switches += e;
            }
            ::FreeEnvironmentStringsA(block);
        }
        NXLOG_I("xc1de", "launch switches: %s", switches.empty() ? "(none)" : switches.c_str());
    }
    if (!nxrt::config_has("nvn", "mirror_capture")) nxrt::config_set("nvn", "mirror_capture", "auto");
    if (!nxrt::config_has("nvn", "snapshot_instances")) nxrt::config_set("nvn", "snapshot_instances", "auto");
    if (!nxrt::config_has("nvn", "present_ahead")) nxrt::config_set("nvn", "present_ahead", "auto");
    // The effects' particle updates (vertex shaders writing storage) stay in the capture's copy: written back, their whole ranges
    // went over the CPU's next-frame words and the waterfall mist blinked (nvn_replay.cpp, [nvn] mirror_gfx_storage_writeback).
    if (!nxrt::config_has("nvn", "mirror_gfx_storage_writeback")) nxrt::config_set("nvn", "mirror_gfx_storage_writeback", "0");
    // ...except the draw-once gate (vs 1c5c6103b8077dba writes 100000.0f into its 16 B; the save-slot pictures and the DLC movies): the
    // game must see the GPU's set and its resets must reach the GPU in submission order, so it is written back with the in-flight
    // exclusion like a compute write. Without it the save-slot pictures stay black or stale (issue 0011).
    if (!nxrt::config_has("nvn", "mirror_gfx_wb_shaders")) nxrt::config_set("nvn", "mirror_gfx_wb_shaders", "1c5c6103b8077dba");
    if (!nxrt::config_has("nvn", "early_fragment_tests")) nxrt::config_set("nvn", "early_fragment_tests", "early");
    NXLOG_I("xc1de", "present_ahead = %s (auto = 1 while [nvn] mirror_capture is on, else 0; [nvn] present_ahead overrides this default)",
            nxrt::config_get_str("nvn", "present_ahead", "").c_str());
}

// Module bases, filled from the table the exe hands over. File scope because the hook callbacks below are plain
// function pointers and cannot capture anything.
static uint64_t g_sdk_base = 0, g_rtld_base = 0;

// The module table: the exe owns it (it links the lifted libraries) and the DLL is handed it, so a small range
// wrapper lets the loop below read the same in both builds.
struct ModuleTable {
    const ModEntry *first;
    int count;
    const ModEntry *begin() const { return first; }
    const ModEntry *end() const { return first + count; }
};

#ifdef XC1DE_RT_DLL
static const ModEntry *g_modules = nullptr;
static int g_module_count = 0;
extern "C" __declspec(dllexport) void xc1de_rt_set_modules(const ModEntry *mods, int count) {
    g_modules = mods;
    g_module_count = count;
}
static ModuleTable module_table() { return ModuleTable{g_modules, g_module_count}; }
#else
// The console loader's order: rtld first (it is the entry), then main, the subsdks, sdk.
#ifdef XC1DE_MODULES_7
const ModEntry kModules[] = {
    {"rtld", &nxmod_rtld, &nxmod_rtld_abi},
    {"main", &nxmod_main, &nxmod_main_abi},
    {"subsdk0", &nxmod_subsdk0, &nxmod_subsdk0_abi},
    {"subsdk1", &nxmod_subsdk1, &nxmod_subsdk1_abi},
    {"subsdk2", &nxmod_subsdk2, &nxmod_subsdk2_abi},
    {"subsdk3", &nxmod_subsdk3, &nxmod_subsdk3_abi},
    {"sdk", &nxmod_sdk, &nxmod_sdk_abi},
};
#else
const ModEntry kModules[] = {
    {"rtld", &nxmod_rtld, &nxmod_rtld_abi},
    {"main", &nxmod_main, &nxmod_main_abi},
    {"subsdk0", &nxmod_subsdk0, &nxmod_subsdk0_abi},
    {"sdk", &nxmod_sdk, &nxmod_sdk_abi},
};
#endif
static ModuleTable module_table() { return ModuleTable{kModules, int(sizeof(kModules) / sizeof(kModules[0]))}; }
#endif  // XC1DE_RT_DLL

[[noreturn]] void die(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    std::vfprintf(stderr, fmt, ap);
    std::fputc('\n', stderr);
    va_end(ap);
    nxrt::log_flush();
    // A start-up failure must not run teardown. By the time die() is reachable the NVN back end is up and the shader
    // preload has six threads running, and their static destructors abort() inside std::exit - so the process died with
    // 0xC0000409 instead of 2 and the line above was the only clue (issue #122: setup reported "prefill crashed
    // (0xC0000409)" and the real reason, "module file not found: <exefs>\\rtld", sat on a stderr the setup discarded).
    std::_Exit(2);
}

bool file_exists(const std::string &p) {
    const DWORD a = GetFileAttributesA(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

}  // namespace

static int32_t g_boot_win_w = 0;
static int32_t g_boot_win_h = 0;

// The release split (upstream's fefw_rt.dll / fefw_stub.cpp): the runtime and this boot code live in a DLL and
// the player's exe only hands it the process. Built with XC1DE_RT_DLL the entry is exported under a C name so the
// stub can find it; without the define this is still the exe entry it always was.
#ifdef XC1DE_RT_DLL
// The exe half (xc1de_stub.cpp) carries the lifted game code and this DLL carries the runtime, so a pair from two builds
// crashes inside the guest with a break and no explanation (issue #71: a v0.2.7-10-g8105737-dirty exe beside a newer
// xc1de_rt.dll). Both are compiled with the same XC1DE_BUILD_STAMP, so the stub can compare them exactly and refuse.
extern "C" __declspec(dllexport) const char* xc1de_rt_build_stamp() { return XC1DE_BUILD_STAMP; }

extern "C" __declspec(dllexport) int xc1de_rt_main(int argc, char **argv) {
#else
int main(int argc, char **argv) {
#endif
    std::string exefs;
    std::string link = "host";
    std::string entry_mode = "rtld";
    std::string programs_file;
    bool prepare_only = false;
    bool force_prepare = false;
    uint64_t addr_override = 0;
    const char *logp = "xc1de_boot.log";
    for (int i = 1; i < argc; i++) {
        auto arg = [&](const char *n) { return !std::strcmp(argv[i], n) && i + 1 < argc; };
        if (arg("--exefs")) exefs = argv[++i];
        else if (arg("--link")) link = argv[++i];
        else if (arg("--log")) logp = argv[++i];
        else if (arg("--gfx")) ++i;   // parsed again below (window | headless)
        else if (arg("--entry")) entry_mode = argv[++i];
        else if (arg("--addr")) addr_override = std::strtoull(argv[++i], nullptr, 0);
        else if (!std::strcmp(argv[i], "--prepare-shaders")) prepare_only = true;
        else if (!std::strcmp(argv[i], "--force-prepare")) force_prepare = true;
        else if (arg("--programs")) programs_file = argv[++i];
        else die("usage: xc1de_boot --exefs DIR [--link host|rtld] [--gfx window|headless] [--prepare-shaders] [--log FILE]");
    }
    if (!prepare_only && exefs.empty()) die("--exefs is required: point it at the ExeFS you dumped from your own copy");
    if (!exefs.empty() && exefs.back() == '\\') exefs.pop_back();

    // The game boundary: the core facts plus the factory bindings above, so play mode's binding engine has something to
    // apply. Before nxrt::init reads the title facts.
    nxrt::game::set_current(&xc1de_game_info());

    nxrt::InitOptions opt;
    opt.log_path = logp;
    if (!nxrt::init(opt)) die("runtime start-up failed (address-space layout)");
    // [nvn] defaults and launch diagnostics, whichever build of main this is. Before the NVN back end and the shader prepare:
    // some [nvn] keys are read once into function statics there (early_fragment_tests in create_module, mirror_capture_on).
    apply_launch_defaults();
    // Load play settings BEFORE creating the window, Vulkan device/renderer and NVN back end (nxrt/play.h start-up order),
    // so controls.ini's HDR, low latency, keep_aspect, ASTC quality and windowed size all take effect at boot.
    nxrt::play::load();
    const nxrt::play::DisplayConfig play_disp = nxrt::play::display();
    // ---- graphics: window (default) or headless; the NVN back end replays the game's command lists on Vulkan ----
    const char* gfxmode = "window";
    for (int i = 1; i < argc; i++)
        if (!std::strcmp(argv[i], "--gfx") && i + 1 < argc) gfxmode = argv[++i];
    const bool headless = prepare_only || !std::strcmp(gfxmode, "headless");
    std::unique_ptr<nxrt::gfx::Device> gfx_device;
    std::unique_ptr<nxrt::gfx::Renderer> gfx_renderer;
    nxrt::nvn::install();
    bool start_borderless = false;
    bool start_exclusive = false;
    uint32_t headless_w = 1280, headless_h = 720;   // without a window; [gfx] headless_size = window: window_width x window_height
    if (!headless) {
        nxrt::platform::init();
        nxrt::platform::WindowDesc wd;
        wd.title = nxrt::game::info().title;
        start_borderless = (play_disp.window_mode == "borderless");
        start_exclusive = (play_disp.window_mode == "exclusive");
        const bool start_fullscreen = start_borderless || start_exclusive;
        int win_w = static_cast<int>(nxrt::config_get_int("gfx", "window_width", 0));
        int win_h = static_cast<int>(nxrt::config_get_int("gfx", "window_height", 0));
        const char* size_src = "[gfx] window_width/height";
        if (!start_fullscreen && (win_w <= 0 || win_h <= 0) && play_disp.width >= 320 && play_disp.height >= 240) {
            win_w = play_disp.width;
            win_h = play_disp.height;
            size_src = "controls.ini";
        }
        if (start_fullscreen || win_w <= 0 || win_h <= 0) {
            win_w = ::GetSystemMetrics(SM_CXSCREEN);
            win_h = ::GetSystemMetrics(SM_CYSCREEN);
            if (win_w < 320 || win_h < 240) { win_w = 1280; win_h = 720; }   // no desktop mode to ask (session 0)
            // Cap default windowed size at 1440p preserving aspect ratio so 4K desktops stay sharp without blowing VRAM at first boot.
            if (!start_fullscreen && win_h > 1440) {
                win_w = (std::max)(320, static_cast<int>(static_cast<long long>(win_w) * 1440 / win_h));
                win_h = 1440;
            }
            size_src = "auto display";
        }
        wd.width = win_w;
        wd.height = win_h;
        g_boot_win_w = win_w;
        g_boot_win_h = win_h;
        NXLOG_I("boot", "window %dx%d (%s, %s)", win_w, win_h, play_disp.window_mode.c_str(), size_src);
        if (!nxrt::platform::create_window(wd)) die("cannot create the window");
        // Paint the window background black immediately and apply a custom local .ico (if present) for the
        // taskbar, Alt+Tab switcher and title bar before entering fullscreen and creating the swapchain.
        if (HWND hwnd = static_cast<HWND>(nxrt::platform::native_hwnd())) {
            ::SetClassLongPtrW(hwnd, GCLP_HBRBACKGROUND, reinterpret_cast<LONG_PTR>(::GetStockObject(BLACK_BRUSH)));
            const int big_cx = ::GetSystemMetrics(SM_CXICON);
            const int big_cy = ::GetSystemMetrics(SM_CYICON);
            const int sm_cx = ::GetSystemMetrics(SM_CXSMICON);
            const int sm_cy = ::GetSystemMetrics(SM_CYSMICON);
            HINSTANCE hInst = ::GetModuleHandleW(nullptr);
            HICON hBig = static_cast<HICON>(::LoadImageW(hInst, MAKEINTRESOURCEW(1), IMAGE_ICON, big_cx, big_cy, LR_DEFAULTCOLOR));
            HICON hSm = static_cast<HICON>(::LoadImageW(hInst, MAKEINTRESOURCEW(1), IMAGE_ICON, sm_cx, sm_cy, LR_DEFAULTCOLOR));
            std::string icon_src = (hBig || hSm) ? "embedded PE resource #1" : "";
            if (!hBig && !hSm) {
                static const char* kIconNames[] = {"xc1de_icon.ico", "mythra_ns2_301.ico", "mythra_icon.ico"};
                char exe_path[MAX_PATH] = {};
                std::string exe_dir;
                if (::GetModuleFileNameA(nullptr, exe_path, MAX_PATH) > 0) {
                    exe_dir = exe_path;
                    const size_t sl = exe_dir.find_last_of("\\/");
                    if (sl != std::string::npos) exe_dir.resize(sl + 1);
                    else exe_dir.clear();
                }
                for (const char* nm : kIconNames) {
                    if (file_exists(nm)) { icon_src = nm; break; }
                    if (!exe_dir.empty() && file_exists(exe_dir + nm)) { icon_src = exe_dir + nm; break; }
                }
                if (!icon_src.empty()) {
                    hBig = static_cast<HICON>(::LoadImageA(nullptr, icon_src.c_str(), IMAGE_ICON, big_cx, big_cy, LR_LOADFROMFILE));
                    hSm = static_cast<HICON>(::LoadImageA(nullptr, icon_src.c_str(), IMAGE_ICON, sm_cx, sm_cy, LR_LOADFROMFILE));
                }
            }
            if (hBig) {
                ::SendMessageW(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(hBig));
                ::SetClassLongPtrW(hwnd, GCLP_HICON, reinterpret_cast<LONG_PTR>(hBig));
            }
            if (hSm) {
                ::SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(hSm));
                ::SetClassLongPtrW(hwnd, GCLP_HICONSM, reinterpret_cast<LONG_PTR>(hSm));
            }
            if (!icon_src.empty()) {
                NXLOG_I("boot", "window icon loaded from %s", icon_src.c_str());
            }
            if (HDC hdc = ::GetDC(hwnd)) {
                RECT rc{};
                ::GetClientRect(hwnd, &rc);
                ::FillRect(hdc, &rc, static_cast<HBRUSH>(::GetStockObject(BLACK_BRUSH)));
                ::ReleaseDC(hwnd, hdc);
            }
        }
    } else {
        const int hw = static_cast<int>(nxrt::config_get_int("gfx", "window_width", 0));
        const int hh = static_cast<int>(nxrt::config_get_int("gfx", "window_height", 0));
        if (hw >= 1280 && hh >= 720) {
            g_boot_win_w = hw;
            g_boot_win_h = hh;
            if (nxrt::config_get_str("gfx", "headless_size", "") == "window") {
                headless_w = static_cast<uint32_t>(hw);
                headless_h = static_cast<uint32_t>(hh);
            }
        }
    }
    {
        std::string err;
        nxrt::gfx::DeviceDesc dd;
        dd.headless = headless ? 1 : 0;
        gfx_device = nxrt::gfx::Device::create(dd, &err);
        if (!gfx_device) die("graphics device: %s", err.c_str());
        nxrt::gfx::RendererDesc rd;
        rd.headless_width = headless_w; rd.headless_height = headless_h;
        gfx_renderer = nxrt::gfx::Renderer::create(*gfx_device, rd, &err);
        if (!gfx_renderer) die("renderer: %s", err.c_str());
        // Enter borderless/exclusive fullscreen only after the Vulkan device and initial swapchain exist so Windows
        // display/driver hooks cannot deadlock on an un-pumped borderless HWND before Vulkan enumeration (issue #18).
        if (!headless) {
            if (start_borderless) nxrt::platform::set_fullscreen(nxrt::platform::FullscreenMode::Borderless);
            else if (start_exclusive) nxrt::platform::set_fullscreen(nxrt::platform::FullscreenMode::Exclusive);
        }
        xc1de_debug_keys::install(gfx_renderer.get());   // the F12 hotkey writes the next presented frame through it
        // Use play mode's shared FrameLimiter so the F1 overlay, corner FPS counter, present-mode switches and
        // the frame-rate code all observe the same presented frames.
        nxrt::FrameLimiter *frame_limiter = nxrt::play::limiter();
        nxrt::nvn::BackendDesc bd;
        bd.device = gfx_device.get();
        bd.renderer = gfx_renderer.get();
        bd.limiter = frame_limiter;
        bd.keep_aspect = play_disp.keep_aspect;
        xc1de_gfx::register_shader_rules();   // before the back end: the shader prepare below and the prewarm make modules at once
        if (!nxrt::nvn::install_backend(bd)) die("NVN back end failed to start (see the log)");
        if (prepare_only) {
            const bool ok = xc1de_shader_prepare::run(false, force_prepare, programs_file);
            nxrt::nvn::shutdown_backend();
            gfx_renderer.reset();
            gfx_device.reset();
            nxrt::shutdown();
            return ok ? 0 : 1;
        }
        if (!headless && nxrt::config_get_bool("nvn", "auto_prepare", true)) {
            bool prep_cancelled = false;
            xc1de_shader_prepare::run(true, force_prepare, programs_file, &prep_cancelled);
            if (prep_cancelled || nxrt::platform::quit_requested()) {
                nxrt::nvn::shutdown_backend();
                gfx_renderer.reset();
                gfx_device.reset();
                if (!headless) nxrt::platform::shutdown();
                nxrt::shutdown();
                return 0;
            }
        }
        nxrt::play::StartOptions po;
        po.device = gfx_device.get();
        po.renderer = gfx_renderer.get();
        po.window = !headless;
        po.overlay = !headless;
        nxrt::play::start(po);
        if (!headless) xc1de::prompts::install();   // the button icons follow [prompts] style (features/prompts.cpp)
    }
    // Input (features/input.cpp): the live source plus XC1DE_PRESS / XC1DE_ROUTE. Must be set after play::start, which
    // installs its own source.
    xc1de_input::install();
    nxrt::config_set("boot", "link", link.c_str());
    // The guest rtld relocates the images itself; when we skip it (host link + direct entry) the host's relocation must stay.
    nxrt::config_set("boot", "guest_relinks", (link == "host" && entry_mode == "rtld" && !addr_override) ? "1" : "0");
    nxrt::config_set("process", "program_id", "0x0100FF500E34A000");
    // The "Switch 2 Edition" runs the Switch 1 graphics stack (NVN 3.5.0, Maxwell shaders), so its GPU memory
    // keeps Tegra X1 GOB order: with the Switch 2 order every block-linear texture is scrambled (the 16^3 colour
    // LUT came out green and turned the whole scene cyan - HANDOVER section 15).
    nxrt::config_set("nvn", "gob_switch1", "1");
    // Pacing. The game steps its logic 30 times a second but presents as fast as the host runs (48.9 fps here), so an animated layer
    // (the cloud sea) is sampled at 30 Hz and shown at 48.9 Hz: the cadence never divides, and the eye reads that as judder. The
    // console paces such a title by its present interval; XC1DE never asks for one, so [nvn] present_interval_hz supplies the rate and
    // the frame limiter (above) holds it. NXRT_NVN_PRESENT_INTERVAL_HZ=0 turns pacing off, =60 asks for 60.
    if (!nxrt::config_has("nvn", "present_interval_hz")) nxrt::config_set("nvn", "present_interval_hz", "30");
    // [system] language. Monolith dev_setting refuses the zh-Hans the host reports, so a language left to the host (empty or
    // "auto", which falls to controls.ini and then Windows) becomes American English. A language named in nxrt.ini or by
    // NXRT_SYSTEM_LANGUAGE stays: the launcher hands nxrt.ini's over as the env value, and a game started without the launcher
    // honours the ini too (a translation that reads another language's files needs it).
    {
        std::string lang = nxrt::config_get_str("system", "language", "");
        lang.erase(0, lang.find_first_not_of(" \t"));
        lang.erase(lang.find_last_not_of(" \t") + 1);
        for (char& ch : lang) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (lang.empty() || lang == "auto") nxrt::config_set("system", "language", "AmericanEnglish");
    }
    // The game's own languages (an older launch.env listed American English, which crashes the Event Theater); env wins over config_set.
    _putenv_s("NXRT_TITLE_SUPPORTED_LANGUAGES", "Japanese,BritishEnglish,French,German,Italian,Spanish,Chinese,Taiwanese,Korean,SimplifiedChinese,TraditionalChinese");
    nxrt::config_set("system", "region", "USA");
    // F11 (see LiveInput) traces the next frame; with this default the trace also writes every sampled texture's prepared
    // bytes next to the render target dumps (texdump_f11\t<id>.bin/.txt/.raw), so a hands-on bug report carries its own
    // textures. NXRT_NVN_TRACE_DUMP_TEX overrides the folder; "off" / "-" / an empty value turns the texture dump off (a multi-frame
    // trace would otherwise write tens of thousands of images).
    if (const char *dump_env = std::getenv("NXRT_NVN_TRACE_DUMP_TEX")) {
        const bool off = !*dump_env || !std::strcmp(dump_env, "off") || !std::strcmp(dump_env, "-");
        if (off) nxrt::config_set("nvn", "trace_dump_tex", "");
    } else {
        nxrt::config_set("nvn", "trace_dump_tex", "texdump_f11");
    }

    // 1+2. map and register
    for (const ModEntry &g : module_table()) {
        const std::string path = exefs + "\\" + g.file;
        if (!file_exists(path)) die("module file not found: %s", path.c_str());
        nxrt::LoadOptions lo;
        lo.name = g.file;
        lo.base = g.nx->base;
        std::string err;
        nxrt::Module *m = nxrt::module_load_nso_file(path.c_str(), lo, &err);
        if (!m) die("cannot load %s: %s", path.c_str(), err.c_str());
        if (m->base() != g.nx->base) die("module %s mapped at 0x%llx, lifted for 0x%llx", g.file,
                                         static_cast<unsigned long long>(m->base()), static_cast<unsigned long long>(g.nx->base));
        const nxrt::RegResult r = nxrt::nxmodule_register(m, g.nx, *g.abi);
        if (!r.ok()) die("lifted module %s refused: %s", g.file, r.message.c_str());
        NXLOG_I("boot", "module %s at 0x%llx", g.file, static_cast<unsigned long long>(m->base()));
    }

    // In the DLL build the lifted modules come from the exe, so ask the table rather than naming nxmod_*.
    const auto module_base = [&](const char *name) -> uint64_t {
        for (const ModEntry &g : module_table())
            if (!std::strcmp(g.file, name)) return g.nx->base;
        die("the module table handed to the runtime has no %s", name);
    };
    const uint64_t main_base = module_base("main");
    g_sdk_base = module_base("sdk");
    g_rtld_base = module_base("rtld");

    // Graphics options (features/gfx_ns2.cpp): lib_nx.ini overrides (before the guest first mounts the RomFS), map distances and the
    // F1 options applied live (they check the build of main before they hook or write anything).
    xc1de_mem::install(main_base);   // heap probe ([memory] heap_probe, debug key, issue 0066); sampled from fx_arena's frame begin
    xc1de_fx_arena::install(main_base);   // the effect renderer's render-list arena, enlarged (grass distance overflows the game's); first: the grass setting asks it
    xc1de_gfx::install(main_base);
    xc1de_grass_draw::install(main_base);  // the dense grass group's per-frame draw in host code (issue 0060; needs its entry hook site)
    xc1de_grass_place::install(main_base);  // grass placement (triangle test, cell sample loop) in host code (issue 0110; needs its hook sites)
    xc1de_grass_cull::install(main_base);   // the grass's per-frame culls in host code ([xc1de] native_grass_cull, default off; issue 0108; needs its hook sites)
    xc1de_pose_blend::install(main_base);  // the pose blend in host code ([xc1de] native_blend, default off; issue 0075)
    xc1de_framerate::install(main_base);   // XC1 DE NS2's own addresses, checked against the binary before anything is armed
    xc1de_main_spin::install(main_base);   // the main thread's job polling and limiter spin as real waits (issue 0053; off by default)
    xc1de_dynres::install(main_base);      // the game's dynamic-resolution controller held at its top rung (issue 0035)
    xc1de_ui_lerp::install(main_base);     // UI fades and slides drawn interpolated between the 30 Hz ticks, above 60 fps
    xc1de_film_slot::install(main_base);   // the film draws the newest complete picture of its slot ring

    // XC1DE_301_BOOTPARAM=1 (HANDOVER 89): the retail 3.0.1 sdk keeps the main thread's handle in a boot parameter block. Its
    // thread manager ctor (sdk+0x170030, an entry site in build\sites-sdk.txt) reads *(*(sdk+0xe75408)) as that handle, and the
    // block's first word is 0 on our loader path, so every handle comparison degenerates: GetThreadPriority(0)/GetThreadId(0)
    // fail, and once 0 is answered with the calling thread,
    // nn::os::detail::InternalCriticalSectionImplByHorizon::IsLockedByCurrentThread() says "locked by me" and
    // nn::diag::detail::AbortImpl runs (measured: the abort predicate resolves through import slot 0xe7cba0). Writing the handle
    // main_thread_adopt gave the main thread into the block before the ctor reads it makes both correct.
    if (std::getenv("XC1DE_301_BOOTPARAM")) {
        nxrt::hook_add_entry(g_sdk_base + 0x170030, [](Ctx*, uint64_t, void*) -> int {
            const uint64_t pptr = g_sdk_base + 0xe75408;
            uint64_t block = 0;
            if (nxrt::mem::is_mapped(pptr, 8))
                std::memcpy(&block, reinterpret_cast<const void*>(static_cast<uintptr_t>(pptr)), 8);
            if (block && nxrt::mem::is_mapped(block, 4)) {
                std::memcpy(reinterpret_cast<void*>(static_cast<uintptr_t>(block)), &g_main_handle, 4);
                static std::atomic<int> n{0};
                if (n.fetch_add(1) == 0)
                    NXLOG_W("boot", "3.0.1 boot parameter block 0x%llx: main thread handle 0x%x written",
                            static_cast<unsigned long long>(block), g_main_handle);
            }
            return 0;
        }, nullptr);
        NXLOG_W("boot", "3.0.1 boot parameter hook armed at sdk+0x170030 (XC1DE_301_BOOTPARAM)");
    }
    // XC1DE_301_VAMM=1 (HANDOVER 90): the retail sdk's virtual address memory manager is enabled (GetInfo(16)
    // SystemResourceSize is non-zero), but nothing in this ExeFS calls nn::os::detail::VammManager::InitializeIfEnabled: it is
    // exported for other modules and no module here imports it, so VammManager::AllocateAddressRegion (sdk+0x16dcc0) reads the
    // address-space allocator at manager+0x40 == null and the game ends up memsetting the null region it got back (host AV).
    // Call the initializer once, right before the first AllocateAddressRegion, with the manager that call was handed - what
    // nn::os::Initialize does on the console. The whole register context is put back afterwards.
    if (std::getenv("XC1DE_301_VAMM")) {
        nxrt::hook_add_entry(g_sdk_base + 0x16dcc0, [](Ctx* c, uint64_t, void*) -> int {
            const uint64_t mgr = c->x[0];
            uint64_t inited = 0;
            if (nxrt::mem::is_mapped(mgr + 0x40, 8))
                std::memcpy(&inited, reinterpret_cast<const void*>(static_cast<uintptr_t>(mgr + 0x40)), 8);
            {
                static std::atomic<int> n{0};
                if (n.fetch_add(1) < 4)
                    NXLOG_I("boot", "VammManager::AllocateAddressRegion(mgr 0x%llx, out 0x%llx, size 0x%llx), +0x40 = 0x%llx",
                            static_cast<unsigned long long>(mgr), static_cast<unsigned long long>(c->x[1]),
                            static_cast<unsigned long long>(c->x[2]), static_cast<unsigned long long>(inited));
            }
            if (!inited) {
                static std::atomic<int> n{0};
                const Ctx saved = *c;
                c->x[0] = mgr;
                nxrt::dispatch_call(c, g_sdk_base + 0x16daa0);
                *c = saved;
                uint64_t after = 0;
                if (nxrt::mem::is_mapped(mgr + 0x40, 8))
                    std::memcpy(&after, reinterpret_cast<const void*>(static_cast<uintptr_t>(mgr + 0x40)), 8);
                if (n.fetch_add(1) == 0)
                    NXLOG_W("boot", "VammManager 0x%llx: InitializeIfEnabled called, +0x40 0x%llx -> 0x%llx",
                            static_cast<unsigned long long>(mgr), static_cast<unsigned long long>(inited),
                            static_cast<unsigned long long>(after));
            }
            return 0;
        }, nullptr);
        NXLOG_W("boot", "VAMM init hook armed at sdk+0x16dcc0 (XC1DE_301_VAMM)");
    }
    // rtld 0x1470: flag-setting helper (writes 1 at rtld+0x3000, returns to its caller). Handled in the host.
    nxrt::hook_add_entry(g_rtld_base + 0x1470, [](Ctx*, uint64_t, void*) -> int {
        *reinterpret_cast<uint32_t*>(static_cast<uintptr_t>(g_rtld_base + 0x3000)) = 1;
        std::fprintf(stderr, "rtld: flag helper -> [rtld+0x3000] = 1\n");
        return 1;
    });
    // XC1DE_FS_TRACE=1: log the path (or mount name) the game hands to nn::fs. Bring-up aid for XC1 DE: the first abort there
    // is nn::fs::GetEntryType failing with 2-6905 (MountNameNotFound) and the runtime does not say which name. The sites are
    // in xc1de/sites/sites-sdk.txt; sdk offsets from the lift's guest-symbols.names.
    if (std::getenv("XC1DE_FS_TRACE")) {
        struct FsSite { uint64_t off; const char* what; int arg; };
        static const FsSite fs_sites[] = {
            {0xca1c0, "GetEntryType", 1}, {0xca680, "OpenFile", 1}, {0xca8c0, "OpenFile", 1}, {0xca9a0, "OpenDirectory", 1},
            {0x104cb0, "MountRom", 0}, {0x104e70, "MountRom", 0}, {0x105030, "MountRom", 0}, {0x1051a0, "MountRom", 0},
            {0xd9590, "MountContent", 0}, {0xd9800, "MountContent", 0}, {0xd9880, "MountContent", 0}, {0xd9900, "MountContent", 0},
            {0xd9400, "MountCode", 0}, {0x106750, "MountSaveData", 0}, {0x106890, "MountSaveData", 0},
            {0x106ea0, "MountCacheStorage", 0}, {0x106fd0, "MountCacheStorage", 0}, {0x107100, "MountCacheStorage", 0},
            {0x106d70, "MountTemporaryStorage", 0}, {0xd7e30, "MountApplicationPackage", 0},
            {0xffc60, "MountHost", 0}, {0x100280, "MountHost", 0},
        };
        for (const FsSite& fs : fs_sites) {
            nxrt::hook_add_entry(g_sdk_base + fs.off, [](Ctx* c, uint64_t, void* u) -> int {
                const FsSite* site = static_cast<const FsSite*>(u);
                const uint64_t p = c->x[site->arg];
                char buf[256] = {};
                if (nxrt::mem::is_mapped(p, 1)) {
                    for (size_t i = 0; i < sizeof buf - 1 && nxrt::mem::is_mapped(p + i, 1); i++) {
                        const char ch = *reinterpret_cast<const char*>(static_cast<uintptr_t>(p + i));
                        if (!ch) break;
                        buf[i] = (ch >= 32 && ch < 127) ? ch : '?';
                    }
                }
                NXLOG_I("fstrace", "nn::fs::%s(\"%s\")", site->what, buf);
                return 0;
            }, const_cast<FsSite*>(&fs));
        }
        NXLOG_W("boot", "nn::fs trace armed (XC1DE_FS_TRACE)");
    }
    // XC1DE_301_OPUS=1: the hardware Opus decoder replaced by the SDK's own software one (opus301.cpp, HANDOVER 90).
    if (std::getenv("XC1DE_301_OPUS")) xc1de_opus301_install();
    if (std::getenv("XC1DE_301_AUDIO")) xc1de_audio301_install();
    // The game reaches NVN only through `nvnBootstrapLoader` (an sdk export): force it to the host NVN shell.
    nxrt::module_override_symbol("nvnBootstrapLoader");
    if (const uint64_t def = nxrt::nxmodule_find_export("nvnBootstrapLoader"))
        if (nxrt::HleFn fn = nxrt::hle_lookup("nvnBootstrapLoader")) nxrt::fn_register(def, fn);

    // 3. link
    if (link == "host") {
        if (!nxrt::module_link_all()) die("linking the modules failed (see the log)");
    } else {
        nxrt::module_protect_all();
    }

    // 4. the guest main thread (main.npdm: 1 MiB, priority 44, core 0)
    const uint64_t stack = static_cast<uint64_t>(nxrt::config_get_int("boot", "main_stack_kb", 1024)) << 10;
    const uint32_t h = nxrt::kernel::main_thread_adopt(stack, "main");
    if (!h) die("cannot create the main thread");
    Ctx *ctx = nxrt::kernel::current_ctx();

    // 5. The console path enters rtld at 0x7700000000. --addr enters elsewhere (an experiment that skips rtld); the XC2 port's
    // --entry main / start used its nnMain and nn::init::Start, whose addresses are not XC1 DE's.
    if (entry_mode != "rtld" && !addr_override)
        die("--entry %s needs --addr: XC1 DE's nnMain is not known. Use the default rtld entry.", entry_mode.c_str());
    const uint64_t entry = addr_override ? addr_override : module_base("rtld");
    g_main_handle = h;   // the SDK boot-parameter hook (ThreadManagerImplByHorizon) needs it
    const uint64_t a0 = 0, a1 = 0, a2 = 0, a3 = 0;
    if (!nxrt::fn_lookup(entry)) die("the lifted module has no function at 0x%llx", (unsigned long long)entry);
    ctx->x[0] = a0;
    ctx->x[1] = a1;
    ctx->x[2] = a2;
    ctx->x[3] = a3;
    ctx->x[30] = 0;
    NXLOG_I("boot", "entering guest at 0x%llx (x1 = main thread handle 0x%x)", static_cast<unsigned long long>(entry), h);    nxrt::dispatch_call(ctx, entry);
    NXLOG_I("boot", "the entry function returned (x0 = 0x%llx)", static_cast<unsigned long long>(ctx->x[0]));
    xc1de::prompts::shutdown();   // the icon watcher stops before the runtime goes
    nxrt::kernel::main_thread_release();
    nxrt::shutdown();
    return static_cast<int>(ctx->x[0] & 0xff);
}
