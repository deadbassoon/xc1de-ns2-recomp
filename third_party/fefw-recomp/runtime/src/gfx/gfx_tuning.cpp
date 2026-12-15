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
uint32_t g_rule_blocks = 0;
}  // namespace

void set_tex_scale_rules(const TexScaleRule* rules, size_t count) {
    uint32_t blocks = 0;
    for (size_t i = 0; i < count; ++i)
        if (rules[i].block < 32) blocks |= 1u << rules[i].block;
    g_rules = rules;
    g_rule_count = count;
    g_rule_blocks = blocks;
}

const TexScaleRule* tex_scale_rules(size_t* count) {
    *count = g_rule_count;
    return g_rules;
}

uint32_t tex_scale_rule_blocks() { return g_rule_blocks; }

void apply_tex_scale_rule(float* floats, size_t n, const TexScaleRule& rule, float s, uint32_t w, uint32_t h) {
    if (!(s > 0.0f) || s == 1.0f) return;
    for (size_t r = 0; r < rule.rows; ++r) {
        const size_t x = static_cast<size_t>(rule.first) + 4 * r;
        if (x + 1 >= n) break;
        switch (rule.kind) {
            case TexScaleRule::Mul:
                floats[x] *= s;
                floats[x + 1] *= s;
                break;
            case TexScaleRule::Div:
                floats[x] /= s;
                floats[x + 1] /= s;
                break;
            case TexScaleRule::HalfTexel:
                if (w) floats[x] -= 0.5f / static_cast<float>(w) * (1.0f - 1.0f / s);
                if (h) floats[x + 1] -= 0.5f / static_cast<float>(h) * (1.0f - 1.0f / s);
                break;
        }
    }
}

}  // namespace nxrt::gfx
