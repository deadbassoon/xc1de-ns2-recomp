// SPDX-License-Identifier: GPL-3.0-or-later
#include "nxrt/config.h"

#include "nxrt/log.h"

#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace nxrt {
namespace {

// Lock discipline: g_mu is only held for plain data access. Nothing here calls logf while holding it;
// config_log_effective copies the snapshot first and logs after the lock is released.

struct Seen {
    std::string section;   // as first queried
    std::string key;       // as first queried
    std::string value;     // effective value, as text
    std::string source;    // "env", "ini" or "default"
};

std::mutex g_mu;
// canonical id ("section" 0x1F "key", lower-case) -> value. config_set values live here too (source "ini").
std::unordered_map<std::string, std::string> g_ini;
// every key read so far, keyed by canonical id, ordered for a stable dump.
std::map<std::string, Seen> g_seen;
std::string g_file;   // the path config_load_file() was last given (config_file_path)
// config_generation(): bumped after every change of g_ini, so a ConfigValue (nxrt/config_value.h) knows when to read again.
std::atomic<uint64_t> g_gen{1};
void bump() { g_gen.fetch_add(1, std::memory_order_acq_rel); }
// Keys read through a ConfigValue (config_note_live): the dev panel marks them as following a change at once.
std::mutex& live_mu() {
    static std::mutex m;
    return m;
}
std::unordered_set<std::string>& live_ids() {
    static std::unordered_set<std::string> ids;   // function-local: ConfigValue objects at namespace scope register during static init
    return ids;
}
// What the code reads each key as (config_key_type): the first read or ConfigValue declaration wins; not cleared by config_clear.
// Under live_mu, function-local for the same reason.
struct KeyType {
    char kind;          // 'b', 'i', 'd' or 's'
    std::string def;    // the default the code passes, as text
};
std::unordered_map<std::string, KeyType>& key_types() {
    static std::unordered_map<std::string, KeyType> types;
    return types;
}
void note_type(const std::string& id, char kind, const std::string& def) {
    std::lock_guard<std::mutex> g(live_mu());
    key_types().try_emplace(id, KeyType{kind, def});
}

std::string S(const char* p) { return p ? std::string(p) : std::string(); }

bool is_space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f'; }

std::string trim(const std::string& s) {
    size_t b = 0, e = s.size();
    while (b < e && is_space(s[b])) ++b;
    while (e > b && is_space(s[e - 1])) --e;
    return s.substr(b, e - b);
}

std::string lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return s;
}

std::string canon_id(const std::string& section, const std::string& key) {
    std::string id = lower(trim(section));
    id += '\x1f';
    id += lower(trim(key));
    return id;
}

struct Found {
    bool found;
    std::string value;
    const char* source;
};

