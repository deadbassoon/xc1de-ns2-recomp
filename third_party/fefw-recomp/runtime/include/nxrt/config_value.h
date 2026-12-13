// SPDX-License-Identifier: GPL-3.0-or-later
// A config key read live: ConfigValue<T> caches the value and reads it again only when config_generation() has moved, so a key the dev
// panel changes with config_set (or config_write) takes effect at the next get() without a restart, at the cost of one atomic load per
// call otherwise. The debug-mode rule (config.h config_debug_enabled) applies as for config_get_*: a debugging key reads as its default
// outside debug mode, and turning debug mode on or off is a config change too.
//
// Declare one at namespace scope (constructed at load, so the dev panel can list the key as live from the start):
//   const nxrt::DebugFlag g_draw_bt{"nvn", "draw_bt"};
//   if (g_draw_bt) ...
// T is bool, int64_t, double or std::string. Any thread.
#pragma once
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>
#include <type_traits>
#include <utility>

#include "nxrt/config.h"

namespace nxrt {

template <class T>
class ConfigValue {
    static_assert(std::is_same_v<T, bool> || std::is_same_v<T, int64_t> || std::is_same_v<T, double> || std::is_same_v<T, std::string>,
                  "ConfigValue<T>: T is bool, int64_t, double or std::string");

public:
    ConfigValue(const char* section, const char* key, T def = T()) : section_(section), key_(key), def_(std::move(def)) {
        if constexpr (std::is_same_v<T, bool>) config_note_live(section, key, 'b', def_ ? "true" : "false");
        else if constexpr (std::is_same_v<T, int64_t>) config_note_live(section, key, 'i', std::to_string(def_).c_str());
        else if constexpr (std::is_same_v<T, double>) {
            char b[32];
            std::snprintf(b, sizeof b, "%g", def_);
            config_note_live(section, key, 'd', b);
        }
        else config_note_live(section, key, 's', def_.c_str());
    }
    ConfigValue(const ConfigValue&) = delete;
    ConfigValue& operator=(const ConfigValue&) = delete;

    T get() const {
        const uint64_t g = config_generation();   // before the read: a change during it leaves the cache one generation behind
        if (seen_.load(std::memory_order_acquire) == g) return load();
        T v = read();
        publish(v, g);
        return v;
    }
    operator T() const { return get(); }
    const char* section() const { return section_; }
    const char* key() const { return key_; }

protected:
    // Value and generation go in together, and only when newer than what is cached: two threads that read across a bump could
    // otherwise leave the new generation next to the old value, stuck until the next change.
    void publish(const T& v, uint64_t g) const {
        std::lock_guard<std::mutex> lk(mu_);
        if (seen_.load(std::memory_order_relaxed) >= g) return;
        if constexpr (std::is_same_v<T, std::string>) value_ = v;
        else value_.store(v, std::memory_order_relaxed);
        seen_.store(g, std::memory_order_release);
    }
    uint64_t cached_generation() const { return seen_.load(std::memory_order_acquire); }
    T cached() const { return load(); }

private:
    T read() const {
        if constexpr (std::is_same_v<T, bool>) return config_get_bool(section_, key_, def_);
        else if constexpr (std::is_same_v<T, int64_t>) return config_get_int(section_, key_, def_);
        else if constexpr (std::is_same_v<T, double>) return config_get_double(section_, key_, def_);
        else return config_get_str(section_, key_, def_.c_str());
    }
    using Slot = std::conditional_t<std::is_same_v<T, std::string>, std::string, std::atomic<T>>;
    T load() const {
        if constexpr (std::is_same_v<T, std::string>) {
            std::lock_guard<std::mutex> lk(mu_);
            return value_;
        } else {
            return value_.load(std::memory_order_relaxed);
        }
    }

    const char* section_;
    const char* key_;
    T def_;
    mutable std::atomic<uint64_t> seen_{0};   // config_generation() starts at 1: the first get() reads
    mutable Slot value_{};
    mutable std::mutex mu_;                   // publish(); std::string reads
};

using DebugFlag = ConfigValue<bool>;

}  // namespace nxrt
