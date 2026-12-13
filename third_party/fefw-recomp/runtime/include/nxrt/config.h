// SPDX-License-Identifier: GPL-3.0-or-later
// Configuration: an ini file plus environment-variable switches.
//   [section]
//   key = value        ; comment    # comment
// Lookup order for config_get_*("diag", "watchdog_seconds", def):
//   1. environment variable NXRT_DIAG_WATCHDOG_SECONDS   (NXRT_ + upper-case section + '_' + upper-case key)
//   2. the ini value
//   3. the default
// Keys outside any section use the section name "" and the env name NXRT_<KEY>.
#pragma once
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace nxrt {

// Loads (replaces) the ini from a file. Returns false when the file cannot be read (the config stays empty).
bool config_load_file(const char* path);
// Loads from a string (tests). Replaces the current ini content.
void config_load_string(const char* text);
void config_clear();
// Programmatic override, as if it were in the ini (tests, command-line options). Env still wins over it.
void config_set(const char* section, const char* key, const char* value);

std::string config_get_str(const char* section, const char* key, const char* def = "");
int64_t config_get_int(const char* section, const char* key, int64_t def = 0);      // decimal, 0x hex, optional k/m/g suffix not supported
double config_get_double(const char* section, const char* key, double def = 0.0);
bool config_get_bool(const char* section, const char* key, bool def = false);       // 1/0 true/false yes/no on/off, case-insensitive
bool config_has(const char* section, const char* key);                              // set by env or ini

// Debug mode: [debug] enabled (NXRT_DEBUG_ENABLED), the launcher's "Debug mode", off by default. Outside it the debugging keys
// (probes, traces, profilers, dumps, A/B switches; the list is in config.cpp and docs/CONFIG.md) read as their defaults whatever
// the ini or the environment says (source "debug off"), and debugging hotkeys should do nothing.
bool config_debug_enabled();
bool config_is_debug_key(const char* section, const char* key);

// ---- live values (the dev panel changes keys with config_set while the game runs; nxrt/config_value.h) ----
// Moves after every change of the in-memory config (config_set, config_write, config_load_*, config_clear). Environment variables
// changed at run time do not move it. A reader that caches a value reads it again when the generation has moved.
uint64_t config_generation();
// The debugging keys (the list in config.cpp), section and key in table order.
std::vector<std::pair<std::string, std::string>> config_debug_keys();
// Keys read through a ConfigValue: a change applies without a restart. ConfigValue's constructor registers its key, with its type
// ('b' bool, 'i' int, 'd' double, 's' string) and default as text, as config_key_type reports them.
void config_note_live(const char* section, const char* key, char kind = 0, const char* def = nullptr);
bool config_is_live(const char* section, const char* key);
// What the code reads a key as: kind 'b' bool, 'i' int, 'd' double, 's' string, and the default it passes (as text). False while no
// code has read the key yet nor declared a ConfigValue for it. The dev panel shows a debugging key by its type.
bool config_key_type(const char* section, const char* key, char* kind, std::string* def);
// The value the environment or the ini gives a key (a debugging key outside debug mode: none) and where it came from, without counting as
// a read (the config dump lists reads). False: unset, the key reads as its default.
bool config_peek(const char* section, const char* key, std::string* value, const char** source = nullptr);

// Where a value came from: "env", "ini" or "default". For the startup dump.
const char* config_source(const char* section, const char* key);
// Logs (Info, tag "config") every key read so far with its effective value and source.
void config_log_effective();
// The environment variable name used for a key, e.g. NXRT_DIAG_WATCHDOG_SECONDS.
std::string config_env_name(const char* section, const char* key);

// ---- writing the player's ini back (the F1 menu; diag/ini_merge.cpp) ----
// The ini file config_load_file() was last given, read or not (empty: none; config_load_string() leaves it as it was).
std::string config_file_path();
// Merges ini text without losing what a person wrote: `updates` is ini text whose keys replace the values of the same keys in `base` in
// place (every occurrence; the line's indent and trailing comment stay), keys `base` lacks go after the last key of their section, sections
// it lacks at the end. Comments, blank lines, key order and keys `updates` does not name are kept. A section listed in `replace_sections`
// (lower case, e.g. "bindings.play") is replaced whole by the update's lines instead (sections whose keys repeat). An empty base gives
// `updates` as it is. Section and key names compare case-insensitively.
std::string ini_merge(const std::string& base, const std::string& updates, const std::vector<std::string>& replace_sections = {});
// Writes `key = value` into config_file_path() (merged as ini_merge does; a temp file renamed over it) and config_set()s it so later reads
// see it (an environment variable still wins). False, with *err, when there is no ini path or the file cannot be written.
bool config_write(const char* section, const char* key, const std::string& value, std::string* err = nullptr);

}  // namespace nxrt
