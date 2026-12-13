// SPDX-License-Identifier: GPL-3.0-or-later
// XC1 DE NS2 graphics options beyond the console's.
//
// 1. lib_nx.ini overrides. romfs/monolib/shader/lib_nx.ini is the engine's own render tuning file (post effects, transparency
//    resolution, dynamic resolution, AO, bloom, the camera's near/far ...), read once at boot. The named settings below and
//    [xc1de] lib_nx rewrite keys of the player's own copy into work/xc1de_gfx/romfs, which the RomFS lays over the game's
//    (fsapi::add_romfs_overlay): no game bytes ship with the port. With nothing set, nothing is written and the game reads its own
//    file. Changes take effect at the next start.
//
// 2. The F1 page's Graphics options (GamePlay::graphics_options, game_play_table) and their live part. Options are saved to
//    nxrt.ini like the launcher's. [gfx] shadow_scale applies at once (the runtime remakes shadow maps at the next pass), and so
//    do ambient_occlusion, ssr, bloom, god_rays and post_aa: their bytes are written into the game's render settings object and its
//    post-effect slots (see section 2). transparency_res and cloud_shadows apply at the next start.
#include "features/gfx_ns2.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "nxrt/config.h"
#include "nxrt/gfx_tuning.h"
#include "nxrt/log.h"
#include "nxrt/memory.h"
#include "nxrt/services_api.h"
#include "play_game.h"