// Debugging keys: probes, traces, profilers, dumps and A/B switches. They are read only in debug mode ([debug] enabled, the
// launcher's "Debug mode"); otherwise they keep their defaults whatever the ini or the environment says, so a setting left on
// after an investigation costs nothing in normal play. Settings that change what the player gets (frame rate, upscaler, the
// [xc1de] ui_lerp interpolation, workaround switches) are not here, nor is [nvn] dump_missing: the launcher and Set up's
// shader prefill use it to collect the shaders the cache still lacks. docs/CONFIG.md lists the same keys under "Debug mode".
constexpr const char* kDebugKeys[][2] = {
    {"nvn", "trace_tex_size"}, {"nvn", "trace_gfx_wb"}, {"nvn", "trace_tex_events"}, {"nvn", "trace_tex_heal"}, {"nvn", "trace_frame"},
    {"nvn", "trace_after_fs"}, {"nvn", "trace_min_sec"}, {"nvn", "trace_sec"}, {"nvn", "trace_dump_tex"}, {"nvn", "trace_snap"},
    {"nvn", "trace_snap_fs"}, {"nvn", "trace_snap_sampled"}, {"nvn", "trace_snap_cs"}, {"nvn", "draw_log_vs"}, {"nvn", "draw_bt"},
    {"nvn", "frame_csv"}, {"shot", "strip"}, {"shot", "strip_dir"}, {"shot", "strip_from"}, {"shot", "strip_to"}, {"nvn", "shot_dir"}, {"nvn", "shot_frames"}, {"nvn", "log_first_calls"},
    {"nvn", "fb_debug"}, {"nvn", "fb_debug_hash"}, {"nvn", "debug_labels"}, {"nvn", "tex_prep_log"}, {"nvn", "tex_prep_verify"},
    {"nvn", "test_throw_every"}, {"nvn", "gpuperf_ab"}, {"nvn", "gpl_ab"}, {"nvn", "gpl_ab_pause"}, {"nvn", "trace_program_rewrite"}, {"nvn", "trace_vb_clobber"}, {"nvn", "defer_log"}, {"nvn", "snap_paths"},
    {"prof", "trace"}, {"prof", "trace_events"}, {"prof", "stall_ms"}, {"prof", "sample_hz"}, {"prof", "sample_out"},
    {"prof", "sample_offsets"}, {"prof", "sample_window_s"}, {"prof", "gpu_passes"},
    {"kernel", "wait_stats"}, {"kernel", "thread_log"}, {"kernel", "occupancy"}, {"sched", "place_log"},
    {"diag", "soak_csv"}, {"diag", "soak_interval_s"}, {"hle", "trace"}, {"hle", "trace_limit"},
    {"xc1de", "trace_dynres"}, {"xc1de", "main_probe"}, {"xc1de", "pass_probe"}, {"dlss", "dump_every"}, {"dlss", "dump_max"}, {"dlss", "verbose"}, {"dlss", "frame_gen_dump_every"}, {"dlss", "hot_file"},
    {"latency", "log_timings"}, {"latency", "ab_toggle_s"}, {"time", "log_every"}, {"time", "csv"},
    {"gfx", "banding_fix"}, {"gfx", "validation"}, {"gfx", "screenshot"}, {"gfx", "screenshot_frame"}, {"gfx", "log_fps"},
    {"audio", "wav_dump"}, {"audio", "stats_interval"}, {"media", "movie_log"}, {"menu", "debug_nav"},
    {"play", "log_status"}, {"play", "selftest"},
    {"fefw", "tw_probe"}, {"fefw", "clock_log"}, {"fefw", "prompt_dump"},
    // issue 0002: the runtime's former raw environment switches
    {"fiber", "trace"}, {"loader", "log_imports"}, {"input", "debug"}, {"media", "film_trace"}, {"media", "film_dump"},
    {"nvn", "mirror_sweep_diag"}, {"nvn", "dump_xfb"}, {"nvn", "dump_int_out"}, {"nvn", "trace_span"}, {"nvn", "test_mask0"},
    {"nvn", "test_logic_or"}, {"nvn", "test_logic_set"}, {"nvn", "test_logic_off"}, {"dlss", "scale"}, {"dlss", "min_scale"},
    {"nvn", "film_slot_trace"},   // issue 0027 (tools/dev/film_slots.py)
    {"nvn", "rec_hash"},          // issue 0076 (nvn_rec_hash.cpp: Vulkan stream equality hash, mt-replay A0)
    {"nvn", "replay_backend"},    // issues 0078, 0081 (nvn_rec.cpp: inline, loopback or thread records, mt-replay A1/A2)
    {"nvn", "rec_publish"},       // issue 0081 (nvn_rec.cpp: records between hand-overs to the back end)
    {"nvn", "rec_spin"},          // issue 0081 (nvn_rec.cpp: spins before a waiting thread yields)
    {"nvn", "rec_async_end"},     // issue 0083 (nvn_gpu.cpp: a thread-mode submission ends and is submitted on nvn-vk)
    {"nvn", "test_device_lost"},  // issue 0081 (nvn_gpu.cpp: a simulated device loss at the Nth batch submit)
    {"xc1de", "grass_probe"},     // issue 0032 (features/gfx_ns2.cpp: the grass cell pool)
    {"xc1de", "grass_trace"},     // issue 0032 (features/gfx_ns2.cpp: the thread of each wrapped map slot)
    {"xc1de", "grass_dense_max"}, // issues 0057, 0064 (features/gfx_ns2.cpp: the dense grass ring past 1.5x, until 0056's setting)
    {"xc1de", "grass_draw_ab"},   // issue 0060 (features/grass_draw.cpp: lifted and host grass draw compared per call)
    {"xc1de", "grass_place_ab"},  // issue 0110 (features/grass_place.cpp: lifted and host grass placement compared per cell / call)
    {"xc1de", "grass_cull_ab"},   // issue 0108 (features/grass_cull.cpp: lifted and host grass culls compared per call)
    {"xc1de", "grass_hold_s"},    // issue 0037 (features/gfx_ns2.cpp: grass held as if the enlarged effect arena were late)
    {"xc1de", "native_blend_check"},   // issue 0075 (features/pose_blend.cpp: lifted and host pose blend compared per call)
    {"memory", "heap_probe"},     // issue 0066 (features/mem_partitions.cpp: the game heap manager's high-water marks)
};

