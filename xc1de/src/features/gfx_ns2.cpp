// SPDX-License-Identifier: GPL-3.0-or-later
// RE notes for this area (addresses, layouts, what is known and open): docs/re/grass.md
// XC1 DE NS2 graphics options beyond the console's.
//
// 1. lib_nx.ini overrides. romfs/monolib/shader/lib_nx.ini is the engine's own render tuning file (post effects, transparency
//    resolution, dynamic resolution, AO, bloom, the camera's near/far ...), read once at boot. The named settings below and
//    [xc1de] lib_nx rewrite keys of the player's own copies into work/xc1de_gfx/romfs, laid over the game's RomFS
//    (fsapi::add_romfs_overlay), and work/xc1de_gfx/aoc_romfs, laid over the Switch 2 add-on's (fsapi::add_aoc_overlay; the add-on's
//    file is the one the game reads, issue 0115): no game bytes ship with the port. With nothing set, nothing is written and the game
//    reads its own file. Changes take effect at the next start.
//
// 2. The F1 page's Graphics options (GamePlay::graphics_options, game_play_table) and their live part. Options are saved to
//    nxrt.ini like the launcher's. [gfx] shadow_scale applies at once (the runtime remakes shadow maps at the next pass), and so
//    do ambient_occlusion, bloom and god_rays (their bytes are written into the game's render settings object and its post-effect
//    slots, see section 2) and ssr (an entry hook answers for the game: it overwrites that byte every frame). cloud_shadows applies at
//    the next start.
//
// 3. [xc1de] grass_distance: the map's own grass distances, scaled as each area loads (entry hooks on the chunk decompressors) and
//    live when the setting changes (see section 3). The few map props listed in prop_distance.cpp follow it (issue 0137).
//
// 4. The sun-shadow resolve's filter constants under [gfx] shadow_scale 2 / 4 (issue 0046, section 4).
//
// D1 / D2 (carried, development only; both need [debug] enabled = 1): XC1DE_GFX_POKE_FILE=<path>, a text file of guest memory
//    writes re-read every 500 ms (format at section D1), and XC1DE_GFX_FADE_PROBE=1, the instanced draw groups' distance fade.
#include "features/gfx_ns2.h"

#include "features/fx_arena.h"
#include "features/fx_arena_rules.h"
#include "features/grass_cull.h"
#include "features/grass_draw.h"
#include "features/prop_distance.h"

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
#include <map>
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
#include "nxrt/config_value.h"
#include "nxrt/dispatch.h"
#include "nxrt/gfx_tuning.h"
#include "nxrt/hooks.h"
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
    // Removed in issue 0115, both without a visible effect: post_aa (AntiAliasing: the main view always runs the game's DLSS path, turned on
    // again every frame by fn 0x6edb20, which skips that pass) and transparency_res (TransReduction=off changes which depth buffer the
    // effects read, not their size; the size, trans_red_sclX/Y = 1, leaves the haze out of the top left quarter: issue 0118).
    // Post effects (console state in the comment).
    named_toggle(ov, "ambient_occlusion", "tssao", true);         // on: temporal SSAO
    named_toggle(ov, "ssr", "ssr", true);                         // on: screen-space reflections
    named_toggle(ov, "bloom", "bloom", true);                     // on
    named_toggle(ov, "god_rays", "godray", true);                 // on: light shafts
    named_toggle(ov, "lens_flare", "lensFlare", false);           // off; parsed, but no reader of it was found in main (likely no effect)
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

// The add-on content's own lib_nx.ini, empty when there is none. The Switch 2 upgrade (add-on 0100ff500e34b001) carries a full set of the
// game's assets, and the game reads this file from there, not from its RomFS (issue 0115); its values differ (dynamic resolution, shadowHalf).
inline std::filesystem::path find_aoc_lib_nx() {
    namespace fsys = std::filesystem;
    if (!nxrt::config_get_bool("aoc", "list", true)) return {};
    std::error_code ec;
    const fsys::path aoc = fsys::absolute(path_from_utf8(nxrt::config_get_str("aoc", "dir", "game/dlc")), ec);
    std::vector<fsys::path> found;
    if (!ec && fsys::is_directory(aoc, ec))
        for (fsys::directory_iterator it(aoc, ec), end; !ec && it != end; it.increment(ec))
            for (const fsys::path &romfs : {it->path() / "romfs", it->path() / "0" / "romfs"}) {   // the layouts fs.cpp aoc_image serves
                std::error_code e2;
                const fsys::path f = romfs / "monolib" / "shader" / "lib_nx.ini";
                if (fsys::is_regular_file(f, e2)) {
                    found.push_back(f);
                    break;
                }
            }
    std::sort(found.begin(), found.end());
    return found.empty() ? fsys::path() : found.front();
}