namespace xc1de_gfx {

// ---- 1. lib_nx.ini overrides ------------------------------------------------------------------------------------------------------

inline std::string trim_copy(const std::string &s) {
    const size_t a = s.find_first_not_of(" \t\r");
    if (a == std::string::npos) return {};
    const size_t b = s.find_last_not_of(" \t\r");
    return s.substr(a, b - a + 1);
}

inline bool iequal(const std::string &a, const std::string &b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
    return true;
}

inline bool valid_lib_nx_key(const std::string &k) {
    if (k.empty()) return false;
    for (char c : k)
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_') return false;
    return true;
}

using Overrides = std::vector<std::pair<std::string, std::string>>;   // in order; a later entry for the same key wins

inline void put_override(Overrides &ov, const std::string &key, const std::string &value) {
    for (auto &kv : ov)
        if (iequal(kv.first, key)) {
            kv.second = value;
            return;
        }
    ov.emplace_back(key, value);
}

// A named setting with two values: `stock` leaves the key alone, `changed` sets it. Anything else is logged and ignored.
inline void named_switch(Overrides &ov, const char *setting, const char *stock, const char *changed, const char *key,
                         const char *value) {
    const std::string v = trim_copy(nxrt::config_get_str("xc1de", setting, stock));
    if (v.empty() || iequal(v, stock)) return;
    if (iequal(v, changed)) {
        put_override(ov, key, value);
        return;
    }
    NXLOG_W("xc1de", "graphics: [xc1de] %s = %s is not '%s' or '%s': ignored", setting, v.c_str(), stock, changed);
}

// A post effect the player turns on or off: `console` (or the console's own state) leaves the key alone, the other state sets it.
inline void named_toggle(Overrides &ov, const char *setting, const char *key, bool console_on) {
    const std::string v = trim_copy(nxrt::config_get_str("xc1de", setting, "console"));
    if (v.empty() || iequal(v, "console")) return;
    const bool on = iequal(v, "on") || iequal(v, "1") || iequal(v, "true");
    const bool off = iequal(v, "off") || iequal(v, "0") || iequal(v, "false");
    if (!on && !off) {
        NXLOG_W("xc1de", "graphics: [xc1de] %s = %s is not 'console', 'on' or 'off': ignored", setting, v.c_str());
        return;
    }
    if (on != console_on) put_override(ov, key, on ? "on" : "off");
}

inline Overrides lib_nx_overrides() {
    Overrides ov;
    // Named settings. Each one is a lib_nx.ini key the console sets to save GPU time.
    // (The NS2 parser, fn 0x672540, skips shadowHalf, dof, gamma, cube, lutnum and luttex1/2: there are no settings for those.)
    named_switch(ov, "transparency_res", "console", "full", "TransReduction", "off");    // transparencies at full instead of 0.5 x 0.5
    named_switch(ov, "dynamic_res", "console", "off", "red_Auto", "off");                // the game's own resolution ladder
    // Post effects (console state in the comment).
    named_toggle(ov, "ambient_occlusion", "tssao", true);         // on: temporal SSAO
    named_toggle(ov, "ssr", "ssr", true);                         // on: screen-space reflections
    named_toggle(ov, "bloom", "bloom", true);                     // on
    named_toggle(ov, "god_rays", "godray", true);                 // on: light shafts
    named_toggle(ov, "lens_flare", "lensFlare", false);           // off; parsed, but no reader of it was found in main (likely no effect)
    named_toggle(ov, "post_aa", "AntiAliasing", true);            // on: the game's own post-process anti-aliasing
    named_toggle(ov, "cloud_shadows", "shadowCloud", true);       // on: moving cloud shadows on the ground
    // [xc1de] lib_nx = key=value | key=value ...: any key of the file, after the named settings (so it wins over them). '|' separates
    // entries because ';' and '#' start an ini comment.
    const std::string raw = nxrt::config_get_str("xc1de", "lib_nx", "");
    size_t i = 0;
    while (i < raw.size()) {
        const size_t bar = raw.find('|', i);
        const std::string item = trim_copy(raw.substr(i, (bar == std::string::npos ? raw.size() : bar) - i));
        i = bar == std::string::npos ? raw.size() : bar + 1;
        if (item.empty()) continue;
        const size_t eq = item.find('=');
        const std::string key = trim_copy(item.substr(0, eq == std::string::npos ? 0 : eq));
        const std::string value = eq == std::string::npos ? std::string() : trim_copy(item.substr(eq + 1));
        if (eq == std::string::npos || !valid_lib_nx_key(key) || value.empty() || value.find_first_of("\r\n") != std::string::npos) {
            NXLOG_W("xc1de", "graphics: [xc1de] lib_nx entry '%s' is not key=value: ignored", item.c_str());
            continue;
        }
        put_override(ov, key, value);
    }
    return ov;
}

// Rewrites the value of every line whose key is overridden (all occurrences: the file repeats some keys), keeping the line's own
// spacing before the value and its line ending. Keys the file does not have are added at the end. Returns the number of lines changed.
inline int rewrite_lib_nx(std::string &text, const Overrides &ov, std::vector<bool> &found) {
    found.assign(ov.size(), false);
    std::string out;
    out.reserve(text.size() + 256);
    int changed = 0;
    size_t pos = 0;
    bool crlf = false;
    while (pos < text.size()) {
        const size_t nl = text.find('\n', pos);
        const size_t end = nl == std::string::npos ? text.size() : nl;
        std::string line = text.substr(pos, end - pos);
        const bool cr = !line.empty() && line.back() == '\r';
        if (cr) {
            line.pop_back();
            crlf = true;
        }
        const size_t eq = line.find('=');
        if (eq != std::string::npos) {
            const std::string key = trim_copy(line.substr(0, eq));
            for (size_t k = 0; k < ov.size(); ++k) {
                if (!iequal(key, ov[k].first)) continue;
                size_t vstart = eq + 1;
                while (vstart < line.size() && (line[vstart] == ' ' || line[vstart] == '\t')) ++vstart;
                const std::string before = line;
                line = line.substr(0, vstart) + ov[k].second;
                found[k] = true;
                if (line != before) ++changed;
                break;
            }
        }
        out += line;
        if (cr) out += '\r';
        if (nl != std::string::npos) out += '\n';
        pos = nl == std::string::npos ? text.size() : nl + 1;
    }
    const char *eol = crlf ? "\r\n" : "\n";
    for (size_t k = 0; k < ov.size(); ++k) {
        if (found[k]) continue;
        if (!out.empty() && out.back() != '\n') out += eol;
        out += ov[k].first + "=" + ov[k].second + eol;
        ++changed;
    }
    text = std::move(out);
    return changed;
}

// Paths. The config and the RomFS overlay speak UTF-8; std::filesystem::path::string() is the ANSI code page (and can throw), so a path
// is built from UTF-8 through the wide API and handed on as UTF-8 the same way.
inline std::filesystem::path path_from_utf8(const std::string &s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return std::filesystem::path(s);   // not UTF-8: as the ANSI name it can only have been
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()), w.data(), n);
    return std::filesystem::path(w);
}

inline std::string utf8_of(const std::filesystem::path &p) {
    const std::wstring &w = p.native();
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}