bool is_debug_key(const std::string& id) {
    static const std::unordered_set<std::string> ids = [] {
        std::unordered_set<std::string> m;
        for (const auto& k : kDebugKeys) m.insert(canon_id(k[0], k[1]));
        return m;
    }();
    return ids.count(id) != 0;
}

Found lookup_raw(const std::string& section, const std::string& key);

// env > ini > nothing; a debugging key outside debug mode is "debug off" (its default). Does not touch g_seen.
Found lookup(const std::string& section, const std::string& key) {
    if (is_debug_key(canon_id(section, key)) && !config_debug_enabled()) return {false, std::string(), "debug off"};
    return lookup_raw(section, key);
}

Found lookup_raw(const std::string& section, const std::string& key) {
    std::string env = config_env_name(section.c_str(), key.c_str());
    if (const char* e = std::getenv(env.c_str())) return {true, e, "env"};
    std::lock_guard<std::mutex> g(g_mu);
    auto it = g_ini.find(canon_id(section, key));
    if (it != g_ini.end()) return {true, it->second, "ini"};
    return {false, std::string(), "default"};
}

void record(const std::string& section, const std::string& key, const std::string& value, const char* source, char kind = 0,
            const std::string& def = std::string()) {
    if (kind) note_type(canon_id(section, key), kind, def);
    std::lock_guard<std::mutex> g(g_mu);
    Seen& s = g_seen[canon_id(section, key)];
    s.section = section;
    s.key = key;
    s.value = value;
    s.source = source;
}

bool parse_int(const std::string& raw, int64_t& out) {
    std::string s = trim(raw);
    size_t i = 0;
    bool neg = false;
    if (i < s.size() && s[i] == '-') {
        neg = true;
        ++i;
    }
    uint64_t base = 10;
    if (s.size() >= i + 2 && s[i] == '0' && (s[i + 1] == 'x' || s[i + 1] == 'X')) {
        base = 16;
        i += 2;
    }
    if (i >= s.size()) return false;
    uint64_t acc = 0;
    for (; i < s.size(); ++i) {
        char c = s[i];
        uint64_t d;
        if (c >= '0' && c <= '9')
            d = static_cast<uint64_t>(c - '0');
        else if (base == 16 && c >= 'a' && c <= 'f')
            d = static_cast<uint64_t>(c - 'a' + 10);
        else if (base == 16 && c >= 'A' && c <= 'F')
            d = static_cast<uint64_t>(c - 'A' + 10);
        else
            return false;
        if (acc > (UINT64_MAX - d) / base) return false;  // overflow
        acc = acc * base + d;
    }
    const uint64_t limit = neg ? static_cast<uint64_t>(INT64_MAX) + 1 : static_cast<uint64_t>(INT64_MAX);
    if (acc > limit) return false;
    out = neg ? static_cast<int64_t>(0 - acc) : static_cast<int64_t>(acc);
    return true;
}

bool parse_bool(const std::string& raw, bool& out) {
    std::string s = lower(trim(raw));
    if (s == "1" || s == "true" || s == "yes" || s == "on") {
        out = true;
        return true;
    }
    if (s == "0" || s == "false" || s == "no" || s == "off") {
        out = false;
        return true;
    }
    return false;
}

bool parse_double(const std::string& raw, double& out) {
    std::string s = trim(raw);
    if (s.empty()) return false;
    char* end = nullptr;
    double v = std::strtod(s.c_str(), &end);
    if (end != s.c_str() + s.size()) return false;
    out = v;
    return true;
}

