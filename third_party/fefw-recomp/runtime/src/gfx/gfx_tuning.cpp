// SPDX-License-Identifier: GPL-3.0-or-later
#include "nxrt/gfx_tuning.h"

namespace nxrt::gfx {

Tuning& tuning() {
    static Tuning t;
    return t;
}

namespace {
const TexScaleRule* g_rules = nullptr;
size_t g_rule_count = 0;
}  // namespace

void set_tex_scale_rules(const TexScaleRule* rules, size_t count) {
    g_rules = rules;
    g_rule_count = count;
}

const TexScaleRule* tex_scale_rules(size_t* count) {
    *count = g_rule_count;
    return g_rules;
}

}  // namespace nxrt::gfx