// Which lib_nx.ini the game reads. The RomFS layers the mods over the game's file (upstream's order: [mods] order first, then the rest by
// name; the first one is the highest priority; disabled and held-off mods do not count), so the file is the highest mod's that ships one,
// else the game's own. Only the plain layout (<mod>/romfs/monolib/shader/lib_nx.ini, the mod's only copy) is followed; a mod that ships the
// file any other way (Atmosphere folders, option layers, two copies) cannot be followed here, and then there is no source at all.
struct LibNxSource {
    bool ok = false;
    std::filesystem::path file;
    std::string why;   // when !ok
    std::string from;  // the mod's name, empty for the game's own file
};

inline LibNxSource find_lib_nx_source() {
    namespace fsys = std::filesystem;
    LibNxSource r;
    std::error_code ec;
    auto names = [](const char *key) {
        std::vector<std::string> out;
        const std::string v = nxrt::config_get_str("mods", key, "");
        size_t i = 0;
        while (i < v.size()) {
            const size_t comma = v.find(',', i), end = comma == std::string::npos ? v.size() : comma;
            const size_t a = v.find_first_not_of(" \t", i);
            const size_t b = v.find_last_not_of(" \t", end == i ? i : end - 1);
            if (a != std::string::npos && a < end && b != std::string::npos && b >= a) out.push_back(v.substr(a, b - a + 1));
            i = end + 1;
        }
        return out;
    };
    auto has = [](const std::vector<std::string> &l, const std::string &n) { return std::find(l.begin(), l.end(), n) != l.end(); };
    const std::string mods_s = nxrt::config_get_str("fs", "mods", "mods");
    const fsys::path mods = mods_s.empty() ? fsys::path() : fsys::absolute(path_from_utf8(mods_s), ec);
    if (!mods.empty() && fsys::is_directory(mods, ec)) {
        std::vector<std::string> present;
        for (fsys::directory_iterator it(mods, ec), end; !ec && it != end; it.increment(ec)) {
            const std::string n = utf8_of(it->path().filename());
            if (n.empty() || n[0] == '.') continue;
            std::error_code e2;
            if (fsys::is_directory(it->symlink_status(e2))) present.push_back(n);
        }
        std::sort(present.begin(), present.end());
        const std::vector<std::string> order = names("order"), disabled = names("disabled"), held = names("pending_rebuild");
        std::vector<std::string> seq;   // highest priority first
        for (const std::string &n : order)
            if (has(present, n) && !has(seq, n)) seq.push_back(n);
        for (const std::string &n : present)
            if (!has(seq, n)) seq.push_back(n);
        for (const std::string &n : seq) {
            if (has(disabled, n) || has(held, n)) continue;
            const fsys::path mod = mods / path_from_utf8(n);
            const fsys::path plain = mod / "romfs" / "monolib" / "shader" / "lib_nx.ini";
            int copies = 0;
            bool plain_hit = false;
            std::error_code e3;
            for (fsys::recursive_directory_iterator it(mod, fsys::directory_options::skip_permission_denied, e3), end; !e3 && it != end; it.increment(e3)) {
                if (!it->is_regular_file(e3) || it->path().filename() != "lib_nx.ini") continue;
                if (it->path().parent_path().filename() != "shader" || it->path().parent_path().parent_path().filename() != "monolib") continue;
                ++copies;
                std::error_code e4;
                if (fsys::equivalent(it->path(), plain, e4) && !e4) plain_hit = true;
            }
            if (copies == 0) continue;
            if (copies == 1 && plain_hit) {
                r.ok = true;
                r.file = plain;
                r.from = n;
                return r;
            }
            r.why = "the mod '" + n + "' ships monolib/shader/lib_nx.ini in a layout this port does not follow (" + std::to_string(copies) + " copies)";
            return r;
        }
    }
    const fsys::path romfs = path_from_utf8(nxrt::config_get_str("fs", "romfs", "game/romfs"));
    if (!fsys::is_directory(romfs, ec)) {
        r.why = "the RomFS (" + utf8_of(romfs) + ") is not a folder (a package?)";
        return r;
    }
    r.ok = true;
    r.file = romfs / "monolib" / "shader" / "lib_nx.ini";
    return r;
}