// Parses one ini line into the current section and stores key/value pairs in `out`.
void parse_line(const std::string& line, std::string& section, std::unordered_map<std::string, std::string>& out) {
    std::string s = trim(line);
    if (s.empty()) return;
    char c0 = s[0];
    if (c0 == ';' || c0 == '#') return;  // whole-line comment
    if (c0 == '[') {
        size_t close = s.find(']');
        if (close == std::string::npos) return;  // garbage
        section = lower(trim(s.substr(1, close - 1)));
        return;
    }
    size_t eq = s.find('=');
    if (eq == std::string::npos) return;  // garbage
    std::string key = lower(trim(s.substr(0, eq)));
    if (key.empty()) return;
    std::string rest = s.substr(eq + 1);
    std::string value;
    size_t first = rest.find_first_not_of(" \t");
    if (first != std::string::npos && rest[first] == '"') {
        // quoted: take the text between the quotes verbatim; anything after the closing quote is ignored
        size_t close = rest.find('"', first + 1);
        if (close != std::string::npos)
            value = rest.substr(first + 1, close - first - 1);
        else
            value = trim(rest.substr(first + 1));
    } else {
        // unquoted: a ';' or '#' that follows whitespace starts a comment
        size_t cut = rest.size();
        for (size_t i = 1; i < rest.size(); ++i) {
            if ((rest[i] == ';' || rest[i] == '#') && is_space(rest[i - 1])) {
                cut = i;
                break;
            }
        }
        value = trim(rest.substr(0, cut));
    }
    out[canon_id(section, key)] = value;
}

std::unordered_map<std::string, std::string> parse_ini(const std::string& text) {
    std::unordered_map<std::string, std::string> out;
    std::string section;
    size_t start = 0;
    while (true) {
        size_t nl = text.find('\n', start);
        size_t end = (nl == std::string::npos) ? text.size() : nl;
        parse_line(text.substr(start, end - start), section, out);
        if (nl == std::string::npos) break;
        start = nl + 1;
    }
    return out;
}

void replace_ini(const std::string& text) {
    auto parsed = parse_ini(text);  // parse outside the lock
    {
        std::lock_guard<std::mutex> g(g_mu);
        g_ini = std::move(parsed);
    }
    bump();
}

std::string fmt_double(double v) {
    char b[64];
    std::snprintf(b, sizeof b, "%g", v);
    return b;
}

}  // namespace

bool config_load_file(const char* path) {
    {
        std::lock_guard<std::mutex> g(g_mu);
        g_file = S(path);
    }
    std::FILE* f = path ? std::fopen(path, "rb") : nullptr;
    if (!f) {
        config_clear();
        return false;
    }
    std::string text;
    char buf[4096];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) text.append(buf, n);
    std::fclose(f);
    replace_ini(text);
    return true;
}

void config_load_string(const char* text) { replace_ini(S(text)); }

std::string config_file_path() {
    std::lock_guard<std::mutex> g(g_mu);
    return g_file;
}

bool config_write(const char* section, const char* key, const std::string& value, std::string* err) {
    namespace fs = std::filesystem;
    const std::string path = config_file_path();
    if (path.empty()) {
        if (err) *err = "no ini file in use";
        return false;
    }
    // A value parse_line would cut (a comment character after a space, edge spaces, a leading quote) is written quoted.
    std::string v = value;
    bool quote = !v.empty() && (is_space(v.front()) || is_space(v.back()) || v.front() == '"');
    for (size_t i = 1; i < v.size() && !quote; ++i) quote = (v[i] == ';' || v[i] == '#') && is_space(v[i - 1]);
    if (quote) v = "\"" + v + "\"";
    std::string base;
    {
        std::ifstream in(path, std::ios::binary);
        if (in) base.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    const std::string sec = S(section);
    const std::string upd = (sec.empty() ? std::string() : "[" + sec + "]\n") + S(key) + " = " + v + "\n";
    const std::string text = ini_merge(base, upd);
    const std::string tmp = path + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) {
            if (err) *err = "cannot write " + tmp;
            return false;
        }
        out << text;
        out.flush();
        if (!out) {
            if (err) *err = "cannot write " + tmp;
            std::error_code ec;
            fs::remove(tmp, ec);
            return false;
        }
    }
    std::error_code ec;
    fs::rename(tmp, path, ec);
    if (ec) {
        std::error_code rm;
        fs::remove(tmp, rm);
        if (err) *err = "cannot replace " + path + ": " + ec.message();
        return false;
    }
    config_set(section, key, value.c_str());
    return true;
}

void config_clear() {
    {
        std::lock_guard<std::mutex> g(g_mu);
        g_ini.clear();
    }
    bump();
}

void config_set(const char* section, const char* key, const char* value) {
    {
        std::lock_guard<std::mutex> g(g_mu);
        g_ini[canon_id(S(section), S(key))] = S(value);
    }
    bump();
}

uint64_t config_generation() { return g_gen.load(std::memory_order_acquire); }

