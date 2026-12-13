// SPDX-License-Identifier: GPL-3.0-or-later
// Unit tests for live config values: config_generation() and ConfigValue / DebugFlag (nxrt/config_value.h), which the dev panel relies on
// to change a key while the game runs.
//   scripts\tt_unit.cmd config_live tests\test_config_live.cpp src\diag\config.cpp src\diag\ini_merge.cpp src\diag\log.cpp
#include "test_framework.h"

#include "nxrt/config.h"
#include "nxrt/config_value.h"

#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

NXTEST_GROUP(config_live)

using namespace nxrt;

namespace {
void clear_env() {
    _putenv_s("NXRT_DEBUG_ENABLED", "");
    _putenv_s("NXRT_NVN_TRACE_TEX_EVENTS", "");
    _putenv_s("NXRT_LIVETEST_FLAG", "");
}

// Namespace scope, as the runtime declares them: registered as live before any test runs.
const ConfigValue<int64_t> g_ns_value{"livetest", "registered", 3};

// Drives ConfigValue's cache directly, as two threads that read across a generation bump would.
struct Probe : ConfigValue<int64_t> {
    using ConfigValue::ConfigValue;
    using ConfigValue::publish;
    using ConfigValue::cached_generation;
    using ConfigValue::cached;
};
}  // namespace

NXTEST(config_live_generation_moves_on_every_change) {
    clear_env();
    config_clear();
    const uint64_t g0 = config_generation();
    config_set("livetest", "a", "1");
    const uint64_t g1 = config_generation();
    CHECK(g1 > g0);
    config_set("livetest", "a", "1");          // the same value again still counts as a change
    CHECK(config_generation() > g1);
    const uint64_t g2 = config_generation();
    config_load_string("[livetest]\na = 2\n");
    CHECK(config_generation() > g2);
    const uint64_t g3 = config_generation();
    config_clear();
    CHECK(config_generation() > g3);
    const uint64_t g4 = config_generation();
    (void)config_get_int("livetest", "a", 0);  // reading is not a change
    CHECK(config_generation() == g4);
}

NXTEST(config_live_flag_follows_config_set) {
    clear_env();
    config_clear();
    DebugFlag flag("livetest", "flag");
    CHECK(!flag.get());
    config_set("livetest", "flag", "1");
    CHECK(flag.get());                          // no restart, no new object: the next read sees it
    config_set("livetest", "flag", "off");
    CHECK(!flag);
    ConfigValue<std::string> path("livetest", "path", "default.txt");
    CHECK(path.get() == "default.txt");
    config_set("livetest", "path", "other.txt");
    CHECK(path.get() == "other.txt");
    ConfigValue<double> scale("livetest", "scale", 1.5);
    CHECK(scale.get() == 1.5);
    config_set("livetest", "scale", "2.25");
    CHECK(scale.get() == 2.25);
    _putenv_s("NXRT_LIVETEST_FLAG", "1");       // the environment still wins over config_set (read at the next generation)
    config_set("livetest", "flag", "0");
    CHECK(flag.get());
    _putenv_s("NXRT_LIVETEST_FLAG", "");
    config_clear();
    CHECK(!flag.get());
}

NXTEST(config_live_debug_key_needs_debug_mode) {
    clear_env();
    config_clear();
    CHECK(config_is_debug_key("nvn", "trace_tex_events"));
    ConfigValue<int64_t> tev("nvn", "trace_tex_events", 0);
    config_set("nvn", "trace_tex_events", "1");
    CHECK(tev.get() == 0);                      // set, but debug mode is off
    config_set("debug", "enabled", "1");
    CHECK(tev.get() == 1);                      // turning debug mode on is a config change: the value follows
    config_set("nvn", "trace_tex_events", "0");
    CHECK(tev.get() == 0);
    config_set("nvn", "trace_tex_events", "1");
    config_set("debug", "enabled", "0");
    CHECK(tev.get() == 0);                      // and off again
    config_clear();
}

NXTEST(config_live_registry_and_debug_list) {
    CHECK(config_is_live("livetest", "registered"));
    CHECK(config_is_live("LIVETEST", "Registered"));   // case-insensitive like every key
    CHECK(!config_is_live("livetest", "never_declared"));
    CHECK(g_ns_value.get() == 3);
    bool found = false;
    for (const auto& k : config_debug_keys())
        if (k.first == "nvn" && k.second == "trace_tex_events") found = true;
    CHECK(found);
    CHECK(!config_debug_keys().empty());
}

NXTEST(config_live_older_read_does_not_overwrite_newer) {
    clear_env();
    config_clear();
    Probe p("livetest", "race", 0);
    config_set("livetest", "race", "1");
    const uint64_t g_old = config_generation();   // thread A read 1 at this generation...
    config_set("livetest", "race", "2");
    const uint64_t g_new = config_generation();   // ...thread B read 2 at the next one, and publishes first
    p.publish(2, g_new);
    p.publish(1, g_old);                           // A publishes late: must not leave the new generation next to its old value
    CHECK(p.cached_generation() == g_new);
    CHECK(p.cached() == 2);
    CHECK(p.get() == 2);
    config_clear();
}

NXTEST(config_live_threads_end_on_the_last_value) {
    clear_env();
    config_clear();
    ConfigValue<int64_t> v("livetest", "stress", 0);
    std::atomic<bool> stop{false};
    std::vector<std::thread> readers;
    for (int i = 0; i < 4; ++i)
        readers.emplace_back([&] { while (!stop.load()) (void)v.get(); });
    for (int i = 1; i <= 20000; ++i) config_set("livetest", "stress", std::to_string(i).c_str());
    stop.store(true);
    for (auto& r : readers) r.join();
    CHECK(v.get() == 20000);
    config_clear();
}

NXTEST(config_live_key_type_and_peek) {
    clear_env();
    config_clear();
    char kind = 0;
    std::string def;
    CHECK(config_key_type("livetest", "registered", &kind, &def));   // declared as ConfigValue<int64_t>, default 3
    CHECK(kind == 'i' && def == "3");
    CHECK(!config_key_type("livetest", "never_read", &kind, &def));
    (void)config_get_bool("livetest", "a_bool", true);
    CHECK(config_key_type("livetest", "a_bool", &kind, &def) && kind == 'b' && def == "true");
    (void)config_get_str("livetest", "a_str", "x.txt");
    CHECK(config_key_type("livetest", "a_str", &kind, &def) && kind == 's' && def == "x.txt");
    std::string v;
    const char* src = nullptr;
    CHECK(!config_peek("livetest", "a_str", &v, &src));
    config_set("livetest", "a_str", "y.txt");
    CHECK(config_peek("livetest", "a_str", &v, &src) && v == "y.txt" && std::string(src) == "ini");
    config_set("nvn", "trace_tex_events", "1");                       // a debugging key outside debug mode: unset
    CHECK(!config_peek("nvn", "trace_tex_events", &v, nullptr));
    config_clear();
}
