// SPDX-License-Identifier: GPL-3.0-or-later
// The [nvn] fragment-shader hash lists (src/gfx/nvn/nvn_fs_list.h): the per-key cache must answer exactly like the old
// 8-slot-memo implementation (kept below, verbatim in logic) for every list key x shader hash (issue 0049).
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "nvn_fs_list.h"
#include "test_framework.h"

NXTEST_GROUP(gfx_nvn_fs_list)

using namespace nxrt::nvn;

namespace {

// Config text per key (what config_get_str returns).
std::string cfg(const char* key) {
    static const std::map<std::string, std::string> m = {
        {"cull_off_fs", "8f50dea8,eb74"},   {"depth_write_fs", ""},        {"depth_func_flip_fs", ",,"},
        {"earlyz_fs", "auto"},              {"star_fs", "*"},              {"depth_off_fs", "a6db222b,,077c,fe21,3c39992a"},
        {"wireframe_fs", "x"},              {"auto_plus_fs", "auto,1234"}, {"empty_prefix_fs", ",abc"},
    };
    auto it = m.find(key);
    return it == m.end() ? std::string() : it->second;
}

// The implementation this replaces (nvn_replay.cpp before 0049), with S.stage[kFragment]->hash passed in.
struct OldImpl {
    const char* empty_keys[8] = {};
    const char* last_key[8] = {};
    const std::string* last_hash[8] = {};
    unsigned char last_res[8] = {};
    std::map<std::string, std::vector<std::string>> cache;
    bool matches(const char* key, const std::string* h) {
        const size_t eslot = (reinterpret_cast<uintptr_t>(key) >> 4) & 7u;
        if (empty_keys[eslot] == key) return false;
        if (!h) return false;
        const size_t slot = eslot;
        if (last_key[slot] == key && last_hash[slot] == h) return last_res[slot] != 0;
        auto it = cache.find(key);
        if (it == cache.end()) {
            std::vector<std::string> v;
            const std::string s = cfg(key);
            size_t i = 0;
            while (i < s.size()) {
                size_t j = s.find(',', i);
                if (j == std::string::npos) j = s.size();
                if (j > i) v.push_back(s.substr(i, j - i));
                i = j + 1;
            }
            it = cache.emplace(key, std::move(v)).first;
        }
        if (it->second.empty()) { empty_keys[eslot] = key; return false; }
        const std::vector<std::string>& list = it->second;
        if (list.size() == 1 && (list[0] == "auto" || list[0] == "*")) {
            last_key[slot] = key; last_hash[slot] = h; last_res[slot] = 1;
            return true;
        }
        bool res = false;
        for (const std::string& p : list)
            if (!p.empty() && h->compare(0, p.size(), p) == 0) { res = true; break; }
        last_key[slot] = key; last_hash[slot] = h; last_res[slot] = res ? 1 : 0;
        return res;
    }
};

// Distinct literals so every key has its own address (a few colliding in the old memo's slots by construction).
const char* const kKeys[] = {"cull_off_fs", "depth_write_fs", "depth_func_flip_fs", "earlyz_fs", "star_fs", "depth_off_fs", "wireframe_fs",
                             "auto_plus_fs", "empty_prefix_fs", "unknown_fs"};

}  // namespace

NXTEST(new_cache_equals_the_old_memo_over_all_keys_and_hashes) {
    std::vector<std::string> hashes = {"8f50dea8", "8f50dea8aaaa", "8f50dea", "eb74f4cb", "eb74", "eb7", "a6db222b", "077ceb59", "077c", "fe2136f8",
                                       "3c39992a", "1234abcd", "abcdef01", "x1", "xyz", "", "ffffffff", "3c39992", "a6db222"};
    OldImpl old;
    FsListCache fresh([](const char* k) { return cfg(k); });
    int mismatches = 0, trues = 0;
    for (int round = 0; round < 3; ++round)                       // later rounds hit the memos
        for (size_t hi = 0; hi < hashes.size(); ++hi)
            for (const char* k : kKeys) {
                const bool a = old.matches(k, &hashes[hi]);
                const bool b = fresh.matches(k, &hashes[hi]);
                const bool ref = fs_list_hash_matches(fs_list_parse(cfg(k)), hashes[hi]);
                trues += a;
                if (a != b || a != ref) ++mismatches;
            }
    CHECK_EQ(mismatches, 0);
    CHECK(trues > 20);                                            // the data does hit both answers
    CHECK(!fresh.matches("cull_off_fs", nullptr));               // no fragment shader bound
}

NXTEST(more_distinct_keys_than_fast_slots_still_answer_right) {
    // 40 distinct key strings (heap, so distinct addresses) overflow the fast slots into the map path.
    std::vector<std::string> keys;
    for (int i = 0; i < 40; ++i) keys.push_back("k" + std::to_string(i));
    FsListCache c([](const char* k) { return std::string(k) + ",zz"; });
    const std::string h1 = "k7abc", h2 = "zzz", h3 = "nope";
    for (int round = 0; round < 2; ++round)
        for (int i = 0; i < 40; ++i) {
            CHECK(c.matches(keys[i].c_str(), &h2));
            CHECK(!c.matches(keys[i].c_str(), &h3));
            CHECK_EQ(c.matches(keys[i].c_str(), &h1), i == 7);
        }
}
