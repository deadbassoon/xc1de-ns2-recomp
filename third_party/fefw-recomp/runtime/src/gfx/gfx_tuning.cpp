// SPDX-License-Identifier: GPL-3.0-or-later
#include "nxrt/gfx_tuning.h"

#include "nxrt/log.h"

namespace nxrt::gfx {

Tuning& tuning() {
    static Tuning t;
    return t;
}

namespace {
std::atomic<const TexScaleRule*> g_rules{nullptr};
std::atomic<size_t> g_rule_count{0};
std::atomic<bool> g_rules_read{false};   // a shader module or program layout asked for the rules (issue 0046 review round 3)
}  // namespace

bool set_tex_scale_rules(const TexScaleRule* rules, size_t count) {
    if (g_rules_read.load(std::memory_order_acquire)) {
        NXLOG_E("gfx", "tex-scale rules: %zu rules set after the first shader module or program layout was made: refused (a layout made "
                "without the rules lacks the support buffer a rewritten module reads; register them before the NVN back end starts)", count);
        return false;
    }
    g_rule_count.store(count, std::memory_order_relaxed);
    g_rules.store(rules, std::memory_order_release);
    NXLOG_I("gfx", "tex-scale rules: %zu registered", count);
    return true;
}

const TexScaleRule* tex_scale_rules(size_t* count) {
    g_rules_read.store(true, std::memory_order_release);
    const TexScaleRule* r = g_rules.load(std::memory_order_acquire);
    *count = r ? g_rule_count.load(std::memory_order_relaxed) : 0;
    return r;
}

}  // namespace nxrt::gfx