std::vector<std::pair<std::string, std::string>> config_debug_keys() {
    std::vector<std::pair<std::string, std::string>> out;
    for (const auto& k : kDebugKeys) out.emplace_back(k[0], k[1]);
    return out;
}

void config_note_live(const char* section, const char* key, char kind, const char* def) {
    {
        std::lock_guard<std::mutex> g(live_mu());
        live_ids().insert(canon_id(S(section), S(key)));
    }
    if (kind) note_type(canon_id(S(section), S(key)), kind, S(def));
}

bool config_key_type(const char* section, const char* key, char* kind, std::string* def) {
    std::lock_guard<std::mutex> g(live_mu());
    auto it = key_types().find(canon_id(S(section), S(key)));
    if (it == key_types().end()) return false;
    if (kind) *kind = it->second.kind;
    if (def) *def = it->second.def;
    return true;
}

bool config_peek(const char* section, const char* key, std::string* value, const char** source) {
    Found f = lookup(S(section), S(key));
    if (value) *value = f.found ? f.value : std::string();
    if (source) *source = f.source;
    return f.found;
}

bool config_is_live(const char* section, const char* key) {
    std::lock_guard<std::mutex> g(live_mu());
    return live_ids().count(canon_id(S(section), S(key))) != 0;
}

std::string config_get_str(const char* section, const char* key, const char* def) {
    std::string sec = S(section), k = S(key);
    Found f = lookup(sec, k);
    std::string v = f.found ? f.value : S(def);
    record(sec, k, v, f.source, 's', S(def));
    return v;
}

int64_t config_get_int(const char* section, const char* key, int64_t def) {
    std::string sec = S(section), k = S(key);
    Found f = lookup(sec, k);
    int64_t v = def;
    if (f.found) {
        int64_t parsed;
        if (parse_int(f.value, parsed)) v = parsed;  // invalid text: keep default
    }
    record(sec, k, std::to_string(v), f.source, 'i', std::to_string(def));
    return v;
}

double config_get_double(const char* section, const char* key, double def) {
    std::string sec = S(section), k = S(key);
    Found f = lookup(sec, k);
    double v = def;
    if (f.found) {
        double parsed;
        if (parse_double(f.value, parsed)) v = parsed;
    }
    record(sec, k, fmt_double(v), f.source, 'd', fmt_double(def));
    return v;
}

bool config_get_bool(const char* section, const char* key, bool def) {
    std::string sec = S(section), k = S(key);
    Found f = lookup(sec, k);
    bool v = def;
    if (f.found) {
        bool parsed;
        if (parse_bool(f.value, parsed)) v = parsed;
    }
    record(sec, k, v ? "true" : "false", f.source, 'b', def ? "true" : "false");
    return v;
}

bool config_debug_enabled() { return config_get_bool("debug", "enabled", false); }

bool config_is_debug_key(const char* section, const char* key) { return is_debug_key(canon_id(S(section), S(key))); }

bool config_has(const char* section, const char* key) {
    std::string sec = S(section), k = S(key);
    Found f = lookup(sec, k);
    record(sec, k, f.found ? f.value : std::string(), f.source);
    return f.found;
}

const char* config_source(const char* section, const char* key) {
    std::string sec = S(section), k = S(key);
    Found f = lookup(sec, k);
    record(sec, k, f.found ? f.value : std::string(), f.source);
    return f.source;
}

void config_log_effective() {
    std::vector<Seen> snap;
    {
        std::lock_guard<std::mutex> g(g_mu);
        snap.reserve(g_seen.size());
        for (const auto& kv : g_seen) snap.push_back(kv.second);
    }
    // logged outside the config lock (logf may call back into config through the [log] keys)
    for (const Seen& s : snap) {
        if (s.section.empty())
            logf(LogLevel::Info, "config", "%s = %s (%s)", s.key.c_str(), s.value.c_str(), s.source.c_str());
        else
            logf(LogLevel::Info, "config", "[%s] %s = %s (%s)", s.section.c_str(), s.key.c_str(), s.value.c_str(),
                 s.source.c_str());
    }
}

std::string config_env_name(const char* section, const char* key) {
    std::string n = "NXRT_";
    std::string sec = S(section);
    if (!sec.empty()) {
        n += sec;
        n += '_';
    }
    n += S(key);
    for (char& c : n) {
        if (c >= 'a' && c <= 'z')
            c = static_cast<char>(c - 'a' + 'A');
        else if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')))
            c = '_';
    }
    return n;
}

}  // namespace nxrt