// The lib_nx.ini the game would read without our layer (see find_lib_nx_source), found once. False, with *why, when it cannot be read.
inline bool read_game_lib_nx(std::string *text, std::string *why) {
    static const LibNxSource src = find_lib_nx_source();
    if (!src.ok) {
        *why = src.why;
        return false;
    }
    std::ifstream in(src.file, std::ios::binary);
    if (!in) {
        *why = "cannot read " + utf8_of(src.file);
        return false;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    *text = ss.str();
    return true;
}

// Called from main() before the guest runs (the RomFS image is built at the guest's first mount).
inline void prepare_lib_nx() {
    namespace fsys = std::filesystem;
    std::error_code ec;
    const fsys::path layer = fsys::absolute(fsys::path(L"work") / L"xc1de_gfx" / L"romfs", ec);
    const fsys::path out_file = layer / "monolib" / "shader" / "lib_nx.ini";
    const Overrides ov = lib_nx_overrides();
    if (ov.empty()) {
        // Nothing set: the game reads its own file. A file left by an earlier run is removed so it cannot be mistaken for a live one.
        if (fsys::exists(out_file, ec)) fsys::remove(out_file, ec);
        return;
    }
    std::string text, why;
    if (!read_game_lib_nx(&text, &why)) {
        NXLOG_W("xc1de", "graphics: %s: lib_nx.ini overrides not applied (the layer is skipped, the game reads the file it has)", why.c_str());
        // a file left by an earlier run must not stay on top of what the mods give
        if (fsys::exists(out_file, ec)) fsys::remove(out_file, ec);
        return;
    }
    {
        static const LibNxSource src = find_lib_nx_source();
        if (!src.from.empty())
            NXLOG_I("xc1de", "graphics: lib_nx.ini overrides are laid over the file of the mod '%s'", src.from.c_str());
    }
    const size_t orig_size = text.size();
    std::vector<bool> found;
    const int changed = rewrite_lib_nx(text, ov, found);
    fsys::create_directories(out_file.parent_path(), ec);
    std::ofstream out(out_file, std::ios::binary | std::ios::trunc);
    if (!out || !out.write(text.data(), static_cast<std::streamsize>(text.size()))) {
        NXLOG_W("xc1de", "graphics: cannot write %s: lib_nx.ini overrides not applied", utf8_of(out_file).c_str());
        return;
    }
    out.close();
    for (size_t k = 0; k < ov.size(); ++k)
        NXLOG_I("xc1de", "graphics: lib_nx.ini %s = %s%s", ov[k].first.c_str(), ov[k].second.c_str(),
                found[k] ? "" : " (not in the game's file: added at the end)");
    NXLOG_I("xc1de", "graphics: lib_nx.ini rewritten (%d line(s) changed, %zu -> %zu bytes) into %s", changed, orig_size, text.size(),
            utf8_of(out_file).c_str());
    nxrt::services::fsapi::add_romfs_overlay(utf8_of(layer), "xc1de-graphics");
}

// ---- 2. The F1 page's Graphics options and live changes ----------------------------------------------------------------------------
// XC1 DE NS2 main (work/gfx/FINDINGS.md, "lib_nx.ini in memory"): the parser fn 0x672540 looks each key up in a table of 217 names
// (main+0xbf4738, through the GOT slot main+0xbe37c8) and stores it at a fixed offset of the render settings object
// S = [[main+0xc0fd10] + 0x70] (the renderer singleton's +0x70; on/off keys as one byte). The renderer R has 8 post-effect slots
// P = [R + 0x1a0 + 8 * i] (fn 0x677aa0 keeps &R+0x1a0 as its table); each frame fn 0x70b040 runs fn 0x70ae20 on the current slot
// ([R+0x393c]), which copies the switches from S into P only when the renderer's mode [R+0x39e8] differs from the one the slot saw
// ([P+0x74c]): mode 0 copies them, mode 1 clears them (AA on), modes 2 and 3 copy none. So the copy alone does not pick up a change
// in S. A live change writes S (for the game's next copy) and, in mode 0, the same byte into the current slot and the slots that
// follow S for that switch (record_follow): what the game's own copy writes there. Every change logs the slots before and 0.5 s
// after. Checked in game (bloom): the current slot is 0, the game keeps the written value, and bloom visibly toggles.
inline std::atomic<uint64_t> g_live_main{0};
inline std::mutex g_live_mu;   // one live change at a time
constexpr uint64_t kRendererPtr = 0xc0fd10, kKeyTableGot = 0xbe37c8, kKeyTable = 0xbf4738;
constexpr uint32_t kPostSlots = 0x1a0, kPostMode = 0x74c, kRendererMode = 0x39e8, kCurrentSlot = 0x393c;

struct LiveSwitch {
    const char *setting;   // [xc1de] key
    const char *lib_key;   // lib_nx.ini key
    uint32_t s_off;        // byte in S
    uint32_t p_off;        // its copy in a post-effect slot (fn 0x70ae20)
};
inline constexpr LiveSwitch kLiveSwitches[] = {
    {"ambient_occlusion", "tssao", 0xe5c, 0x17c},
    {"ssr", "ssr", 0x1172, 0x492},   // stored through S+0xc18 (+0x55a)
    {"bloom", "bloom", 0xd1c, 0x3c},
    {"god_rays", "godray", 0xdcc, 0xec},
    {"post_aa", "AntiAliasing", 0xddc, 0xfc},
};

template <typename T> inline bool live_read(uint64_t a, T *v) {
    if (!a || !nxrt::mem::is_mapped(a, sizeof(T))) return false;
    std::memcpy(v, reinterpret_cast<const void *>(a), sizeof(T));
    return true;
}

// The last value of `key` in lib_nx.ini text (the parser reads every line in order, so the last one counts).
inline bool lib_nx_value(const std::string &text, const char *key, std::string *out) {
    bool got = false;
    size_t i = 0;
    while (i < text.size()) {
        size_t e = text.find('\n', i);
        if (e == std::string::npos) e = text.size();
        const std::string line = text.substr(i, e - i);
        i = e + 1;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        if (!iequal(trim_copy(line.substr(0, eq)), key)) continue;
        std::string v = trim_copy(line.substr(eq + 1));
        const size_t cut = v.find_first_of(" \t;,\r");
        *out = cut == std::string::npos ? v : v.substr(0, cut);
        got = true;
    }
    return got;
}

inline bool near_value(float a, float b) { return std::fabs(a - b) <= 1e-4f * (std::fabs(b) + 1.0f); }

struct LiveCtx {
    uint64_t r = 0, s = 0;
    std::string text;   // lib_nx.ini as the game would read it with the current settings
};

// Checks the build, finds R and S and checks S against lib_nx.ini. False (logged, `what` names the change) when anything is off.
inline bool live_context(LiveCtx *c, const char *what) {
    const uint64_t mb = g_live_main.load();
    if (!mb) return false;
    uint64_t table = 0, name = 0;
    char first[8] = {};
    if (!live_read(mb + kKeyTableGot, &table) || table != mb + kKeyTable || !live_read(mb + kKeyTable, &name) ||
        !nxrt::mem::is_mapped(name, sizeof first) || (std::memcpy(first, reinterpret_cast<const void *>(name), sizeof first), std::strcmp(first, "tonemap") != 0)) {
        NXLOG_W("xc1de", "graphics: %s not applied live (main is not the XC1 DE NS2 build these addresses were found in)", what);
        return false;
    }
    if (!live_read(mb + kRendererPtr, &c->r) || !live_read(c->r + 0x70, &c->s) || !nxrt::mem::is_mapped(c->s, 0x1300) ||
        !nxrt::mem::is_mapped(c->r + kPostSlots, 0x3a00)) {
        NXLOG_W("xc1de", "graphics: %s not applied live (the renderer is not up yet)", what);
        return false;
    }
    std::string why;
    if (!read_game_lib_nx(&c->text, &why)) {
        NXLOG_W("xc1de", "graphics: %s not applied live (%s)", what, why.c_str());
        return false;
    }
    std::vector<bool> found;
    rewrite_lib_nx(c->text, lib_nx_overrides(), found);
    // S must hold what the parser stored from that file: two floats no other object is likely to have at these offsets
    int checked = 0;
    for (const auto &[key, off] : {std::pair<const char *, uint32_t>{"AA_Sharpness", 0xde0}, {"ao_av_FadeOutStart", 0xe9c}}) {
        std::string v;
        float have = 0;
        if (!lib_nx_value(c->text, key, &v) || !live_read(c->s + off, &have)) continue;
        if (!near_value(have, static_cast<float>(std::atof(v.c_str())))) {
            NXLOG_W("xc1de", "graphics: %s not applied live (the render settings at 0x%llx do not hold lib_nx.ini's %s)", what,
                    static_cast<unsigned long long>(c->s), key);
            return false;
        }
        ++checked;
    }
    if (!checked) {
        NXLOG_W("xc1de", "graphics: %s not applied live (cannot check the render settings)", what);
        return false;
    }
    return true;
}

// One slot as fn 0x70ae20 left it. `copy` = it holds S's switch copy of mode 0 (mode 0, every switch 0 or 1, the two floats it copies
// equal to S's): the slots a live change writes.
struct SlotState {
    uint64_t p = 0;
    uint32_t mode = 0;
    uint8_t v[std::size(kLiveSwitches)] = {};
    float a = 0, b = 0;
    bool readable = false, copy = false;
};
inline SlotState read_slot(const LiveCtx &c, uint32_t i) {
    SlotState st;
    if (!live_read(c.r + kPostSlots + 8ull * i, &st.p) || !st.p || !nxrt::mem::is_mapped(st.p, kPostMode + 4)) return st;
    if (!live_read(st.p + kPostMode, &st.mode) || !live_read(st.p + 0x5cc, &st.a) || !live_read(st.p + 0x5d0, &st.b)) return st;
    bool flags = true;
    for (size_t k = 0; k < std::size(kLiveSwitches); ++k) {
        if (!live_read(st.p + kLiveSwitches[k].p_off, &st.v[k])) return st;
        flags = flags && st.v[k] <= 1;
    }
    st.readable = true;
    float sa = 0, sb = 0;
    st.copy = st.mode == 0 && flags && live_read(c.s + 0x12ac, &sa) && live_read(c.s + 0x12b0, &sb) && st.a == sa && st.b == sb;
    return st;
}

// "renderer mode 0, current slot 2; S 1 1 1 1 1; slot 0 mode 0 copy 1 1 1 1 1; ..." (switch order: kLiveSwitches)
inline std::string slots_text(const LiveCtx &c) {
    uint32_t mode = 0, cur = 0;
    live_read(c.r + kRendererMode, &mode);
    live_read(c.r + kCurrentSlot, &cur);
    char buf[160];
    std::snprintf(buf, sizeof buf, "renderer mode %u, current slot %u; S", mode, cur);
    std::string out = buf;
    for (const LiveSwitch &w : kLiveSwitches) {
        uint8_t v = 0;
        live_read(c.s + w.s_off, &v);
        out += ' ' + std::to_string(v);
    }
    for (uint32_t i = 0; i < 8; ++i) {
        const SlotState st = read_slot(c, i);
        if (!st.p) continue;
        if (!st.readable) {
            out += "; slot " + std::to_string(i) + " unreadable";
            continue;
        }
        std::snprintf(buf, sizeof buf, "; slot %u mode %u%s", i, st.mode, st.copy ? " copy" : "");
        out += buf;
        for (uint8_t v : st.v) out += ' ' + std::to_string(v);
    }
    return out;
}

// Which slots follow S, per switch, recorded once before the first live write (S still as the parser stored it). Slots 1-7 of the
// renderer are not plain copies: in game they keep tssao and ssr off while S and the current slot have them on. A slot "follows" a
// switch when it had it on while S had it on; with S off nothing can be told apart, so only the current slot is written then.
struct SlotFollow {
    uint64_t p = 0;
    bool follows[std::size(kLiveSwitches)] = {};
};
inline std::vector<SlotFollow> g_follow;   // under g_live_mu
inline uint64_t g_follow_s = 0;            // the S they were recorded against

inline void record_follow(const LiveCtx &c) {
    if (g_follow_s == c.s) return;
    g_follow.clear();
    g_follow_s = c.s;
    for (uint32_t i = 0; i < 8; ++i) {
        const SlotState st = read_slot(c, i);
        if (!st.copy) continue;
        SlotFollow f;
        f.p = st.p;
        for (size_t k = 0; k < std::size(kLiveSwitches); ++k) {
            uint8_t sv = 0;
            live_read(c.s + kLiveSwitches[k].s_off, &sv);
            f.follows[k] = sv == 1 && st.v[k] == 1;
        }
        g_follow.push_back(f);
    }
}

// Writes one switch into S and, in mode 0, into the current slot and the slots that follow S for it (record_follow). Returns the
// number of slots written. The others take S's value at the game's next copy (a renderer mode change).
inline int write_switch(const LiveCtx &c, const LiveSwitch &w, uint8_t on) {
    std::memcpy(reinterpret_cast<void *>(c.s + w.s_off), &on, 1);
    uint32_t mode = 1, cur = 0;
    if (!live_read(c.r + kRendererMode, &mode) || mode != 0) return 0;
    live_read(c.r + kCurrentSlot, &cur);
    const size_t k = static_cast<size_t>(&w - kLiveSwitches);
    int n = 0;
    for (uint32_t i = 0; i < 8; ++i) {
        const SlotState st = read_slot(c, i);
        if (!st.copy) continue;
        bool follows = i == cur;
        for (const SlotFollow &f : g_follow)
            if (f.p == st.p) follows = follows || f.follows[k];
        if (!follows) continue;
        std::memcpy(reinterpret_cast<void *>(st.p + w.p_off), &on, 1);
        ++n;
    }
    return n;
}

// The slots again 0.5 s later: shows whether the game kept the change or put something else back.
inline void log_slots_later(const char *what) {
    std::thread([what] {
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        std::lock_guard<std::mutex> lk(g_live_mu);
        LiveCtx c;
        if (!live_read(g_live_main.load() + kRendererPtr, &c.r) || !live_read(c.r + 0x70, &c.s)) return;
        NXLOG_I("xc1de", "graphics: %s, 0.5 s later: %s", what, slots_text(c).c_str());
    }).detach();
}

// Writes the live switches as the player's lib_nx.ini with the current settings has them. Called on the UI thread after a save.
inline void apply_live_switches() {
    std::lock_guard<std::mutex> lk(g_live_mu);
    LiveCtx c;
    if (!live_context(&c, "the change")) {
        NXLOG_W("xc1de", "graphics: it applies at the next start");
        return;
    }
    record_follow(c);
    const std::string before = slots_text(c);
    std::string done;
    int slots = 0;
    for (const LiveSwitch &w : kLiveSwitches) {
        std::string v;
        if (!lib_nx_value(c.text, w.lib_key, &v)) continue;
        const uint8_t on = iequal(v, "on") ? 1 : 0;   // the parser's own rule: exactly "on"
        uint8_t was = 0;
        live_read(c.s + w.s_off, &was);
        if (was == on) continue;
        slots = (std::max)(slots, write_switch(c, w, on));
        done += std::string(done.empty() ? "" : ", ") + w.lib_key + (on ? "=on" : "=off");
    }
    if (done.empty()) return;   // another option of the same Apply already wrote them
    NXLOG_I("xc1de", "graphics: live: %s (%d post-effect slot(s) written; the rest when the game next copies them)", done.c_str(), slots);
    NXLOG_I("xc1de", "graphics: live, before: %s", before.c_str());
    NXLOG_I("xc1de", "graphics: live, after: %s", slots_text(c).c_str());
    log_slots_later("live");
}

// The F1 options. values[0] is the console's state.
inline constexpr const char *kScaleValues[] = {"1", "2", "4"};
inline constexpr const char *kScaleZh[] = {"主机原版", "2 倍 (像素 4 倍)", "4 倍 (像素 16 倍)"};
inline constexpr const char *kScaleEn[] = {"Console", "2x (4 times the pixels)", "4x (16 times the pixels)"};
inline constexpr const char *kFullValues[] = {"console", "full"};
inline constexpr const char *kFullZh[] = {"主机原版 (半分辨率)", "全分辨率"};
inline constexpr const char *kFullEn[] = {"Console (half resolution)", "Full resolution"};
inline constexpr const char *kOffValues[] = {"console", "off"};
inline constexpr const char *kOffZh[] = {"开启 (主机原版)", "关闭"};
inline constexpr const char *kOffEn[] = {"On (console)", "Off"};

inline constexpr nxrt::play::GameOption kGfxOptions[] = {
    {"xc1_shadow_scale", "gfx", "shadow_scale", "阴影分辨率", "Shadow resolution",
     "放大阴影贴图，阴影边缘更清晰稳定。2 倍约多占 200 MB 显存；4 倍约多占 800 MB，繁忙场景的 GPU 开销明显增加。实时生效。",
     "Draws the shadow maps larger for sharper, steadier shadow edges. 2x needs about 200 MB more video memory; 4x about 800 MB "
     "more and noticeably more GPU time in busy areas. Applies live.",
     kScaleValues, kScaleZh, kScaleEn, 3, true},
    {"xc1_trans_res", "xc1de", "transparency_res", "透明特效", "Transparent effects",
     "以全分辨率绘制烟雾、水花、魔法等透明特效，边缘不再有锯齿块；激烈战斗中 GPU 开销略增。重启后生效。",
     "Draws smoke, water spray, magic and other transparent effects at full instead of half resolution: no blocky edges, at "
     "some GPU cost in heavy battles. Takes effect after a restart.",
     kFullValues, kFullZh, kFullEn, 2, false},
    {"xc1_ao", "xc1de", "ambient_occlusion", "环境光遮蔽", "Ambient occlusion",
     "角落与物体下方的柔和接触阴影。关闭可节省 GPU 时间。实时生效。",
     "Soft contact shadows in corners and under objects. Off saves GPU time. Applies live.", kOffValues, kOffZh, kOffEn, 2, true},
    {"xc1_ssr", "xc1de", "ssr", "屏幕空间反射", "Screen-space reflections",
     "水面与光亮地面上的反射。关闭可节省 GPU 时间。实时生效。",
     "Reflections on water and shiny floors. Off saves GPU time. Applies live.", kOffValues, kOffZh, kOffEn, 2, true},
    {"xc1_bloom", "xc1de", "bloom", "泛光", "Bloom", "明亮光源与天空周围的光晕。实时生效。",
     "The glow around bright lights and the sky. Applies live.", kOffValues, kOffZh, kOffEn, 2, true},
    {"xc1_godray", "xc1de", "god_rays", "光束", "Light shafts", "穿过树木与云层的阳光光束。实时生效。",
     "Rays of sunlight through trees and clouds. Applies live.", kOffValues, kOffZh, kOffEn, 2, true},
    {"xc1_post_aa", "xc1de", "post_aa", "游戏自带抗锯齿", "Game's anti-aliasing",
     "游戏自带的边缘平滑，也会让画面变软。使用 DLSS、DLAA 或 FSR 3 时可关闭，它们自带抗锯齿。实时生效。",
     "The game's own edge smoothing, which also softens the picture. Turn it off with DLSS, DLAA or FSR 3, which smooth edges "
     "themselves. Applies live.",
     kOffValues, kOffZh, kOffEn, 2, true},
    {"xc1_cloud_shadows", "xc1de", "cloud_shadows", "云影", "Cloud shadows", "地面上移动的云影。重启后生效。",
     "Moving cloud shadows on the ground. Takes effect after a restart.", kOffValues, kOffZh, kOffEn, 2, false},
};

inline void option_saved(const nxrt::play::GameOption &o, const char *value) {
    if (!std::strcmp(o.section, "gfx") && !std::strcmp(o.key, "shadow_scale")) {
        const int v = std::atoi(value);
        nxrt::gfx::tuning().shadow_scale.store(v >= 4 ? 4 : v >= 2 ? 2 : 1);
        NXLOG_I("xc1de", "graphics: shadow resolution %s (live: shadow maps are remade the next time they are drawn)", value);
        return;
    }
    for (const LiveSwitch &w : kLiveSwitches)
        if (!std::strcmp(o.key, w.setting)) {
            apply_live_switches();
            return;
        }
    NXLOG_I("xc1de", "graphics: [%s] %s = %s saved; it applies at the next start", o.section, o.key, value);
}

const nxrt::play::GamePlay &game_play_table() {
    static const nxrt::play::GamePlay gp = [] {
        nxrt::play::GamePlay g;   // nothing else: no frame hook, display options or input hooks (play mode runs as without a table)
        g.options_title_zh = "异度神剑 画面增强";
        g.options_title_en = "Xenoblade: beyond the console";
        g.graphics_options = kGfxOptions;
        g.graphics_option_count = static_cast<int>(sizeof kGfxOptions / sizeof kGfxOptions[0]);
        g.option_saved = &option_saved;
        return g;
    }();
    return gp;
}

// Called from main(): the live part needs main's base (nothing is read or written until the player saves an option).
inline void arm_live(uint64_t main_base) {
    g_live_main.store(main_base);
}
// Called from main() once the modules are mapped: the lib_nx.ini overrides must be in place before the guest first mounts the RomFS.
void install(uint64_t main_base) {
    prepare_lib_nx();
    arm_live(main_base);   // F1 graphics options applied live (reads nothing until one is saved)
}

}  // namespace xc1de_gfx