// The lib_nx.ini the game reads without our layers, found once: the add-on content's, else the RomFS's (find_lib_nx_source). With
// `romfs_only` always the RomFS's. False, with *why, when it cannot be read.
inline bool read_game_lib_nx(std::string *text, std::string *why, bool romfs_only = false) {
    static const std::filesystem::path aoc = find_aoc_lib_nx();
    static const LibNxSource game = find_lib_nx_source();
    LibNxSource src = game;
    if (!romfs_only && !aoc.empty()) {
        src.ok = true;
        src.file = aoc;
    }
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

// Writes one changed lib_nx.ini into work/xc1de_gfx/<folder> and registers that folder as a layer: over the game's RomFS, or (`aoc`) over the
// add-on content, each from its own file.
inline void prepare_lib_nx_layer(const Overrides &ov, bool aoc) {
    namespace fsys = std::filesystem;
    std::error_code ec;
    const fsys::path layer = fsys::absolute(fsys::path(L"work") / L"xc1de_gfx" / (aoc ? L"aoc_romfs" : L"romfs"), ec);
    const fsys::path out_file = layer / "monolib" / "shader" / "lib_nx.ini";
    if (ov.empty() || (aoc && find_aoc_lib_nx().empty())) {
        // Nothing set: the game reads its own file. A file left by an earlier run is removed so it cannot be mistaken for a live one.
        if (fsys::exists(out_file, ec)) fsys::remove(out_file, ec);
        return;
    }
    std::string text, why;
    if (!read_game_lib_nx(&text, &why, !aoc)) {
        NXLOG_W("xc1de", "graphics: %s: lib_nx.ini overrides not applied (the layer is skipped, the game reads the file it has)", why.c_str());
        // a file left by an earlier run must not stay on top of what the mods give
        if (fsys::exists(out_file, ec)) fsys::remove(out_file, ec);
        return;
    }
    if (!aoc) {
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
    NXLOG_I("xc1de", "graphics: %s lib_nx.ini rewritten (%d line(s) changed, %zu -> %zu bytes) into %s", aoc ? "the add-on's" : "the game's",
            changed, orig_size, text.size(), utf8_of(out_file).c_str());
    if (aoc)
        nxrt::services::fsapi::add_aoc_overlay(utf8_of(layer), "xc1de-graphics");
    else
        nxrt::services::fsapi::add_romfs_overlay(utf8_of(layer), "xc1de-graphics");
}

// Called from main() before the guest runs (an image is built at the guest's first mount of it).
inline void prepare_lib_nx() {
    const Overrides ov = lib_nx_overrides();
    prepare_lib_nx_layer(ov, false);
    prepare_lib_nx_layer(ov, true);
}

// ---- D1. XC1DE_GFX_POKE_FILE: live guest memory writes for finding the distance parameters ------------------------------------------

struct Poke {
    std::string line;       // as written, for the log
    std::string addr_expr;
    char type = 'f';        // f = f32, i = i32, u = u32, b = u8
    char op = '=';          // '=' hold value, '*' hold original x factor, '?' watch
    double value = 0;
};

inline size_t poke_size(char t) { return t == 'b' ? 1 : 4; }

inline bool poke_read(uint64_t a, char t, double *v) {
    if (!nxrt::mem::is_mapped(a, poke_size(t))) return false;
    switch (t) {
    case 'f': { float f; std::memcpy(&f, reinterpret_cast<const void *>(a), 4); *v = f; break; }
    case 'i': { int32_t i; std::memcpy(&i, reinterpret_cast<const void *>(a), 4); *v = i; break; }
    case 'u': { uint32_t u; std::memcpy(&u, reinterpret_cast<const void *>(a), 4); *v = u; break; }
    default: { uint8_t b; std::memcpy(&b, reinterpret_cast<const void *>(a), 1); *v = b; break; }
    }
    return true;
}

// Makes the page(s) writable when they are read-only data; refuses code. True when the write may go ahead.
inline bool poke_writable(uint64_t a, size_t n) {
    MEMORY_BASIC_INFORMATION mbi{};
    if (!VirtualQuery(reinterpret_cast<LPCVOID>(a), &mbi, sizeof mbi)) return false;
    const DWORD p = mbi.Protect & 0xff;
    if (p == PAGE_READWRITE || p == PAGE_WRITECOPY) return true;
    if (p == PAGE_EXECUTE || p == PAGE_EXECUTE_READ || p == PAGE_EXECUTE_READWRITE || p == PAGE_EXECUTE_WRITECOPY) {
        NXLOG_W("xc1de", "poke: 0x%llx is in a code page: refused", static_cast<unsigned long long>(a));
        return false;
    }
    const uint64_t page = a & ~0xfffull;
    const uint64_t len = ((a + n + 0xfff) & ~0xfffull) - page;
    if (!nxrt::mem::protect(page, len, nxrt::mem::Prot::RW)) {
        NXLOG_W("xc1de", "poke: cannot make 0x%llx writable", static_cast<unsigned long long>(a));
        return false;
    }
    NXLOG_I("xc1de", "poke: read-only page(s) at 0x%llx made writable", static_cast<unsigned long long>(page));
    return true;
}

inline void poke_write(uint64_t a, char t, double v) {
    switch (t) {
    case 'f': { const float f = static_cast<float>(v); std::memcpy(reinterpret_cast<void *>(a), &f, 4); break; }
    case 'i': { const int32_t i = static_cast<int32_t>(v); std::memcpy(reinterpret_cast<void *>(a), &i, 4); break; }
    case 'u': { const uint32_t u = static_cast<uint32_t>(v); std::memcpy(reinterpret_cast<void *>(a), &u, 4); break; }
    default: { const uint8_t b = static_cast<uint8_t>(v); std::memcpy(reinterpret_cast<void *>(a), &b, 1); break; }
    }
}

// <addr> := main+0xHEX | 0xHEX | [<addr>]+0xHEX | [<addr>]. False when it cannot be parsed or a pointer on the way is not mapped.
inline bool poke_resolve(const std::string &s, size_t &i, uint64_t main_base, uint64_t *out) {
    while (i < s.size() && s[i] == ' ') ++i;
    uint64_t a = 0;
    if (i < s.size() && s[i] == '[') {
        ++i;
        uint64_t inner = 0;
        if (!poke_resolve(s, i, main_base, &inner)) return false;
        while (i < s.size() && s[i] == ' ') ++i;
        if (i >= s.size() || s[i] != ']') return false;
        ++i;
        if (!nxrt::mem::is_mapped(inner, 8)) return false;
        std::memcpy(&a, reinterpret_cast<const void *>(inner), 8);
        if (!a) return false;
    } else if (s.compare(i, 5, "main+") == 0) {
        i += 5;
        a = main_base;
        char *end = nullptr;
        a += std::strtoull(s.c_str() + i, &end, 0);
        i = static_cast<size_t>(end - s.c_str());
        *out = a;
        return true;
    } else {
        char *end = nullptr;
        a = std::strtoull(s.c_str() + i, &end, 0);
        if (end == s.c_str() + i) return false;
        i = static_cast<size_t>(end - s.c_str());
        *out = a;
        return true;
    }
    while (i < s.size() && s[i] == ' ') ++i;
    if (i < s.size() && (s[i] == '+' || s[i] == '-')) {
        const bool neg = s[i] == '-';
        ++i;
        char *end = nullptr;
        const uint64_t off = std::strtoull(s.c_str() + i, &end, 0);
        i = static_cast<size_t>(end - s.c_str());
        a = neg ? a - off : a + off;
    }
    *out = a;
    return true;
}

inline std::vector<Poke> poke_parse(const std::string &text) {
    std::vector<Poke> out;
    std::istringstream in(text);
    std::string raw;
    while (std::getline(in, raw)) {
        std::string line = raw;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        line = trim_copy(line);
        if (line.empty()) continue;
        // The type is the first of the words f32/i32/u32/u8 after the address; the address may itself contain spaces inside [].
        static const char *kTypes[] = {" f32 ", " i32 ", " u32 ", " u8 "};
        static const char kCodes[] = {'f', 'i', 'u', 'b'};
        const std::string padded = line + " ";
        size_t at = std::string::npos;
        int which = -1;
        for (int t = 0; t < 4; ++t) {
            const size_t p = padded.find(kTypes[t]);
            if (p != std::string::npos && p < at) {
                at = p;
                which = t;
            }
        }
        if (which < 0) {
            NXLOG_W("xc1de", "poke: no type (f32 i32 u32 u8) in '%s': skipped", raw.c_str());
            continue;
        }
        Poke p;
        p.line = line;
        p.addr_expr = trim_copy(line.substr(0, at));
        p.type = kCodes[which];
        std::string rest = trim_copy(padded.substr(at + std::strlen(kTypes[which])));
        if (rest == "?") {
            p.op = '?';
        } else if (rest.compare(0, 2, "*=") == 0) {
            p.op = '*';
            p.value = std::atof(rest.c_str() + 2);
        } else if (!rest.empty() && rest[0] == '=') {
            p.op = '=';
            p.value = std::atof(rest.c_str() + 1);
        } else {
            NXLOG_W("xc1de", "poke: '%s' has no '= value', '*= factor' or '?': skipped", raw.c_str());
            continue;
        }
        out.push_back(std::move(p));
    }
    return out;
}

inline void arm_poke_file(uint64_t main_base) {
    const char *path = std::getenv("XC1DE_GFX_POKE_FILE");
    if (!path || !*path) return;
    if (!nxrt::config_debug_enabled()) {   // a development aid: only in debug mode ([debug] enabled)
        NXLOG_W("xc1de", "poke: XC1DE_GFX_POKE_FILE is set but debug mode is off ([debug] enabled = 1): ignored");
        return;
    }
    const std::string file = path;
    NXLOG_I("xc1de", "poke: watching %s (main at 0x%llx)", file.c_str(), static_cast<unsigned long long>(main_base));
    std::thread([file, main_base] {
        struct Held {
            char type = 'f';
            double original = 0;   // the value before the first write
            double last = 0;       // last value written or seen
            bool wrote = false;
            bool refused = false;   // the page could not be made writable: not tried again
            bool warned_rewrite = false;
        };
        std::string text;
        std::vector<Poke> pokes;
        std::map<std::pair<std::string, uint64_t>, Held> held;   // (line, resolved address) -> state
        std::map<std::string, bool> unresolved_logged;
        for (;;) {
            std::ifstream in(file, std::ios::binary);
            std::stringstream ss;
            if (in) ss << in.rdbuf();
            const std::string now = ss.str();
            if (now != text) {
                text = now;
                pokes = poke_parse(text);
                // Lines that went away put back what they replaced.
                for (auto it = held.begin(); it != held.end();) {
                    bool still = false;
                    for (const Poke &p : pokes)
                        if (p.line == it->first.first) still = true;
                    if (still) {
                        ++it;
                        continue;
                    }
                    // Only where our value is still there: a pointer that moved on may have left the address to something else.
                    double there = 0;
                    if (it->second.wrote && poke_read(it->first.second, it->second.type, &there) && there == it->second.last) {
                        poke_write(it->first.second, it->second.type, it->second.original);
                        NXLOG_I("xc1de", "poke: '%s' removed: 0x%llx back to %g", it->first.first.c_str(),
                                static_cast<unsigned long long>(it->first.second), it->second.original);
                    }
                    it = held.erase(it);
                }
                unresolved_logged.clear();
                NXLOG_I("xc1de", "poke: %zu line(s) from %s", pokes.size(), file.c_str());
            }
            for (const Poke &p : pokes) {
                size_t i = 0;
                uint64_t a = 0;
                double cur = 0;
                if (!poke_resolve(p.addr_expr, i, main_base, &a) || !poke_read(a, p.type, &cur)) {
                    if (!unresolved_logged[p.line]) {
                        unresolved_logged[p.line] = true;
                        NXLOG_W("xc1de", "poke: '%s' does not resolve to mapped memory (yet)", p.line.c_str());
                    }
                    continue;
                }
                const auto key = std::make_pair(p.line, a);
                auto it = held.find(key);
                if (it == held.end()) {
                    Held h;
                    h.type = p.type;
                    h.original = cur;
                    h.last = cur;
                    it = held.emplace(key, h).first;
                    if (p.op == '?') {
                        NXLOG_I("xc1de", "poke: watch '%s' at 0x%llx = %g", p.line.c_str(), static_cast<unsigned long long>(a), cur);
                        continue;
                    }
                }
                Held &h = it->second;
                if (p.op == '?') {
                    if (cur != h.last) {
                        NXLOG_I("xc1de", "poke: watch '%s' at 0x%llx: %g -> %g", p.line.c_str(), static_cast<unsigned long long>(a),
                                h.last, cur);
                        h.last = cur;
                    }
                    continue;
                }
                const double target = p.op == '*' ? h.original * p.value : p.value;
                double want = target;
                if (p.type == 'f') want = static_cast<float>(target);   // compare as the stored type
                if (cur == want) continue;
                if (h.wrote && !h.warned_rewrite) {
                    h.warned_rewrite = true;
                    NXLOG_I("xc1de", "poke: the game rewrote 0x%llx ('%s') to %g; holding %g", static_cast<unsigned long long>(a),
                            p.line.c_str(), cur, target);
                }
                if (h.refused) continue;
                if (!h.wrote && !poke_writable(a, poke_size(p.type))) {
                    h.refused = true;
                    continue;
                }
                poke_write(a, p.type, target);
                if (!h.wrote) {
                    NXLOG_I("xc1de", "poke: '%s' at 0x%llx: %g -> %g", p.line.c_str(), static_cast<unsigned long long>(a), cur, target);
                }
                h.wrote = true;
                h.last = want;   // as stored, so the removal check compares like with like
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
        }
    }).detach();
}

// ---- D2. XC1DE_GFX_FADE_PROBE=1: the instanced draw groups' distance fade (development only, log only) -------------------------------
// XC1 DE NS2 main (work/gfx/FINDINGS.md): fn 0x74ea60 draws the groups of a manager M = R + frame * 0x2040 + 0x10, where
// R = [[[[[[D+0x78]+0x11d0]+0x170]+8]+0x80]+0x18]+0x58 and frame = [[R]+0x393c]. M+0x1b20 holds up to 128 group pointers (count at
// M+0x1f20). A group G draws when [G+0x3f4] == 1, has [G+0x18] records of 0x1e0 bytes at [G+0x20], and each record carries the vec4s
// the shader gets as gFadeParamMul (+0x130) and gFadeParamCenter (+0x140). D, the frame object, is the argument of fn 0x67a90c, which
// nothing in main references directly; it is wrapped here in case it is called through a pointer (no re-lift). Every 2 s the groups
// are read and each group's first record is logged when it changes, with absolute addresses to try in XC1DE_GFX_POKE_FILE.
inline std::atomic<uint64_t> g_fade_frame_obj{0};
inline nxrt::GuestFn g_fade_orig_dispatch = nullptr;

inline void fade_wrap_dispatch(::Ctx *c) {
    if (!g_fade_frame_obj.load(std::memory_order_relaxed)) {
        g_fade_frame_obj.store(c->x[0], std::memory_order_relaxed);
        NXLOG_I("xc1de", "fade probe: frame object 0x%llx (main+0x67a90c is called through a pointer)",
                static_cast<unsigned long long>(c->x[0]));
    }
    if (g_fade_orig_dispatch) g_fade_orig_dispatch(c);
}

inline uint64_t fade_u64(uint64_t a) {
    uint64_t v = 0;
    if (a && nxrt::mem::is_mapped(a, 8)) std::memcpy(&v, reinterpret_cast<const void *>(a), 8);
    return v;
}

inline uint32_t fade_u32(uint64_t a) {
    uint32_t v = 0;
    if (a && nxrt::mem::is_mapped(a, 4)) std::memcpy(&v, reinterpret_cast<const void *>(a), 4);
    return v;
}

inline void arm_fade_probe(uint64_t main_base) {
    const char *on = std::getenv("XC1DE_GFX_FADE_PROBE");
    if (!on || !*on || *on == '0') return;
    if (!nxrt::config_debug_enabled()) {   // a development aid: only in debug mode ([debug] enabled)
        NXLOG_W("xc1de", "fade probe: XC1DE_GFX_FADE_PROBE is set but debug mode is off ([debug] enabled = 1): ignored");
        return;
    }
    g_fade_orig_dispatch = nxrt::fn_lookup(main_base + 0x67a90c);
    if (!g_fade_orig_dispatch) {
        NXLOG_W("xc1de", "fade probe: main+0x67a90c is not a lifted function of this build: not armed");
        return;
    }
    nxrt::fn_register(main_base + 0x67a90c, fade_wrap_dispatch);
    NXLOG_I("xc1de", "fade probe: main+0x67a90c wrapped; waiting for the frame object");
    std::thread([] {
        std::map<uint64_t, std::string> last;   // group -> what was logged
        int lines = 0;
        bool told_no_call = false;
        for (int tick = 0;; ++tick) {
            std::this_thread::sleep_for(std::chrono::seconds(2));
            const uint64_t d = g_fade_frame_obj.load(std::memory_order_relaxed);
            if (!d) {
                if (tick == 30 && !told_no_call) {
                    told_no_call = true;
                    NXLOG_W("xc1de", "fade probe: main+0x67a90c not called through a pointer after 60 s: it needs an entry hook");
                }
                continue;
            }
            uint64_t r = fade_u64(d + 0x78);
            for (uint64_t off : {0x11d0ull, 0x170ull, 0x8ull, 0x80ull, 0x18ull, 0x58ull}) r = r ? fade_u64(r + off) : 0;
            if (!r) continue;
            const int32_t frame = static_cast<int32_t>(fade_u32(fade_u64(r) + 0x393c));
            if (frame < 0 || frame > 7) continue;
            const uint64_t m = r + static_cast<uint64_t>(frame) * 0x2040 + 0x10;
            const int32_t n = static_cast<int32_t>(fade_u32(m + 0x1f20));
            if (n <= 0 || n > 128) continue;
            for (int32_t g = 0; g < n && lines < 4000; ++g) {
                const uint64_t grp = fade_u64(m + 0x1b20 + 8ull * static_cast<uint64_t>(g));
                if (!grp || !nxrt::mem::is_mapped(grp + 0x3f4, 1)) continue;
                const uint32_t cnt = fade_u32(grp + 0x18);
                const uint64_t recs = fade_u64(grp + 0x20);
                float mul[4] = {}, ctr[4] = {};
                if (cnt && recs && nxrt::mem::is_mapped(recs + 0x130, 0x20)) {
                    std::memcpy(mul, reinterpret_cast<const void *>(recs + 0x130), 16);
                    std::memcpy(ctr, reinterpret_cast<const void *>(recs + 0x140), 16);
                }
                char buf[320];
                std::snprintf(buf, sizeof buf,
                              "draw %u, %u record(s); rec0 FadeMul (%g %g %g %g) at 0x%llx, FadeCenter (%g %g %g %g) at 0x%llx",
                              static_cast<unsigned>(*reinterpret_cast<const uint8_t *>(grp + 0x3f4)), cnt, mul[0], mul[1], mul[2],
                              mul[3], static_cast<unsigned long long>(recs ? recs + 0x130 : 0), ctr[0], ctr[1], ctr[2], ctr[3],
                              static_cast<unsigned long long>(recs ? recs + 0x140 : 0));
                std::string &prev = last[grp];
                if (prev == buf) continue;
                prev = buf;
                ++lines;
                NXLOG_I("xc1de", "fade probe: group %d/%d at 0x%llx: %s", g, n, static_cast<unsigned long long>(grp), buf);
            }
        }
    }).detach();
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

// Reflections (issue 0115). lib_nx.ini's `ssr` alone does nothing in this build, at boot or live: the renderer's frame function
// (main+0x67a2c0) writes 1 into the main view's copy of the switch (slot 0, +0x492) every frame. The switch is read in one place, "are reflections drawn
// for this view" (main+0x70b5d0, x0 = slot, w0 = answer), which both users ask: the reflection passes (main+0x715d90) and the per-frame
// shader constants (main+0x74f2f0). With the option off the entry hook answers no, which is the game's own answer for views without them.
// Direct calls only: it needs the entryhook site (xc1de/sites/sites-main.txt); an exe lifted before it was added draws them always.
constexpr uint64_t kSsrQuery = 0x70b5d0;
inline std::atomic<bool> g_ssr_off{false};
inline std::atomic<uint32_t> g_ssr_hook{0};

inline int ssr_query_hook(::Ctx *c, uint64_t, void *) {
    if (!g_ssr_off.load(std::memory_order_relaxed)) return 0;
    c->x[0] = 0;
    return 1;
}

// The game asks every frame of a 3D scene: no call at all after a while means the exe has no such site. Checked when the option changes and
// at each area load (a setting saved as off arrives before the first frame). Said once.
inline void check_ssr_site() {
    static std::atomic<bool> said{false};
    if (!g_ssr_off.load() || !g_live_main.load() || nxrt::hook_site_calls(nxrt::HookKind::Entry) <= 100000 ||
        nxrt::hook_calls(g_ssr_hook.load()) != 0 || said.exchange(true))
        return;
    NXLOG_W("xc1de", "graphics: reflections cannot be turned off: this game exe was built before the option's hook (run Set up in the launcher)");
}

inline void update_ssr_switch() {
    bool off = false;
    for (const auto &kv : lib_nx_overrides())
        if (iequal(kv.first, "ssr")) off = !iequal(kv.second, "on");
    if (g_ssr_off.exchange(off) != off) NXLOG_I("xc1de", "graphics: reflections %s", off ? "off" : "on");
    check_ssr_site();
}

// Writes the live switches as the player's lib_nx.ini with the current settings has them. Called on the UI thread after a save.
inline void apply_live_switches() {
    update_ssr_switch();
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
inline constexpr const char *kOffValues[] = {"console", "off"};
inline constexpr const char *kDistValues[] = {"1", "1.5", "2", "3", "4", "6", "8"};
inline constexpr const char *kDistZh[] = {"主机原版", "1.5 倍", "2 倍", "3 倍", "4 倍", "6 倍", "8 倍"};
inline constexpr const char *kDistEn[] = {"Console", "1.5x", "2x", "3x", "4x", "6x", "8x"};
inline constexpr const char *kDenseValues[] = {"auto", "1", "1.5", "2", "2.5", "3", "4"};
inline constexpr const char *kDenseZh[] = {"随草地距离", "主机原版", "1.5 倍", "2 倍", "2.5 倍", "3 倍", "4 倍"};
inline constexpr const char *kDenseEn[] = {"Auto (follows Grass distance)", "Console", "1.5x", "2x", "2.5x", "3x", "4x"};
inline constexpr const char *kOffZh[] = {"开启 (主机原版)", "关闭"};
inline constexpr const char *kOffEn[] = {"On (console)", "Off"};

inline constexpr nxrt::play::GameOption kGfxOptions[] = {
    {"xc1_shadow_scale", "gfx", "shadow_scale", "阴影分辨率", "Shadow resolution",
     "放大阴影贴图，阴影边缘更清晰稳定。2 倍约多占 200 MB 显存；4 倍约多占 800 MB，繁忙场景的 GPU 开销明显增加。实时生效。",
     "Draws the shadow maps larger for sharper, steadier shadow edges. 2x needs about 200 MB more video memory; 4x about 800 MB "
     "more and noticeably more GPU time in busy areas. Applies live.",
     kScaleValues, kScaleZh, kScaleEn, 3, true},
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
    {"xc1_grass_distance", "xc1de", "grass_distance", "草地距离", "Grass distance",
     "草、花与散落小石块延伸到离镜头更远处：身边茂密的高草从 1.5 倍起范围扩大一半，远处的稀疏草丛最多延伸到 4 倍，巨神胎内的发光茎草也随之延伸（最多 4 倍）；6 倍与 8 倍让远处的草叶在更远处"
     "保持原大小。越高越占用 CPU 与 GPU，草多的地方尤甚。实时生效：移动或转动镜头后，草会铺到新的距离；若区域以 1 倍载入，身边的茂密草地在下次载入区域时才扩大。",
     "Grass, flowers and small scattered rocks reach further from the camera: the dense, tall grass around you reaches half "
     "again as far from 1.5x, the sparse tufts reach further up to 4x, as do the glowing stalks in Bionis' Interior, and 6x / 8x keep far blades full-size further out. Higher costs CPU "
     "and GPU time, most in grassy areas. Applies live: move or turn the camera and the grass fills out to the new distance (the "
     "dense grass widens from the next area load if the area was loaded at 1x).",
     kDistValues, kDistZh, kDistEn, 7, true},
    {"xc1_grass_dense", "xc1de", "grass_dense", "茂密草地范围", "Dense grass range",
     "身边茂密高草的范围，与草地距离无关：「随草地距离」时它最多跟到 1.5 倍；其余选项固定为所选倍数。超过 1.5 倍时游戏启动时会预留更多内存（2 倍约 +29 MB，"
     "4 倍约 +57 MB 内存），因此要调到比本次启动时更大的范围需重启；更小的范围随移动生效。范围越大越占用 CPU 与 GPU，草多的地方尤甚。",
     "How far the dense, tall grass around you reaches, independent of Grass distance: Auto follows it up to 1.5x, the other steps are "
     "fixed. Past 1.5x the game reserves more memory as it starts (about 29 MB more at 2x, 57 MB at 4x), so a range larger than this "
     "start's needs a restart; a smaller one applies as you move. A larger range costs more CPU and GPU time, most in grassy areas.",
     kDenseValues, kDenseZh, kDenseEn, 7, true},
    {"xc1_cloud_shadows", "xc1de", "cloud_shadows", "云影", "Cloud shadows", "地面上移动的云影。重启后生效。",
     "Moving cloud shadows on the ground. Takes effect after a restart.", kOffValues, kOffZh, kOffEn, 2, false},
};

// Which kGfxOptions entries the F1 page lists (issue 0033): only options confirmed to work. The others stay readable as ini keys, so each
// can be tested and set to true here once confirmed. Same order as kGfxOptions.
inline constexpr bool kGfxVerified[] = {
    true,    // shadow_scale
    true,    // ambient_occlusion (user verified 2026-12-13)
    true,    // ssr (issue 0115: the reflection passes go and come back live, the picture changes on the water only)
    true,    // bloom (user verified 2026-12-13)
    false,   // god_rays (issue 0115: no scene with light shafts found yet to check it in)
    true,    // grass_distance (user verified 2026-12-13 up to 4x, issues 0032/0037; 6x / 8x listed for the user to verify, issue 0039)
    true,    // grass_dense (issue 0056: listed for the user to verify)
    false,   // cloud_shadows (issue 0115: no area with a cloud texture found yet to check it in)
};
static_assert(sizeof kGfxVerified / sizeof kGfxVerified[0] == sizeof kGfxOptions / sizeof kGfxOptions[0], "one flag per option");

inline void grass_post();         // section 3
inline bool g_grass_live_armed();   // section 3

inline void option_saved(const nxrt::play::GameOption &o, const char *value) {
    if (!std::strcmp(o.section, "gfx") && !std::strcmp(o.key, "shadow_scale")) {
        const int v = std::atoi(value);
        nxrt::gfx::tuning().shadow_scale.store(v >= 4 ? 4 : v >= 2 ? 2 : 1);
        NXLOG_I("xc1de", "graphics: shadow resolution %s (live: shadow maps are remade the next time they are drawn)", value);
        return;
    }
    if (!std::strcmp(o.key, "grass_dense")) {
        NXLOG_I("xc1de", "graphics: grass_dense = %s: %s", value, g_grass_live_armed() ? "applies live (as the camera moves); a range above the one reserved at start waits for a restart"
                                                                                       : "applies at the next area load");
        grass_post();
        return;
    }
    if (!std::strcmp(o.key, "grass_distance")) {
        NXLOG_I("xc1de", "graphics: grass_distance = %s: %s", value,
                g_grass_live_armed() ? "applies live (as the camera moves) and as each area loads" : "applies at the next area load");
        grass_post();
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
        g.options_title_zh = "高级画面";
        g.options_title_en = "Advanced graphics";
        // F1 lists the verified options; the dev panel (debug mode) also gets the others, so they can be tried and A/B-compared
        // there before they are marked verified.
        static nxrt::play::GameOption shown[sizeof kGfxOptions / sizeof kGfxOptions[0]];
        static nxrt::play::GameOption unverified[sizeof kGfxOptions / sizeof kGfxOptions[0]];
        int n = 0, u = 0;
        for (size_t i = 0; i < sizeof kGfxOptions / sizeof kGfxOptions[0]; ++i)
            (kGfxVerified[i] ? shown[n++] : unverified[u++]) = kGfxOptions[i];
        g.graphics_options = shown;
        g.graphics_option_count = n;
        g.dev_options = u ? unverified : nullptr;
        g.dev_option_count = u;
        g.option_saved = &option_saved;
        return g;
    }();
    return gp;
}

// Called from main(): the live part needs main's base (nothing is read or written until the player saves an option).
inline void arm_live(uint64_t main_base) {
    g_live_main.store(main_base);
    g_ssr_hook.store(nxrt::hook_add_entry(main_base + kSsrQuery, &ssr_query_hook));
    update_ssr_switch();
}
// ---- 3. Grass distance ------------------------------------------------------------------------------------------------------------
// XC1 DE keeps it per map, as data (work/gfx/FINDINGS.md, "Map distances"; layouts as in the open-source xc3_lib, checked on every map
// of the game with work/gfx/maps_survey.py): the foliage chunk of a map's .wismda (/seamwork/mpfmap/<map>/bin) carries the grass
// grid's group radii (how far around the camera grass is placed: 10 to 300) and a table of grass and scatter layers, 0x18 bytes each,
// with each model's fade distance at +0xc (see foliage_layout). The chunk reaches the game through one chunk reader: the chunk's xbc1
// header is read, then fn 0x982c40 (zlib) or 0x982de0 (the other codec) decompresses it into its buffer: x3 = the header (name at
// +0x14, decompressed size at +8), x4 = the buffer, w0 = 0 on success. They are reached by direct calls only, so they are entry hook
// sites (xc1de/sites/sites-main.txt: Set up re-lifts main once). The hook runs the function itself, scales the distances in the
// buffer before the game parses it, and keeps the buffer's address and the console values.
// The game never copies them: every frame fn 0x69f7c0 reads each layer's fade distance and fn 0x69fc60 each group's radius straight
// from that buffer (issue 0032). So a change applies live, and each group places grass out to its new radius the next time the camera
// enters another grid cell (10 to 40 units: a step or a turn of the camera).
// Live writes are made only by the game thread that owns the buffer, at a point where it cannot be unloaded (issue 0032 finding 6b):
// M = the map streaming object (vtable 0xbbaef8), F = one of its foliage models, B = F's block in M's stream pool.
//   - Slot 2 (fn 0x6c5a00, M's per-frame update, the game loop): the grass reads, the foliage load-complete callback and the
//     stream-out of a foliage model (fn 0x6ce890 -> fn 0x72fb40, which frees B into M's pool) all run inside it. The wrapper writes
//     M's chunks before calling it, so a write never overlaps a stream-out or a grass read.
//   - The load-complete callback (fn 0x6d0e50, entry 3 of the member-function table 0xbf5580; x0 = M, x1 = the request, F = [x1+8],
//     w2 bit 0 = success) binds a chunk the hook recorded to (M, F, B): F holds B at [F+0x18], B the buffer at [B+0x18], and F's
//     parsed data points at it from [F+0x30]. A chunk is written only while all three still hold (checked before each write).
//   - Slot 3 (fn 0x6c6520) can stream out too: while it runs, M counts as busy and slot 2 does not write.
//   - Slots 0 / 1 / 8 (fn 0x6c4450 / 0x6c45e0 / 0x6c47e0: M's destructors and its unload-all) drop M's chunks before they run (M's
//     pool goes back to the allocator and its pages may be unmapped).
//   Every way into an unload goes through those five slots (no direct calls to them, but the deleting destructor's to slot 0), and
//   the callback is reached through its table only: fn_register wraps them like fx_arena.cpp's draw thunk (no hook site, no re-lift).
//   The F1 page and the watcher only post the wanted factor (g_grass_want + g_grass_gen); g_fol_mu is never held across game code.
//   [xc1de] grass_distance = 1 .. 8  how far grass, flowers and scattered rocks are drawn
// (draw_distance and lod_distance, the prop LOD tables of /seamwork/inst/out/*.te, were removed in issue 0032: no visible effect, the
// far scenery is terrain and map models they did not reach. The culling nodes of the placement chunks keep the console's distances too,
// which 0032 did not know: prop_distance.cpp writes both, for the few props it lists.)
constexpr uint64_t kChunkInflate = 0x982c40, kChunkZstd = 0x982de0;
constexpr uint64_t kGrassLevelObj = 0xc0fd10;   // fn 0x675bb0 returns [main+0xc0fd10]; fn 0x69fc60 adds its [+0x3b18] to each level
constexpr uint64_t kMapVtable = 0xbbaef8;       // M's vtable (slots 0, 1, 2, 3, 8: 0x6c4450, 0x6c45e0, 0x6c5a00, 0x6c6520, 0x6c47e0)
constexpr uint64_t kLoadCb = 0x6d0e50;          // at 0xbf55b0, entry 3 of the member-function table 0xbf5580 (16 bytes each)
constexpr float kGrassGridMax = 300.f;
constexpr float kGrassFactorMax = 8.f;
constexpr float kGrassBitmapRadius = 570.f;    // the 0x2000-byte cell bitmap holds fn 0x6a46e0's grid below it (section 3, issue 0039)
constexpr float kGrassFineRadius = 40.f;
// Issue 0037 (reopened): the dense ring and the per-frame cost.
//  - The dense ring is a kind-3 group on 5-unit cells (cell select +5 neither 1 nor 2), whose radius fn 0x6a3ba0 replaces by 50
//    (0x6a3c6c): nothing in the data moves it. At chunk load, when the dense factor d = min(f, kGrassDenseMax) is above 1, the group
//    is converted to 10-unit cells (+5 = 1: fn 0x6a3ba0 then reads the data radius) with the level doubled (the same 0.71-unit sample
//    spacing) and radius 50 x d. Live, only its radius changes (50 x d, 50 at x1): a live change of its cell size would leave the
//    placed 5-unit cells outside the bitmap (finding 12). A chunk loaded with d = 1 keeps its 5-unit group until the next area load.
//    Without fx_arena.cpp's pool blocks d is capped at kGrassDenseConsolePool by the game's cell pool (0x380000 bytes, sized for the
//    console's ring; [xc1de] grass_probe shows its free bytes): walking in Colony 9 at x4 it used ~0.9 MiB at x1, ~1.6 MiB with
//    d = 1.5 and all of it at moments with d = 2 (cells then fill in late; issue 0037, walk_grass.tt runs). With them (issues 0057,
//    0064) the limit was game-thread time in the group's draw, fn 0x6aa520 lifted: 3.6 ms a frame at d = 2, 4.5 ms at d = 3 walking in
//    Colony 9; issue 0060's native draw takes ~1/14 of that.
//  - The sparse groups' radii and the layer fade distances grow at most x4 (kGrassSparseMax): their per-frame instance lists
//    (fn 0x6a00c0 -> 0x6a87e0, fn 0x742de0 -> 0x6a6ec0) follow what is placed, and past x4 they add game-thread time and only tiny far
//    tufts. The material fade ends (a shader constant, no per-frame cost) keep the full factor.
constexpr float kGrassSparseMax = 4.f;
// Issues 0057 / 0064: with fx_arena.cpp's pool blocks and the 24 MiB instance stream (its rules 6-8, reserved behind [memory]
// grass_dense, issue 0056) the ring may pass 1.5x. Measured with pool_grass.tt in Colony 9 only, with issue 0060's native draw (issue 0064):
// x2.5 / x3 / x4 all held the 116 fps present rate (dense draw 0.58 / 0.66 / 0.67 ms a frame walking level, game thread 4.7 / 4.8 /
// 5.0 ms), pool in use ~3.1 / ~3.5 / ~5.1 MiB of 10.5, frame instances 36151 / 38241 / 46644. The limit is the u16 instance count of a
// list (0x6a88c8 / 0x6aa620), not guarded at run time: x3 adds 6 % to x2.5's instances (far grass fades out), x4 22 %. A map covered
// with grass could pass 65535. Measured on Gaur Plain (fixture gaur-plain, ma0301, x2.5, perf_rotate.tt, issue 0064 run 20261215-200718):
// at most 43939 instances in a frame, so under 44k per call (a call's list is a part of the frame's): 21k under the u16. The cap stays at
// x2.5 (36k in Colony 9, 44k on Gaur Plain) and a debug key; a setting for more needs its own measurement (issue 0056).
constexpr float kGrassDenseMax = 4.0f;
constexpr float kGrassDenseConsolePool = xc1de_fx_arena::kDenseConsolePool;   // what the game's own cell pool and stream hold
constexpr float kGrassDenseRadius = 50.f;   // fn 0x6a3ba0's radius for 5-unit cells (0x6a3c6c: mov w13, #0x42480000)
inline nxrt::GuestFn g_chunk_orig[2] = {nullptr, nullptr};
inline thread_local bool t_in_chunk = false;
inline std::atomic<bool> g_chunk_seen{false};
inline uint64_t g_grass_main = 0;
inline const nxrt::ConfigValue<std::string> g_grass_cfg{"xc1de", "grass_distance", "1"};
inline const nxrt::DebugFlag g_grass_probe{"xc1de", "grass_probe"};   // issue 0032: the grass cell pool, once a second (debug mode)
inline const nxrt::DebugFlag g_grass_trace{"xc1de", "grass_trace"};   // issue 0032: the thread and M of each wrapped slot, once
// [xc1de] grass_hold_s (debug mode, issue 0037 review): the end of a forced hold, steady-clock ns (0: none). Set once at arm.
inline int64_t g_grass_hold_end = 0;

// The largest factor the effect arena covers (issue 0039). The grass of a frame takes one 8-byte list entry per drawn instance
// (fn 0x6a70a8 / 0x6a73c8 append each to one list through main+0x6a8640 .. 0x6a8760, 64 to a block) plus a fixed 0x58 bytes per
// layer (main+0x69fa40). An instance is drawn only within its layer's fade distance and its group's placed cells, and both grow
// at most f times, so a frame at factor f needs at most f^2 times the console's grass, whose whole frame fits the game's 128 KiB.
// The grid fills out in a single frame once the camera enters another cell, so a live x1 -> x8 jump meets the full size at once:
// an arena of S bytes therefore holds f <= sqrt(S / 128 KiB) without its slack (2 MiB: x4; 8 MiB, the default: x8).
inline float grass_arena_max() {
    const uint64_t s = xc1de_fx_arena::size();
    return s ? static_cast<float>(std::sqrt(static_cast<double>(s) / 131072.0)) : kGrassFactorMax;   // not armed: grass_allowed holds it
}

// [xc1de] grass_distance as a factor, 1 .. 8 (1 also for empty / console / not a number), at most what the effect arena covers.
inline float grass_setting() {
    const std::string v = trim_copy(g_grass_cfg.get());
    if (v.empty() || iequal(v, "console")) return 1.f;
    char *end = nullptr;
    const double d = std::strtod(v.c_str(), &end);
    if (end == v.c_str() || !std::isfinite(d)) {
        static std::atomic<bool> told{false};
        if (!told.exchange(true)) {
            NXLOG_W("xc1de", "graphics: [xc1de] grass_distance = %s is not a number: console distance", v.c_str());
        }
        return 1.f;
    }
    const float f = static_cast<float>(std::clamp(d, 1.0, static_cast<double>(kGrassFactorMax)));
    const float cap = (std::max)(1.f, grass_arena_max());
    if (f > cap) {
        static std::atomic<bool> told{false};
        if (!told.exchange(true)) {
            NXLOG_W("xc1de", "graphics: [xc1de] grass_distance = %.2g needs a %u KiB effect arena ([xc1de] fx_arena_kb): x%.2g with "
                    "this one", static_cast<double>(f), static_cast<unsigned>(f * f * 128.f), static_cast<double>(cap));
        }
        return cap;
    }
    return f;
}

// The factor grass may have now: more grass overflows the game's own effect arena (issue 0026: a crash in the effect renderer), so
// above 1 it needs the enlarged one in place (fx_arena.cpp rule 5: its pool reserved, a block ready for the next renderer, none on the
// game's arena). Until then the console's; the watcher posts a new pass once the arena holds.
// The enlarged arena in place for grass: fx_arena's enlarged(), and past the forced hold of [xc1de] grass_hold_s (debug mode: the
// path of an area loaded while grass is held, which a normal boot does not reach: the arena is in place before the first map loads).
inline bool grass_arena_ready() {
    if (!xc1de_fx_arena::enlarged()) return false;
    return !g_grass_hold_end || std::chrono::steady_clock::now().time_since_epoch().count() >= g_grass_hold_end;
}
inline float grass_allowed(float want, bool *held = nullptr) {
    const bool h = want != 1.f && !grass_arena_ready();
    if (held) *held = h;
    return h ? 1.f : want;
}

// Guest memory that may be unmapped at any moment (the probe reads the renderer's X from its own thread): ReadProcessMemory fails
// instead of faulting.
inline bool guest_read(uint64_t a, void *out, size_t n) {
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<LPCVOID>(a), out, n, &got) && got == n;
}

inline uint32_t chunk_u32(const uint8_t *d, uint64_t o) { uint32_t v; std::memcpy(&v, d + o, 4); return v; }
inline float chunk_f32(const uint8_t *d, uint64_t o) { float v; std::memcpy(&v, d + o, 4); return v; }
inline void chunk_put(uint8_t *d, uint64_t o, float v) { std::memcpy(d + o, &v, 4); }
inline uint64_t guest_u64(uint64_t a) { uint64_t v; std::memcpy(&v, reinterpret_cast<const void *>(a), 8); return v; }

// The foliage chunk: FoliageModelData +8 -> T = {layer count, 0x20, ...} with the layers (0x18 bytes) from +0x20, distance at +0xc.
// That distance only fades each grass model (fn 0x69f7c0 passes it to fn 0x6a6d80). What decides how far grass is placed at all is
// the grass grid (fn 0x69e940 sets it up, fn 0x69fc60 runs it every frame): G = T + [T+0x1c] = {group count, records offset from T,
// ..., -13 at +0x3c}, and per group a 12-byte record {u8 level, u8 kind, .., f32 radius at +8}. Around the camera, the cells
// (10/20/40 units, from the level) within the radius are filled with grass (fn 0x6a2fc0, 0x6a3ba0, 0x6a46e0). Colony 9: 10, 30, 30,
// 30; Gaur Plain: 120, 100, 100, 10 and 30 x6; the largest anywhere is 300. The cell walk grows with (radius / cell)^2, and the
// smallest cell is 10, so a radius is raised to at most 300 at every factor (the largest grid the game draws on console), and at
// most x4 (issue 0037: x6 / x8 raise only the material ends). The cell bitmap is a fixed buffer (issue 0039): X0 = [X+0x7140] (X = [grid+0x168]) is the 0x3a5a20-byte block X's constructor
// makes (main+0x6d91d0); the bitmap is its first 0x2000 bytes and the cell pool starts right after it ([X+0x130] = X0+0x2000,
// one free node of 0x380000 bytes, up to the effect arena at X0+0x382000). Each cell function clears and indexes it for its own
// group: n = 2 * (int)(radius / cell) + 1 cells a side, the memset rounded up to 32 bytes. fn 0x6a2fc0 (at 0x6a3194) and 0x6a3ba0
// (0x6a3d74) use n^2 bits; fn 0x6a46e0 (10-unit cells, memset at 0x6a4954) n^2 x k bits, k = 2 (radius <= 60), 3 or 4 (up to
// 100, by level), 4 or 5 (above, by level: 5 when level + bias > 6). At radius 600 that is 121^2 x 5 bits, about 9150 bytes: past the
// 0x2000 into the pool's first free node, whose link the set bits then corrupt (run 20261214-001745: the title map at x8 crashed
// in fn 0x6a46e0 at 0x6a6370 following a link of 0x7f80000000). n^2 x 5 bits fit 0x2000 bytes for n <= 113: radius < 570
// (kGrassBitmapRadius). 300 uses 2336 bytes. kind 3's 5-unit cells come only with its radius forced to 50 (the dense ring: converted to
// 10-unit cells at load, see kGrassDenseMax).
// When the cell pool runs out, the cell function stops placing, marks the camera as moved (fn 0x6a3b10: -10000 into the saved
// position) and walks again the next frame; cells already placed stay and nothing is written past the pool.
// Which cell function runs a kind-2 group depends on its radius: fn 0x6a46e0 (10-unit cells) when level + [[main+0xc0fd10]+0x3b18]
// >= 6 and radius >= 40, else fn 0x6a2fc0 (cells from the level), and both keep the group's cells (cell index in their own unit,
// +0x14/+0x16) and index the bitmap with them. So a live change never moves a group across that line: it waits for the next load.
struct FoliageLayout {
    uint64_t t = 0, layers = 0, recs = 0, groups = 0;
    uint64_t mats = 0, nmats = 0, nbad = 0;   // the grass materials' records (0x34 bytes: fade start +0x18, end +0x1c), 0 when not usable
};
inline bool grass_mat_ok(const uint8_t *d, uint64_t rec) {
    const float s0 = chunk_f32(d, rec + 0x18), e0 = chunk_f32(d, rec + 0x1c);
    return std::isfinite(s0) && std::isfinite(e0) && s0 >= 0 && s0 <= e0 && e0 <= 100000.f;
}
inline bool foliage_layout(const uint8_t *d, uint64_t n, FoliageLayout *out) {
    if (n < 0x40) return false;
    const uint64_t t = chunk_u32(d, 8);
    if (t + 0x20 > n) return false;
    const uint64_t cnt = chunk_u32(d, t), off = chunk_u32(d, t + 4);
    if (off != 0x20 || cnt == 0 || cnt > 256 || t + off + 0x18 * cnt > n) return false;
    for (uint64_t i = 0; i < cnt; ++i) {
        const float v = chunk_f32(d, t + 0x20 + 0x18 * i + 0xc);
        if (!std::isfinite(v) || v < 0 || v > 100000.f) return false;
    }
    // The grid, when it is the layout above (every map but ma12's has it): checked whole before anything is written.
    const uint64_t g = t + chunk_u32(d, t + 0x1c);
    uint64_t gc = 0, gr = 0;
    if (g + 0x40 <= n && chunk_u32(d, g + 0x3c) == 0xfffffff3u) {
        gc = chunk_u32(d, g);
        gr = t + chunk_u32(d, g + 4);
        if (gc > 64 || gr + 12 * gc > n) gc = 0;
        for (uint64_t i = 0; i < gc; ++i) {
            const float r = chunk_f32(d, gr + 12 * i + 8);
            if (!std::isfinite(r) || r < 0 || r > 100000.f) gc = 0;
        }
    }
    // The materials (issue 0037): MT = chunk + [chunk+4], records at MT + [MT+0x10], count [MT+0x14]. Their fade end is the dense ring.
    // Anything unexpected leaves them alone; the rest keeps working.
    uint64_t mr = 0, mc = 0;
    const uint64_t mt = chunk_u32(d, 4);
    if (mt + 0x18 <= n) {
        const uint64_t c = chunk_u32(d, mt + 0x14), ro = mt + chunk_u32(d, mt + 0x10);
        if (c > 0 && c <= 256 && ro + 0x34 * c <= n) {
            mr = ro, mc = c;   // a bad record is skipped alone (foliage_record counts and logs them)
        }
    }
    *out = {t, cnt, gc ? gr : 0, gc, mr, mc};
    return true;
}
// A layer's fade distance: scaled, at most x4 (issue 0037).
inline float grass_layer(float v0, float f) { return v0 >= 2.f ? v0 * (std::min)(f, kGrassSparseMax) : v0; }
// Scaled, at most 300 at every factor (issue 0039: past ~570 fn 0x6a46e0's bitmap runs into the cell pool), or the console's own
// when it is larger.
static_assert(kGrassGridMax < kGrassBitmapRadius, "the grid cap must fit the game's cell bitmap (section 3)");
inline float grass_scaled(float v0, float f) { return v0 >= 2.f ? (std::min)(v0 * f, (std::max)(v0, kGrassGridMax)) : v0; }
// A (sparse) group radius, at most x4 (issue 0037). Every write, at load and live, goes through here.
inline float grass_radius(float r0, float f) { return grass_scaled(r0, (std::min)(f, kGrassSparseMax)); }
// The dense ring's factor and radius (a converted kind-3 group, see kGrassDenseMax); 50 x d stays below 300.
// [xc1de] grass_dense (issue 0056, "Dense grass range") is the ring's reach on its own: "auto" (the default) follows grass_distance up
// to 1.5x, as before; a number 1 .. 4 is the factor whatever grass_distance is. Past kGrassDenseConsolePool only with fx_arena.cpp's
// rules 6-8 in place, up to the range reserved at start (the memory is worked out from the setting then: a larger one set later waits
// for a restart), and past 2.5x only while the host draw and cull run: the game counts a list's instances in a u16 (fn 0x6a88c8 /
// 0x6aa620), the host versions do not let it wrap (grass_draw.cpp, grass_cull.cpp). The ring's game-thread cost grows with its area
// (fn 0x6aa520, issue 0060).
inline const nxrt::ConfigValue<std::string> g_grass_dense_cfg{"xc1de", "grass_dense", "auto"};
inline double grass_dense_setting() {   // 0 = auto
    const std::string v = trim_copy(g_grass_dense_cfg.get());
    return xc1de_fx_arena::rules::parse_dense(v.c_str());
}
inline float grass_dense_cap() {
    const double reserved = xc1de_fx_arena::dense_reserved_range();   // 0 until everything is reserved and every X holds its blocks
    const bool host = xc1de_grass_draw::active() && xc1de_grass_cull::active();
    double cap = reserved > kGrassDenseConsolePool ? reserved : kGrassDenseConsolePool;
    if (!host && cap > 2.5) cap = 2.5;
    cap = (std::min)(cap, static_cast<double>(kGrassDenseMax));
    // The ring's lists take the same effect arena as the grass (an instance is 8 bytes of it, grass_arena_max): the explicit range is
    // limited by it as grass_setting() is.
    const double arena = (std::max)(1.0, static_cast<double>(grass_arena_max()));
    if (cap > arena) {
        static std::atomic<bool> told_a{false};
        if (!told_a.exchange(true))
            NXLOG_W("xc1de", "graphics: [xc1de] grass_dense = %.3g needs a %u KiB effect arena ([xc1de] fx_arena_kb): x%.3g with this one",
                    cap, static_cast<unsigned>(cap * cap * 128.0), arena);
        cap = arena;
    }
    static std::atomic<int> told{-1};
    static std::atomic<int> lines{0};
    const int code = static_cast<int>(cap * 100.0);
    if (grass_dense_setting() > kGrassDenseConsolePool && told.exchange(code) != code && lines.fetch_add(1) < 20)
        NXLOG_I("xc1de", "graphics: grass: dense ring cap %.3gx (reserved range %.3g, host draw and cull %s)", cap, reserved,
                host ? "running" : "not running: at most 2.5x");
    return static_cast<float>(cap);
}
// The ring factor the settings ask for with the grass factor f: grass_dense_cap() at most; no wait for the enlarged effect arena.
inline float grass_dense_goal(float f) {
    const double s = grass_dense_setting();
    if (s <= 0.0) return (std::clamp)(f, 1.f, kGrassDenseConsolePool);
    return (std::clamp)(static_cast<float>(s), 1.f, (std::max)(1.f, (std::min)(static_cast<float>(s), grass_dense_cap())));
}
// The radius a converted dense group gets now, cur being the one it has. A ring of its own ([xc1de] grass_dense) grows only while the
// enlarged effect arena is in place (fx_arena.cpp rule 5); without it a raised ring stays and a new chunk's starts at the console's 50.
// The hold is per chunk: an area loaded while the arena is late must not take over the ring of the one before it.
inline float grass_dense_radius(float f, float cur) {
    const float r = kGrassDenseRadius * grass_dense_goal(f);
    if (grass_dense_setting() <= 0.0 || r <= kGrassDenseRadius || grass_arena_ready()) return r;
    return (std::min)(r, (std::max)(cur, kGrassDenseRadius));
}
static_assert(kGrassDenseRadius * kGrassDenseMax <= kGrassGridMax, "the dense ring must fit the grid cap");

// A material's fade end (issue 0037): scaled by the full factor (up to 300); a (0, 0) record means the game's 7000/8000 default and
// is left alone.
inline float grass_mat_end(float s0, float e0, float f) { return (s0 > 0 || e0 > 0) ? grass_scaled(e0, f) : e0; }

enum : uint8_t { kDenseNone = 0, kDenseConverted = 1, kDenseKept = 2 };
// A loaded foliage chunk: where it is, its owner once bound (M, F, B), the console values, and what is in it now.
struct FoliageChunk {
    uint64_t dest = 0, size = 0;
    uint64_t m = 0, f = 0, b = 0;   // 0 until the load callback binds it: an unbound chunk is never written live
    FoliageLayout lay;
    std::vector<float> layer0, radius0, layer_now, radius_now, mstart, mend0, mend_now;
    std::vector<uint8_t> mok;
    std::vector<uint8_t> level, kind;
    std::vector<uint8_t> dense;   // per group: kDenseNone, kDenseConverted (10-unit cells, radius 50 x d), kDenseKept (5-unit, 50)
    float factor = 1.f;
    int bias0 = -1;   // the level bias the dense conversion used (-1: none / not readable)
    std::string name;
};
inline std::mutex g_fol_mu;                            // everything below (never held across game code or a decompression)
inline std::vector<FoliageChunk> g_fol;                // the latest few (a map has one)
// A map seen by the wrappers: its calls in progress that can stream foliage out (slots 2, 3, teardown) and the generation its update
// last settled its chunks for. Removed at its teardown (slots 0/1/8). A map whose update stops costs nothing: its chunks wait for it
// (they are checked to be owned before any write).
struct MapState {
    uint64_t m = 0;
    int busy = 0;
    uint64_t done = 0;
};
inline std::vector<MapState> g_maps;
inline std::atomic<int> g_fol_count{0}, g_fol_bound{0};
inline std::atomic<float> g_grass_want{1.f};           // the setting, posted by grass_post (F1, watcher)
inline std::atomic<uint64_t> g_grass_gen{1};           // bumped after each post and bind
inline std::atomic<bool> g_grass_live{false};          // the wrappers are in (arm_grass_live): a change applies live
inline nxrt::GuestFn g_map_orig[9] = {};               // M's vtable slots 0, 1, 2, 3, 8
inline nxrt::GuestFn g_loadcb_orig = nullptr;

inline void fol_counts() {   // g_fol_mu held
    int bound = 0;
    for (const FoliageChunk &c : g_fol) bound += c.m != 0;
    g_fol_count.store(static_cast<int>(g_fol.size()));
    g_fol_bound.store(bound);
}
inline MapState &map_of(uint64_t m) {   // g_fol_mu held; the reference lasts until g_maps changes
    for (MapState &e : g_maps)
        if (e.m == m) return e;
    if (g_maps.size() >= 16)   // bound the list (maps gone by a path the wrappers do not see): idle ones without chunks go
        g_maps.erase(std::remove_if(g_maps.begin(), g_maps.end(), [](const MapState &e) {
                         return e.busy <= 0 && std::none_of(g_fol.begin(), g_fol.end(), [&](const FoliageChunk &c) { return c.m == e.m; });
                     }), g_maps.end());
    MapState n;
    n.m = m;
    g_maps.push_back(n);
    return g_maps.back();
}
inline void busy_done(uint64_t m) {   // g_fol_mu held
    for (MapState &e : g_maps)
        if (e.m == m) {
            --e.busy;
            return;
        }
}

inline bool g_grass_live_armed() { return g_grass_live.load(std::memory_order_relaxed); }

// The factor of the listed props (prop_distance.cpp): the setting, at most x4. Not held for the effect arena: their instances do not use it.
inline float prop_factor(float want) { return (std::min)(want, kGrassSparseMax); }

// Posts the setting for the game thread (any thread: the F1 page, the watcher). Nothing is written here.
inline void grass_post() {
    g_grass_want.store(grass_setting(), std::memory_order_relaxed);
    g_grass_gen.fetch_add(1, std::memory_order_acq_rel);
}

// [[main+0xc0fd10]+0x3b18]; false when it cannot be read.
// The grass watcher calls this from its own thread every 100 ms: guest_read, so an object torn down by an area change between the
// two reads fails the read instead of faulting (issue 0037 review round 3).
inline bool grass_level_bias_read(int *out) {
    uint64_t o = 0;
    int32_t v = 0;
    if (!g_grass_main || !guest_read(g_grass_main + kGrassLevelObj, &o, 8) || !o || !guest_read(o + 0x3b18, &v, 4)) return false;
    *out = v;
    return true;
}
// The same, -1 when it cannot be read.
inline int grass_level_bias() {
    int b = -1;
    return grass_level_bias_read(&b) ? b : -1;
}
inline bool grass_fine_cells(const FoliageChunk &c, uint64_t i, float r, int bias) {
    if (c.kind[i] != 2) return false;
    if (bias < 0) return r >= kGrassFineRadius;   // unknown: assume the line applies
    const int lv = (std::clamp)(static_cast<int>(c.level[i]) + bias, 0, 0x3c);
    return lv >= 6 && r >= kGrassFineRadius;
}

// Writes factor f into the chunk (plain stores: the caller owns the buffer, see section 3). live: a group whose cell function would
// change stays on its side of the line (*held counts them).
struct GrassWrite {
    int layers = 0, groups = 0, held = 0, mats = 0, relevel = 0;
    float dense_from = 0.f, dense_to = 0.f;   // a converted dense group's radius before / after (0: none changed)
    bool dense_kept = false;                  // a dense group still on 5-unit cells (its ring is the console's)
};
// bias: the live level bias (grass_level_bias(), -1 unknown); read only when live.
// A converted dense group's stored level was made for another level bias than the live one (bias >= 0): foliage_write redoes it.
inline bool grass_relevel_due(const FoliageChunk &c, int bias) {
    return bias >= 0 && c.bias0 >= 0 && bias != c.bias0 &&
           std::find(c.dense.begin(), c.dense.end(), static_cast<uint8_t>(kDenseConverted)) != c.dense.end();
}
// A converted dense group's radius is not the one factor f gives now (the dense cap changed, fx_arena.cpp rule 8): grass_apply rewrites it.
inline bool grass_dense_due(const FoliageChunk &c, float f) {
    for (uint64_t i = 0; i < c.lay.groups; ++i)
        if (c.dense[i] == kDenseConverted && c.radius_now[i] != grass_dense_radius(f, c.radius_now[i])) return true;
    return false;
}
inline void foliage_write(FoliageChunk &c, float f, bool live, int bias, GrassWrite *w) {
    auto *d = reinterpret_cast<uint8_t *>(c.dest);
    if (!live) bias = 0;
    int nheld = 0, relevel_skipped = 0;
    for (uint64_t i = 0; i < c.lay.layers; ++i) {
        const float v = grass_layer(c.layer0[i], f);
        if (v != c.layer_now[i]) chunk_put(d, c.lay.t + 0x20 + 0x18 * i + 0xc, v), c.layer_now[i] = v, ++w->layers;
    }
    for (uint64_t i = 0; i < c.lay.groups; ++i) {
        const float cur = c.radius_now[i];
        if (c.dense[i] == kDenseKept) {   // fn 0x6a3ba0 does not read its radius: left as it is
            w->dense_kept = true;
            continue;
        }
        if (c.dense[i] == kDenseConverted) {
            // The stored level was made for the bias at load (c.bias0); fn 0x69fc60 adds the live one. Measured constant (0 from boot,
            // issue 0037 review), but if it moved, redo the level so the ring keeps the console's density: 2 x (level + b) - b.
            // grass_apply comes here on a bias change alone too (grass_relevel_due; the watcher posts it).
            if (live && bias >= 0 && c.bias0 >= 0 && bias != c.bias0) {
                const int lv = c.level[i] + bias, lv2 = 2 * lv - bias;
                if (lv > 0 && 2 * lv <= 0x3c && lv2 <= 255) {
                    d[c.lay.recs + 12 * i] = static_cast<uint8_t>(lv2);
                    ++w->relevel;
                } else
                    ++w->held, ++relevel_skipped;   // out of range: left as it is (counted with the held groups)
            }
            const float r = grass_dense_radius(f, cur);
            if (r != cur) chunk_put(d, c.lay.recs + 12 * i + 8, r), c.radius_now[i] = r, ++w->groups, w->dense_from = cur, w->dense_to = r;
            continue;
        }
        float r = grass_radius(c.radius0[i], f);
        if (live && grass_fine_cells(c, i, cur, bias) != grass_fine_cells(c, i, r, bias)) {
            r = cur >= kGrassFineRadius ? kGrassFineRadius : std::nextafter(kGrassFineRadius, 0.f);
            ++w->held, ++nheld;
        }
        if (r != cur) chunk_put(d, c.lay.recs + 12 * i + 8, r), c.radius_now[i] = r, ++w->groups;
    }
    // No line of its own: the shader re-reads the end every drawn frame. But a group held at radius 40 places no grass past it, so
    // while any group is held the ends are capped at the largest radius in effect (the material -> group link is not known).
    // bias0 moves only when every converted group took the new bias; a skipped one keeps the chunk due (grass_relevel_due).
    if (live && bias >= 0 && w->relevel && !relevel_skipped) c.bias0 = bias;
    // The materials' fade ends follow the larger reach: the grass factor or that of the dense ring as it is now (issue 0056 review: a
    // ring of 200 faded at the console's 20 to 80 shows nothing of its far grass). Without a converted ring they follow f alone.
    float fm = f;
    for (uint64_t i = 0; i < c.lay.groups; ++i)
        if (c.dense[i] == kDenseConverted) fm = (std::max)(fm, c.radius_now[i] / kGrassDenseRadius);
    float cap = 0.f;
    if (nheld)
        for (uint64_t i = 0; i < c.lay.groups; ++i) cap = (std::max)(cap, c.radius_now[i]);
    for (uint64_t i = 0; i < c.lay.nmats; ++i) {
        if (!c.mok[i]) continue;
        float v = grass_mat_end(c.mstart[i], c.mend0[i], fm);
        if (nheld && v > c.mend0[i]) v = (std::max)(c.mend0[i], (std::min)(v, cap));
        if (v != c.mend_now[i]) chunk_put(d, c.lay.mats + 0x34 * i + 0x1c, v), c.mend_now[i] = v, ++w->mats;
    }
    c.factor = f;
}

// F still holds B, B the buffer, and F's parsed data points at it. F and B live in M's pools, so they are readable while M lives;
// they are read through guest_read all the same (a map freed by a path the wrappers do not see: the read fails, the chunk is dropped).
inline bool foliage_owned(const FoliageChunk &c) {
    uint64_t fb = 0, bd = 0, fd = 0;
    return guest_read(c.f + 0x18, &fb, 8) && fb == c.b && guest_read(c.b + 0x18, &bd, 8) && bd == c.dest &&
           guest_read(c.f + 0x30, &fd, 8) && fd == c.dest;
}
// The buffer holds exactly what was written last (owned: nothing else writes these values).
inline bool foliage_unchanged(const FoliageChunk &c) {
    const auto *d = reinterpret_cast<const uint8_t *>(c.dest);
    for (uint64_t i = 0; i < c.lay.layers; ++i)
        if (chunk_f32(d, c.lay.t + 0x20 + 0x18 * i + 0xc) != c.layer_now[i]) return false;
    for (uint64_t i = 0; i < c.lay.groups; ++i)
        if (chunk_f32(d, c.lay.recs + 12 * i + 8) != c.radius_now[i]) return false;
    for (uint64_t i = 0; i < c.lay.nmats; ++i)
        if (chunk_f32(d, c.lay.mats + 0x34 * i + 0x1c) != c.mend_now[i]) return false;
    return true;
}

// Drops the chunks overlapping [a, a + n) (another chunk is about to be decompressed there). g_fol_mu held.
inline void foliage_forget(uint64_t a, uint64_t n) {
    g_fol.erase(std::remove_if(g_fol.begin(), g_fol.end(), [&](const FoliageChunk &c) { return a < c.dest + c.size && c.dest < a + n; }),
                g_fol.end());
    fol_counts();
}

// The dense groups (kind 3, cell select +5 neither 1 nor 2: 5-unit cells, radius forced to 50) of a chunk the game has not parsed yet:
// converted to 10-unit cells when the setting's dense factor is above 1 and it can be applied (the enlarged effect arena can come:
// held loads convert too, the arena is only late), else kept. On 10-unit cells fn 0x6a3ba0 reads the data radius (10 on the maps
// read), so a converted group's radius is always ours: foliage_write puts grass_dense_radius there right after (50 while held).
// The record is {u8 level, u8 kind, .., u8 cell select at +5, .., f32 radius at +8}; fn 0x69fc60 adds the level bias and caps the sum at 60, so the level is
// set to 2 x (level + bias) - bias: twice the samples a side on twice the cell, the console's spacing. Returns the converted count;
// *why says why none was (no dense group: nullptr).
inline int foliage_dense(FoliageChunk &c, uint8_t *d, float want, bool can_apply, const char **why, int *lv_from, int *lv_to) {
    int bias = 0, n = 0;
    const bool bias_ok = grass_level_bias_read(&bias);
    c.bias0 = bias_ok ? bias : -1;
    *why = nullptr;
    for (uint64_t i = 0; i < c.lay.groups; ++i) {
        const uint64_t rec = c.lay.recs + 12 * i;
        c.dense.push_back(kDenseNone);
        if (d[rec + 1] != 3 || d[rec + 5] == 1 || d[rec + 5] == 2) continue;
        c.dense[i] = kDenseKept;
        const int lv = static_cast<int>(d[rec]) + bias, lv2 = 2 * lv - bias;
        if (grass_dense_goal(want) <= 1.f) *why = "console (factor 1 at load)";
        else if (!can_apply) *why = "console (the enlarged effect arena cannot come: grass stays at the console's)";
        else if (!bias_ok) *why = "console (level bias not readable)";
        else if (lv <= 0 || 2 * lv > 0x3c || lv2 > 255) *why = "console (level out of range)";
        else {
            *lv_from = d[rec], *lv_to = lv2;
            d[rec] = static_cast<uint8_t>(lv2);
            d[rec + 5] = 1;
            c.dense[i] = kDenseConverted;
            c.radius0[i] = kGrassDenseRadius;   // what the game used: the radius it has at x1
            c.radius_now[i] = chunk_f32(d, rec + 8);   // the data radius, until foliage_write puts ours there
            ++n;
        }
    }
    return n;
}

inline void foliage_record(uint64_t dest, uint64_t size, const FoliageLayout &lay, const char *name, float want, bool held) {   // g_fol_mu held
    const float f = held ? 1.f : want;   // what is written now; the dense conversion goes by want (radius 50 = the console's density)
    FoliageChunk c;
    c.dest = dest, c.size = size, c.lay = lay, c.name = name;
    auto *d = reinterpret_cast<uint8_t *>(dest);
    for (uint64_t i = 0; i < lay.layers; ++i) c.layer0.push_back(chunk_f32(d, lay.t + 0x20 + 0x18 * i + 0xc));
    for (uint64_t i = 0; i < lay.groups; ++i) {
        c.radius0.push_back(chunk_f32(d, lay.recs + 12 * i + 8));
        c.level.push_back(d[lay.recs + 12 * i]);
        c.kind.push_back(d[lay.recs + 12 * i + 1]);
    }
    uint64_t bad = 0;
    for (uint64_t i = 0; i < lay.nmats; ++i) {
        const bool ok = grass_mat_ok(d, lay.mats + 0x34 * i);
        bad += !ok;
        c.mok.push_back(ok);
        c.mstart.push_back(chunk_f32(d, lay.mats + 0x34 * i + 0x18));
        c.mend0.push_back(chunk_f32(d, lay.mats + 0x34 * i + 0x1c));
    }
    if (bad) NXLOG_W("xc1de", "graphics: grass: %s: %d of %d material record(s) rejected (fade start/end not sane): left as the game has them",
                     name, static_cast<int>(bad), static_cast<int>(lay.nmats));
    c.layer_now = c.layer0, c.radius_now = c.radius0, c.mend_now = c.mend0;
    const char *kept = nullptr;
    int lv_from = 0, lv_to = 0;
    const int dn = foliage_dense(c, d, want, xc1de_fx_arena::can_enlarge(), &kept, &lv_from, &lv_to);
    GrassWrite w;
    foliage_write(c, f, false, 0, &w);   // also at f = 1: a converted dense group gets radius 50 (x1 leaves everything else as it is)
    char dense[160] = "none";
    if (dn) std::snprintf(dense, sizeof dense, "radius %.0f (%d group(s) to 10-unit cells, level %d -> %d at bias %d, console 50)",
                          static_cast<double>(c.radius_now[static_cast<size_t>(std::find(c.dense.begin(), c.dense.end(), static_cast<uint8_t>(kDenseConverted)) - c.dense.begin())]),
                          dn, lv_from, lv_to, c.bias0);
    else if (kept) std::snprintf(dense, sizeof dense, "%s", kept);
    NXLOG_I("xc1de", "graphics: grass: %s: x%.2g: %d of %d grid radius(es), %d of %d fade distance(s) raised, %d of %d material fade end(s) raised; "
            "dense ring: %s; setting x%.2g%s", name, static_cast<double>(f), w.groups, static_cast<int>(lay.groups), w.layers,
            static_cast<int>(lay.layers), w.mats, static_cast<int>(lay.nmats), dense, static_cast<double>(want),
            held ? ", held (the console's until the enlarged effect arena is in place)" : "");
    if (g_fol.size() >= 8) {   // the oldest one not bound to a map (bound ones go when their map drops them), else the oldest
        auto it = std::find_if(g_fol.begin(), g_fol.end(), [](const FoliageChunk &o) { return o.m == 0; });
        if (it == g_fol.end()) {
            it = g_fol.begin();
            NXLOG_W("xc1de", "graphics: grass: %s at 0x%llx of map 0x%llx dropped (more than 8 chunks kept): no live change for it until "
                    "the next area load", it->name.c_str(), static_cast<unsigned long long>(it->dest), static_cast<unsigned long long>(it->m));
        }
        g_fol.erase(it);
    }
    g_fol.push_back(std::move(c));
    fol_counts();
}

// M's update, before the game's (g_fol_mu held, M not busy): brings M's chunks to the posted setting (written, dropped, or left
// waiting for the arena), so M can mark the generation done; other maps' chunks are their own updates'.
inline void grass_apply(uint64_t m) {
    const float want = g_grass_want.load(std::memory_order_relaxed);
    const bool enlarged = grass_arena_ready();
    const int bias = grass_level_bias();
    static float told_arena = 1.f;
    bool changed = false;
    for (auto it = g_fol.begin(); it != g_fol.end();) {
        // fx_arena.cpp rule 5: grass once raised stays raised. Without the enlarged arena a chunk keeps what it has; only a raise waits.
        const bool wait = want > it->factor && !enlarged;
        const float f = wait ? it->factor : want;
        if (wait && told_arena != want) {
            told_arena = want;
            NXLOG_W("xc1de", "graphics: grass: x%.2g waits for the enlarged effect arena (issue 0026): the console's until it is in place",
                    static_cast<double>(want));
        }
        if (it->m != m || (it->factor == f && !grass_relevel_due(*it, bias) && !grass_dense_due(*it, f))) { ++it; continue; }
        if (!foliage_owned(*it) || !foliage_unchanged(*it)) {
            NXLOG_I("xc1de", "graphics: grass: %s at 0x%llx is no longer loaded by map 0x%llx: record dropped", it->name.c_str(),
                    static_cast<unsigned long long>(it->dest), static_cast<unsigned long long>(m));
            it = g_fol.erase(it), changed = true;
            continue;
        }
        const float from = it->factor;
        const int bias0 = it->bias0;
        GrassWrite w;
        foliage_write(*it, f, true, bias, &w);
        char dense[96] = "", relevel[96] = "";
        if (w.dense_to > 0) std::snprintf(dense, sizeof dense, ", dense ring radius %.0f -> %.0f", static_cast<double>(w.dense_from), static_cast<double>(w.dense_to));
        else if (w.dense_kept && grass_dense_goal(f) > 1.f) std::snprintf(dense, sizeof dense, ", dense ring: console until the next area load");
        if (w.relevel) std::snprintf(relevel, sizeof relevel, ", %d dense group(s) re-levelled for bias %d -> %d", w.relevel, bias0, bias);
        NXLOG_I("xc1de", "graphics: grass: %s: x%.2g -> x%.2g live: %d grid radius(es), %d fade distance(s), %d material fade end(s) changed, level bias %d%s%s%s",
                it->name.c_str(), static_cast<double>(from), static_cast<double>(f), w.groups, w.layers, w.mats, bias, dense, relevel,
                w.held ? " (some groups held at radius 40 until the next area load: their cell size would change; material ends: full at next area load)" : "");
        ++it;
    }
    if (changed) fol_counts();
}

// After a call of M that may have streamed foliage out: drops M's chunks it no longer owns. g_fol_mu held.
inline void grass_check_owned(uint64_t m) {
    if (!g_fol_bound.load(std::memory_order_relaxed)) return;
    bool changed = false;
    for (auto it = g_fol.begin(); it != g_fol.end();) {
        if (it->m == m && !foliage_owned(*it)) {
            NXLOG_I("xc1de", "graphics: grass: %s at 0x%llx streamed out of map 0x%llx: record dropped", it->name.c_str(),
                    static_cast<unsigned long long>(it->dest), static_cast<unsigned long long>(m));
            it = g_fol.erase(it), changed = true;
        } else ++it;
    }
    if (changed) fol_counts();
}

// [xc1de] grass_trace (debug mode): the first call of each wrapped slot, with its thread (the log line's prefix) and M.
inline void grass_trace_once(int slot, uint64_t m) {
    static std::atomic<uint32_t> seen{0};
    if (!g_grass_trace || (seen.fetch_or(1u << slot) & (1u << slot))) return;
    const uint64_t vt = nxrt::mem::is_mapped(m, 8) ? guest_u64(m) : 0;
    NXLOG_I("xc1de", "grass trace: %s called, map 0x%llx (vtable main+0x%llx%s)", slot == 9 ? "load callback 0x6d0e50" : slot == 2 ? "slot 2 (update)" :
            slot == 3 ? "slot 3" : slot == 8 ? "slot 8 (unload all)" : slot == 1 ? "slot 1 (deleting destructor)" : "slot 0 (destructor)",
            static_cast<unsigned long long>(m), static_cast<unsigned long long>(vt - g_grass_main),
            vt - g_grass_main == kMapVtable ? "" : ", not the map's");
}

inline void map_update(::Ctx *c) {   // slot 2
    const uint64_t m = c->x[0];
    grass_trace_once(2, m);
    {
        std::lock_guard<std::mutex> lk(g_fol_mu);
        MapState &st = map_of(m);   // grass_apply leaves g_maps alone
        const uint64_t gen = g_grass_gen.load(std::memory_order_acquire);
        if (st.busy == 0 && gen != st.done && g_fol_bound.load(std::memory_order_relaxed)) grass_apply(m), st.done = gen;
        if (st.busy == 0) xc1de_prop_distance::apply(m, prop_factor(g_grass_want.load(std::memory_order_relaxed)));   // nothing to do: one load
        ++st.busy;
    }
    g_map_orig[2](c);
    std::lock_guard<std::mutex> lk(g_fol_mu);
    busy_done(m);
    grass_check_owned(m);
}

inline void map_slot3(::Ctx *c) {
    const uint64_t m = c->x[0];
    grass_trace_once(3, m);
    {
        std::lock_guard<std::mutex> lk(g_fol_mu);
        ++map_of(m).busy;
    }
    g_map_orig[3](c);
    std::lock_guard<std::mutex> lk(g_fol_mu);
    busy_done(m);
    grass_check_owned(m);
}

// Slots 0, 1, 8: M unloads every foliage model and its pool goes. Its chunks are dropped first (a write in progress holds g_fol_mu,
// so this waits for it), and again afterwards (in case one was bound during the teardown).
inline void map_drop(uint64_t m, int slot, bool before) {   // g_fol_mu held
    xc1de_prop_distance::drop(m);
    bool changed = false;
    for (auto it = g_fol.begin(); it != g_fol.end();) {
        if (it->m == m) {
            NXLOG_I("xc1de", "graphics: grass: %s at 0x%llx dropped at teardown of map 0x%llx (slot %d%s)", it->name.c_str(),
                    static_cast<unsigned long long>(it->dest), static_cast<unsigned long long>(m), slot, before ? "" : ", after");
            it = g_fol.erase(it), changed = true;
        } else ++it;
    }
    if (changed) fol_counts();
}
template <int S>
inline void map_teardown(::Ctx *c) {
    const uint64_t m = c->x[0];
    grass_trace_once(S, m);
    {
        std::lock_guard<std::mutex> lk(g_fol_mu);
        map_drop(m, S, true);
        ++map_of(m).busy;
    }
    g_map_orig[S](c);
    std::lock_guard<std::mutex> lk(g_fol_mu);
    map_drop(m, S, false);
    busy_done(m);
    g_maps.erase(std::remove_if(g_maps.begin(), g_maps.end(), [&](const MapState &e) { return e.m == m && e.busy <= 0; }), g_maps.end());
}

// The foliage load-complete callback: binds the chunk the hook recorded at F's buffer to (M, F, B).
inline void foliage_loaded(::Ctx *c) {
    const uint64_t m = c->x[0], req = c->x[1];
    const bool ok = (c->x[2] & 1) != 0;
    grass_trace_once(9, m);
    const uint64_t f = ok && nxrt::mem::is_mapped(req + 8, 8) ? guest_u64(req + 8) : 0;   // the request may go in the call
    g_loadcb_orig(c);
    if (!f || !g_fol_count.load(std::memory_order_relaxed)) return;
    const uint64_t b = nxrt::mem::is_mapped(f + 0x18, 0x20) ? guest_u64(f + 0x18) : 0;
    const uint64_t dest = b && nxrt::mem::is_mapped(b + 0x18, 8) ? guest_u64(b + 0x18) : 0;
    std::lock_guard<std::mutex> lk(g_fol_mu);
    for (FoliageChunk &ch : g_fol) {
        if (ch.dest != dest || !dest) continue;
        if (guest_u64(f + 0x30) != dest) {
            static std::atomic<bool> told{false};
            if (!told.exchange(true))
                NXLOG_W("xc1de", "graphics: grass: %s at 0x%llx: foliage 0x%llx of map 0x%llx does not point at it ([F+0x30] = 0x%llx): not "
                        "bound, it changes at the next area load only", ch.name.c_str(), static_cast<unsigned long long>(dest),
                        static_cast<unsigned long long>(f), static_cast<unsigned long long>(m),
                        static_cast<unsigned long long>(guest_u64(f + 0x30)));
            return;
        }
        ch.m = m, ch.f = f, ch.b = b;
        map_of(m);
        fol_counts();
        g_grass_gen.fetch_add(1, std::memory_order_acq_rel);   // the setting may have changed since it was decompressed
        NXLOG_I("xc1de", "graphics: grass: %s at 0x%llx loaded by map 0x%llx (foliage 0x%llx): applies live", ch.name.c_str(),
                static_cast<unsigned long long>(dest), static_cast<unsigned long long>(m), static_cast<unsigned long long>(f));
        return;
    }
    static std::atomic<int> told{0};
    if (g_grass_trace && told.fetch_add(1) < 5)
        NXLOG_I("xc1de", "grass trace: foliage 0x%llx of map 0x%llx: buffer 0x%llx is no recorded chunk", static_cast<unsigned long long>(f),
                static_cast<unsigned long long>(m), static_cast<unsigned long long>(dest));
}

template <int K>
inline int chunk_hook(::Ctx *c, uint64_t, void *) {
    if (t_in_chunk) return 0;   // the call below, running the function itself
    const nxrt::GuestFn fn = g_chunk_orig[K];
    const uint64_t hdr = c->x[3], dest = c->x[4];
    if (!fn || !nxrt::mem::is_mapped(hdr, 0x30)) return 0;
    const auto *h = reinterpret_cast<const uint8_t *>(hdr);
    if (std::memcmp(h, "xbc1", 4) != 0) return 0;
    const uint64_t size = chunk_u32(h, 8);
    char name[29];
    std::memcpy(name, h + 0x14, 28);
    name[28] = 0;
    // The foliage chunk is /seamwork/mpfmap/<map>/bin; its pos/ and poli/ siblings hold placements and are left alone.
    const size_t name_len = std::strlen(name);
    const bool foliage = !std::strncmp(name, "/seamwork/mpfmap/", 17) && name_len > 21 && !std::strcmp(name + name_len - 4, "/bin");
    if (!foliage) {
        if (g_fol_count.load(std::memory_order_relaxed)) {
            std::lock_guard<std::mutex> lk(g_fol_mu);
            foliage_forget(dest, size);
        }
        xc1de_prop_distance::forget(dest, size);
        if (!size || !xc1de_prop_distance::listed(name, size) || !nxrt::mem::is_mapped(dest, size)) return 0;
        t_in_chunk = true;
        fn(c);
        t_in_chunk = false;
        if (static_cast<uint32_t>(c->x[0]) == 0) xc1de_prop_distance::loaded(name, dest, size, prop_factor(grass_setting()));
        return 1;
    }
    xc1de_prop_distance::forget(dest, size);
    if (!size || !nxrt::mem::is_mapped(dest, size)) return 0;
    check_ssr_site();   // section 2: an area load comes after the title's 3D scene
    if (!g_chunk_seen.exchange(true))
        NXLOG_I("xc1de", "graphics: grass: chunk hook active (main+0x%llx)", static_cast<unsigned long long>(K ? kChunkZstd : kChunkInflate));
    const float want = grass_setting();
    bool held = false;
    const float f = grass_allowed(want, &held);
    if (held) {
        static std::atomic<int> told{0};
        if (told.fetch_add(1) < 5)
            NXLOG_W("xc1de", "graphics: grass: %s keeps the console's grass until the enlarged effect arena is in place (issue 0026)", name);
    }
    {
        std::lock_guard<std::mutex> lk(g_fol_mu);
        foliage_forget(dest, size);
    }
    t_in_chunk = true;
    fn(c);   // the whole function: the registers are left as its return leaves them (not under g_fol_mu: it decompresses)
    t_in_chunk = false;
    if (static_cast<uint32_t>(c->x[0]) != 0) return 1;   // it failed: nothing to scale
    // Fast path: the console's setting and no way to raise it later (the enlarged arena is not armed): nothing to record. A change
    // of the setting after this point is picked up by the game thread once the chunk is bound (it compares with what was written).
    if (want == 1.f && !xc1de_fx_arena::armed()) return 1;
    FoliageLayout lay;
    if (!foliage_layout(reinterpret_cast<const uint8_t *>(dest), size, &lay))
        NXLOG_W("xc1de", "graphics: grass: %s is not laid out as expected: left alone", name);
    else {
        std::lock_guard<std::mutex> lk(g_fol_mu);
        foliage_record(dest, size, lay, name, want, held);
    }
    return 1;   // done: the lifted function returns at once
}

// The grass probe ([xc1de] grass_probe, debug mode; issue 0032 finding 5, issue 0022): is the grass grid's cell pool running out?
// The pool is a free list at [X+0x120] (X = the render object fx_arena sees, = [grid+0x168]; nodes linked at +0x28, all inside X's
// block [X+0x7140], 0x3a5a20 bytes); fn 0x6a2fc0 / 0x6a3ba0 / 0x6a46e0 drop the rest of a group's cells and rebuild it the next
// frame when it is empty (0x6a3538 / 0x6a3550 -> 0x6a3b10). Sampled every millisecond; once a second: how often it was empty, the
// fewest and most free nodes counted, and each loaded chunk's radii. (Hooks on those functions would need new sites and a re-lift.)
inline bool probe_read8(uint64_t a, uint64_t *v) { return guest_read(a, v, 8); }   // X goes with its area
struct GrassProbe {
    int bias = -2;
    uint64_t x = 0, x0 = 0, samples = 0, empty = 0, walks = 0;
    int min_free = -1, max_free = -1;
    uint64_t min_bytes = ~0ull, max_bytes = 0, min_largest = ~0ull;   // issue 0037: free bytes ([node+0x1c], u32) and the largest node
    uint32_t stream_max = 0, stream_room = 0;   // issue 0057: the frame instance stream W, most bytes written in a frame / a frame's room
    uint32_t inst_blocks = 0, inst_bytes = 0;   // issue 0137: the model instances' per-frame constants, most in a frame (room: 768 blocks, 512 KiB)
    std::chrono::steady_clock::time_point last = std::chrono::steady_clock::now();
};
inline void grass_probe_tick(GrassProbe &p) {
    constexpr uint64_t kX0Size = 0x3a5a20;
    {   // issue 0037 review: does the level bias ever change after a chunk loaded?
        const int b = grass_level_bias();
        if (b != p.bias) NXLOG_I("xc1de", "grass probe: level bias %d -> %d", p.bias, b), p.bias = b;
    }
    const uint64_t x = xc1de_fx_arena::last_x();
    if (x != p.x) {
        p.x = x;
        if (!x || !probe_read8(x + 0x7140, &p.x0)) p.x0 = 0;
    }
    uint64_t head = 0;
    if (!p.x0 || !probe_read8(p.x + 0x120, &head)) {
        p.x = 0;   // gone: look again at the next sample
        return;
    }
    ++p.samples;
    if (!head) ++p.empty;
    {   // issue 0057: the instance stream (0x38 bytes per drawn grass instance, unchecked by the game)
        uint32_t w[3] = {};   // size, a frame's half, bytes written this frame
        const uint64_t sw = xc1de_fx_arena::last_stream();
        if (sw && guest_read(sw, w, sizeof w) && w[1] == w[0] / 2) p.stream_max = (std::max)(p.stream_max, w[2]), p.stream_room = w[1];
    }
    {   // issue 0137: the model instances' per-frame constants (V = [[renderer+0x88]+0x40]: +8 blocks, +0xc bytes; unchecked by the game)
        uint64_t r = 0, ctx = 0, v = 0;
        uint32_t n[2] = {};
        if (guest_read(g_grass_main + kGrassLevelObj, &r, 8) && r && guest_read(r + 0x88, &ctx, 8) && ctx && guest_read(ctx + 0x40, &v, 8) &&
            v && guest_read(v + 8, n, sizeof n))
            p.inst_blocks = (std::max)(p.inst_blocks, n[0]), p.inst_bytes = (std::max)(p.inst_bytes, n[1]);
    }
    if (p.samples % 100 == 1) {   // count the free nodes now and then
        int n = 0;
        uint64_t bytes = 0, largest = 0;
        for (uint64_t b = head; b && n < 100000; ++n) {
            uint32_t sz = 0;
            if (((b < p.x0 || b + 0x30 > p.x0 + kX0Size) && !xc1de_fx_arena::pool_block_has(b, 0x30)) || !guest_read(b + 0x1c, &sz, 4) ||
                !probe_read8(b + 0x28, &b)) { n = -1; break; }   // not the list it should be (X0 or fx_arena's pool blocks, issue 0057)
            bytes += sz, largest = (std::max)(largest, static_cast<uint64_t>(sz));
        }
        if (n >= 0) {
            p.min_free = p.min_free < 0 ? n : (std::min)(p.min_free, n);
            p.max_free = (std::max)(p.max_free, n);
            p.min_bytes = (std::min)(p.min_bytes, bytes), p.max_bytes = (std::max)(p.max_bytes, bytes);
            p.min_largest = (std::min)(p.min_largest, largest);
            ++p.walks;
        }
    }
    const auto now = std::chrono::steady_clock::now();
    if (now - p.last < std::chrono::seconds(1)) return;
    p.last = now;
    std::string radii;
    {
        std::lock_guard<std::mutex> lk(g_fol_mu);
        for (const FoliageChunk &c : g_fol) {
            radii += " " + c.name.substr(17) + " x" + std::to_string(c.factor).substr(0, 4) + ":";
            for (uint64_t i = 0; i < c.lay.groups; ++i) {   // as the chunk holds them (what the game reads), not what was recorded
                float r = 0.f;
                radii += guest_read(c.dest + c.lay.recs + 12 * i + 8, &r, 4) ? " " + std::to_string(static_cast<int>(r)) : std::string(" ?");
            }
        }
    }
    const bool counted = p.walks != 0;
    NXLOG_I("xc1de", "grass probe: X 0x%llx: pool empty in %llu of %llu samples, free nodes %d..%d, free KiB %llu..%llu of %llu, "
            "largest free node KiB >= %llu (%llu counts); model constants %u of 768 blocks, %u KiB of 512; stream max %u KiB of %u (%u instances); largest list %u instances; radii%s",
            static_cast<unsigned long long>(p.x), static_cast<unsigned long long>(p.empty), static_cast<unsigned long long>(p.samples),
            p.min_free, p.max_free, static_cast<unsigned long long>(counted ? p.min_bytes >> 10 : 0),
            static_cast<unsigned long long>(p.max_bytes >> 10), static_cast<unsigned long long>(xc1de_fx_arena::pool_bytes(p.x) >> 10),
            static_cast<unsigned long long>(counted ? p.min_largest >> 10 : 0),
            static_cast<unsigned long long>(p.walks), p.inst_blocks, p.inst_bytes >> 10, p.stream_max >> 10, p.stream_room >> 10, p.stream_max / 0x38, xc1de_grass_draw::take_max_list_sum(),
            radii.empty() ? " (no chunk)" : radii.c_str());
    p.samples = p.empty = p.walks = 0;
    p.min_free = p.max_free = -1;
    p.min_bytes = p.min_largest = ~0ull, p.max_bytes = 0;
    p.stream_max = p.inst_blocks = p.inst_bytes = 0;
}

// Posts config changes for the game thread (the F1 page posts itself; this also catches config_set from the dev panel or a test
// script, the effect arena coming into place and the level bias moving). Polls the config generation: one atomic load per tick.
// Writes nothing.
inline void grass_watch() {
    std::thread([] {
        uint64_t gen = nxrt::config_generation();
        bool arena = grass_arena_ready();
        int bias = grass_level_bias();   // a change re-levels converted dense groups (grass_apply, issue 0037)
        uint64_t dense = xc1de_fx_arena::dense_epoch();   // a change re-caps the dense rings (issue 0057, fx_arena.cpp rule 8)
        bool host = xc1de_grass_draw::active() && xc1de_grass_cull::active();   // the host draw and cull come up late (issue 0056)
        GrassProbe probe;
        for (;;) {
            const bool probing = g_grass_probe;
            std::this_thread::sleep_for(std::chrono::milliseconds(probing ? 1 : 100));
            if (probing) grass_probe_tick(probe);
            const uint64_t g = nxrt::config_generation();
            const bool a = grass_arena_ready();
            const int b = grass_level_bias();
            const uint64_t d = xc1de_fx_arena::dense_epoch();
            const bool h = xc1de_grass_draw::active() && xc1de_grass_cull::active();
            if (g == gen && a == arena && b == bias && d == dense && h == host) continue;
            gen = g, arena = a, bias = b, dense = d, host = h;
            grass_post();
        }
    }).detach();
}

// Wraps M's vtable slots and the foliage load callback (live apply). Each is checked to be the expected code and a lifted function of
// this build (the tables themselves are relocated by the guest rtld after install, so they cannot be read here); else nothing is
// wrapped and the setting applies as each area loads only.
inline bool arm_grass_live(uint64_t main_base) {
    struct Slot { int slot; uint64_t fn; uint32_t word; nxrt::GuestFn wrap; };   // word: the function's second instruction
    static constexpr Slot kSlots[] = {
        {0, 0x6c4450, 0xa9be7bfd, map_teardown<0>},   // pacibsp; stp x29, x30, [sp, #-0x20]!
        {1, 0x6c45e0, 0xa9be7bfd, map_teardown<1>},   // pacibsp; stp x29, x30, [sp, #-0x20]!
        {2, 0x6c5a00, 0xd102c3ff, map_update},        // pacibsp; sub sp, sp, #0xb0
        {3, 0x6c6520, 0xa9bc7bfd, map_slot3},         // pacibsp; stp x29, x30, [sp, #-0x40]!
        {8, 0x6c47e0, 0x00000000, map_teardown<8>},   // b 0x6c44c0 (checked with the chunk words); udf #0
    };
    nxrt::GuestFn orig[9] = {};
    for (const Slot &s : kSlots) {
        uint32_t w[2] = {};
        if (!nxrt::mem::is_mapped(main_base + s.fn, 8) || (std::memcpy(w, reinterpret_cast<const void *>(main_base + s.fn), 8), w[1] != s.word) ||
            (s.slot != 8 && w[0] != 0xd503237f) || !(orig[s.slot] = nxrt::fn_lookup(main_base + s.fn))) {
            NXLOG_W("xc1de", "graphics: grass: map vtable slot %d: main+0x%llx is not the expected function (another build?): applies at "
                    "area loads only", s.slot, static_cast<unsigned long long>(s.fn));
            return false;
        }
    }
    const nxrt::GuestFn cb = nxrt::fn_lookup(main_base + kLoadCb);
    if (!cb) {
        NXLOG_W("xc1de", "graphics: grass: the foliage load callback main+0x%llx is not a lifted function: applies at area loads only",
                static_cast<unsigned long long>(kLoadCb));
        return false;
    }
    for (int i = 0; i < 9; ++i) g_map_orig[i] = orig[i];
    g_loadcb_orig = cb;
    for (const Slot &s : kSlots) nxrt::fn_register(main_base + s.fn, s.wrap);
    nxrt::fn_register(main_base + kLoadCb, foliage_loaded);
    g_grass_live.store(true);
    return true;
}

// Called from main(). The hooks stay in place whatever the setting (it may be raised later); at 1 they only note where the chunk is.
inline void arm_map_distances(uint64_t main_base) {
    g_grass_main = main_base;
    const float want = grass_setting();
    g_grass_want.store(want);
    // More grass overflows the game's own effect arena (issue 0026: a crash in the effect renderer): it needs the enlarged one.
    if (want > 1.f && !xc1de_fx_arena::armed())
        NXLOG_W("xc1de", "graphics: [xc1de] grass_distance = %.2g needs the enlarged effect arena ([xc1de] fx_arena_kb > 0 and its code "
                "check passing), which is not armed: grass stays at the console's distance", static_cast<double>(want));
    struct Word { uint64_t off; uint32_t word; };
    static constexpr Word kCheck[] = {
        {0x980cc0, 0x528c4f18},   // mov w24, #0x6278 ('xbc1') in the reader fn 0x980c80
        {0x982454, 0x528c4f1b},   // mov w27, #0x6278 in the reader fn 0x9823e0
        {kChunkInflate, 0xd503237f}, {0x982c60, 0xb9400c79},   // pacibsp; ldr w25, [x3, #0xc]
        {kChunkZstd, 0xd503237f}, {0x982e00, 0x910143fd},      // pacibsp; add x29, sp, #0x50
        {0x675bb0, 0xd0002cc8}, {0x675bb4, 0x91344108},        // adrp x8, 0xc0f000; add x8, x8, #0xd10 (kGrassLevelObj)
        {0x69fdfc, 0xb97b1808},                                // ldr w8, [x0, #0x3b18] (the level bias)
        {kLoadCb, 0x360007c2},                                 // tbz w2, #0, ... (the load callback: w2 bit 0 = success)
        {0x6c47e0, 0x17ffff38},                                // b 0x6c44c0 (slot 8: unload all)
    };
    for (const Word &w : kCheck) {
        uint32_t v = 0;
        if (!nxrt::mem::is_mapped(main_base + w.off, 4) ||
            (std::memcpy(&v, reinterpret_cast<const void *>(main_base + w.off), 4), v != w.word)) {
            NXLOG_W("xc1de", "graphics: grass: main+0x%llx is not the expected code (another build?): not armed",
                    static_cast<unsigned long long>(w.off));
            return;
        }
    }
    g_chunk_orig[0] = nxrt::fn_lookup(main_base + kChunkInflate);
    g_chunk_orig[1] = nxrt::fn_lookup(main_base + kChunkZstd);
    if (!g_chunk_orig[0] || !g_chunk_orig[1]) {
        NXLOG_W("xc1de", "graphics: grass: the chunk decompressors are not lifted functions of this build: not armed");
        return;
    }
    nxrt::hook_add_entry(main_base + kChunkInflate, chunk_hook<0>);
    nxrt::hook_add_entry(main_base + kChunkZstd, chunk_hook<1>);
    const bool live = arm_grass_live(main_base);
    xc1de_prop_distance::install(main_base);   // the listed props follow the setting (without the live part: at the next area load)
    if (const int64_t hold = nxrt::config_get_int("xc1de", "grass_hold_s", 0); hold > 0) {
        g_grass_hold_end = std::chrono::steady_clock::now().time_since_epoch().count() +
                           std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::seconds(hold)).count();
        NXLOG_W("xc1de", "graphics: grass: [xc1de] grass_hold_s = %lld (debug): grass is held at the console's for the first %lld s as if "
                "the enlarged effect arena were not in place (issue 0037: the held path)", static_cast<long long>(hold), static_cast<long long>(hold));
    }
    grass_watch();   // posts setting changes, and runs the probe
    NXLOG_I("xc1de", "graphics: grass: x%.2g (applied as each area loads%s; needs the entry hooks main+0x982c40/0x982de0 in sites-main.txt)",
            static_cast<double>(want), live ? " and live on a change, by the map's own update" : "");
}

// ---- 4. Shadow resolve constants at shadow_scale 2 / 4 ----------------------------------------------------------------------------
// Issue 0046. The deferred sun-shadow resolve (one full-screen draw a frame into the RGBA8 shadow mask) filters the three cascade maps
// (fp_t_tcb_A / C / E) and the character map (fp_t_tcb_10) with numbers in its uniform block fp_c3 that the game computed for the
// console's map sizes (1024 / 2048), not with textureSize: per map four taps half a texel apart ([row].xy = uv offset, .z = depth bias),
// in the gather variant the map size for the bilinear weights `fract(uv * size - 0.498)`, and half a texel of translation inside each
// light matrix (the resolve's matrix is the casters' matrix + exactly 0.5 console texel in u and v, measured). With the maps rendered 2x
// or 4x larger those numbers no longer describe a texel: each tap's gather returns four fine texels under weights that ramp over a console
// texel, and the taps sit 2 / 4 fine texels apart, so the penumbra was four hard copies of the shadow half a console texel apart (five
// grey levels) instead of a filter. The runtime makes the listed shaders scale the listed floats, as they load them, by the scale of the map
// bound to each sampler (nxrt/gfx_tuning.h TexScaleRule; the scale comes with the draw's support buffer, the block stays the game's): the
// console's filter on the finer grid. At scale 1 every value is the game's.
// Rows are vec4 indices of fp_c3 (the fragment stage's NVN uniform block 0; float index = 4 * row + component), read from the translated
// shaders with spirv-cross:
//   a299a459f92d0361  A, C, E and 10 by textureGather (manual bilinear PCF): matrices, taps and sizes
//   3bfd76e981a8a250  A, C, E by sampler2DShadow (hardware PCF: no sizes), 10 by textureGather
//   477de85c14a28f96  A, C, E by sampler2DShadow
//   d1e33c5fce50011a  A, C, E by sampler2DShadow (its fp_t_tcb_10 is a plain texture with another layout: not a shadow map tap)
//   ef5a50554a300cb9  a forward fragment shader (issue 0061): A, C, E by sampler2DShadow, same rows as 477de85c (read in SPIR-V; its
//                     other samplers are plain textures)
// The other forward shaders that sample the cascades with a compare sampler (1-3 taps, e.g. 90c5f2462fd81f4f: normalised coordinates
// from the matrices, no texel constants) are not listed.
#define XC1_SHADOW_MAP(hash, name, mat_row, tap_row) \
    {hash, name, 0, nxrt::gfx::TexScaleRule::HalfTexel, (mat_row) * 4, 1}, {hash, name, 0, nxrt::gfx::TexScaleRule::Div, (tap_row) * 4, 4}
#define XC1_SHADOW_CASCADES(hash) \
    XC1_SHADOW_MAP(hash, "fp_t_tcb_A", 7, 16), XC1_SHADOW_MAP(hash, "fp_t_tcb_C", 11, 20), XC1_SHADOW_MAP(hash, "fp_t_tcb_E", 15, 24)
constexpr nxrt::gfx::TexScaleRule kShadowResolveRules[] = {
    XC1_SHADOW_CASCADES(0xa299a459f92d0361ull),
    XC1_SHADOW_MAP(0xa299a459f92d0361ull, "fp_t_tcb_10", 40, 41),
    {0xa299a459f92d0361ull, "fp_t_tcb_10", 0, nxrt::gfx::TexScaleRule::Mul, 34 * 4, 1},      // [34].xy
    {0xa299a459f92d0361ull, "fp_t_tcb_A", 0, nxrt::gfx::TexScaleRule::Mul, 34 * 4 + 2, 1},   // [34].zw
    {0xa299a459f92d0361ull, "fp_t_tcb_C", 0, nxrt::gfx::TexScaleRule::Mul, 35 * 4, 1},       // [35].xy
    {0xa299a459f92d0361ull, "fp_t_tcb_E", 0, nxrt::gfx::TexScaleRule::Mul, 35 * 4 + 2, 1},   // [35].zw
    XC1_SHADOW_CASCADES(0x3bfd76e981a8a250ull),
    XC1_SHADOW_MAP(0x3bfd76e981a8a250ull, "fp_t_tcb_10", 40, 41),
    {0x3bfd76e981a8a250ull, "fp_t_tcb_10", 0, nxrt::gfx::TexScaleRule::Mul, 34 * 4, 1},      // [34].xy
    XC1_SHADOW_CASCADES(0x477de85c14a28f96ull),
    XC1_SHADOW_CASCADES(0xd1e33c5fce50011aull),
    XC1_SHADOW_CASCADES(0xef5a50554a300cb9ull),
};
#undef XC1_SHADOW_CASCADES
#undef XC1_SHADOW_MAP

// Section 4's rules, before the NVN back end starts (main(), ahead of install_backend and the shader prepare): every module and program
// layout the prepare or the prewarm makes must already see them.
void register_shader_rules() {
    nxrt::gfx::set_tex_scale_rules(kShadowResolveRules, std::size(kShadowResolveRules));
}

// Called from main() once the modules are mapped: the lib_nx.ini overrides must be in place before the guest first mounts the RomFS.
void install(uint64_t main_base) {
    prepare_lib_nx();
    arm_poke_file(main_base);       // XC1DE_GFX_POKE_FILE (development only, debug mode)
    arm_map_distances(main_base);   // grass distance (map data scaled as areas load, and live)
    arm_live(main_base);            // F1 graphics options applied live (reads nothing until one is saved)
    arm_fade_probe(main_base);      // XC1DE_GFX_FADE_PROBE=1 (development only, debug mode)
}

}  // namespace xc1de_gfx
