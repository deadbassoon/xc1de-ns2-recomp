// SPDX-License-Identifier: GPL-3.0-or-later
// [nvn] fragment-shader hash lists (cull_off_fs, depth_write_fs, earlyz_fs, ...): "does the bound fragment shader's hash start with
// one of the comma-separated prefixes of config key K". Called several times per draw, so a key is looked up by the address of its
// string literal (a linear scan over a handful of entries, no string built) and the answer for the last shader is memoised per key.
// A list of "auto" or "*" matches every shader. An empty list answers false without looking at the shader.
#pragma once
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace nxrt::nvn {

inline std::vector<std::string> fs_list_parse(const std::string& s) {
    std::vector<std::string> v;
    size_t i = 0;
    while (i < s.size()) {
        size_t j = s.find(',', i);
        if (j == std::string::npos) j = s.size();
        if (j > i) v.push_back(s.substr(i, j - i));
        i = j + 1;
    }
    return v;
}

// The reference rule (also the old implementation's answer): not the fast path, no memo.
inline bool fs_list_hash_matches(const std::vector<std::string>& list, const std::string& hash) {
    if (list.empty()) return false;
    if (list.size() == 1 && (list[0] == "auto" || list[0] == "*")) return true;
    for (const std::string& p : list)
        if (!p.empty() && hash.compare(0, p.size(), p) == 0) return true;
    return false;
}

// Source(key) -> std::string: the config text of the key.
template <class Source>
class FsListCache {
public:
    explicit FsListCache(Source src) : src_(std::move(src)) {}

    // `hash` is null when no fragment shader is bound (false). The memo trusts that a hash object keeps its address and text.
    bool matches(const char* key, const std::string* hash) {
        Entry* e = find(key);
        if (e->empty) return false;
        if (!hash) return false;
        if (e->last_hash == hash) return e->last_res;
        const bool res = fs_list_hash_matches(e->list, *hash);
        e->last_hash = hash;
        e->last_res = res;
        return res;
    }

private:
    struct Entry {
        const char* key = nullptr;
        std::vector<std::string> list;
        bool empty = true;
        const std::string* last_hash = nullptr;
        bool last_res = false;
    };
    static constexpr size_t kFast = 16;

    Entry* find(const char* key) {
        for (size_t i = 0; i < n_; ++i)
            if (fast_[i].key == key) return &fast_[i];
        Entry* e;
        if (n_ < kFast) {
            e = &fast_[n_++];
            e->key = key;
        } else {
            auto it = slow_.find(key);                  // more distinct literals than slots: a map, still correct
            if (it != slow_.end()) return &it->second;
            e = &slow_[key];
        }
        e->list = fs_list_parse(src_(key));
        e->empty = e->list.empty();
        return e;
    }

    Source src_;
    Entry fast_[kFast];
    size_t n_ = 0;
    std::map<std::string, Entry> slow_;
};

}  // namespace nxrt::nvn
