// SPDX-License-Identifier: GPL-3.0-or-later
// nxrt/gfx_tuning.h TexScaleRule: uniform floats that follow the scale of a texture the draw samples. The block is XC1DE's sun-shadow
// resolve (fs a299a459f92d0361, fp_c3, 720 bytes) with the values of a traced frame (issue 0046, run I): the console's map sizes
// 1024 / 2048 in rows 34 / 35, four taps half a texel apart per map, half a texel inside each light matrix's translation.
#include <cmath>
#include <cstring>
#include <iterator>

#include "test_framework.h"

#include "nxrt/gfx_tuning.h"

NXTEST_GROUP(tex_scale_rules)

namespace {

using nxrt::gfx::TexScaleRule;

constexpr size_t kFloats = 180;   // 720 bytes
constexpr uint64_t kFs = 0xa299a459f92d0361ull;

// the game module's list for this shader (xc1de/src/features/gfx_ns2.cpp section 4)
constexpr TexScaleRule kRules[] = {
    {kFs, "fp_t_tcb_A", 3, TexScaleRule::HalfTexel, 7 * 4, 1},   {kFs, "fp_t_tcb_A", 3, TexScaleRule::Div, 16 * 4, 4},
    {kFs, "fp_t_tcb_C", 3, TexScaleRule::HalfTexel, 11 * 4, 1},  {kFs, "fp_t_tcb_C", 3, TexScaleRule::Div, 20 * 4, 4},
    {kFs, "fp_t_tcb_E", 3, TexScaleRule::HalfTexel, 15 * 4, 1},  {kFs, "fp_t_tcb_E", 3, TexScaleRule::Div, 24 * 4, 4},
    {kFs, "fp_t_tcb_10", 3, TexScaleRule::HalfTexel, 40 * 4, 1}, {kFs, "fp_t_tcb_10", 3, TexScaleRule::Div, 41 * 4, 4},
    {kFs, "fp_t_tcb_10", 3, TexScaleRule::Mul, 34 * 4, 1},       {kFs, "fp_t_tcb_A", 3, TexScaleRule::Mul, 34 * 4 + 2, 1},
    {kFs, "fp_t_tcb_C", 3, TexScaleRule::Mul, 35 * 4, 1},        {kFs, "fp_t_tcb_E", 3, TexScaleRule::Mul, 35 * 4 + 2, 1},
};

uint32_t game_size(const char* sampler) { return std::strcmp(sampler, "fp_t_tcb_C") == 0 ? 2048u : 1024u; }

void set4(float* f, int row, float x, float y, float z, float w) {
    f[row * 4] = x, f[row * 4 + 1] = y, f[row * 4 + 2] = z, f[row * 4 + 3] = w;
}

// every float has a value of its own (1000 + index) except the ones the game's constants are known for
void fill(float* f) {
    for (size_t i = 0; i < kFloats; ++i) f[i] = 1000.0f + static_cast<float>(i);
    const float sx[4] = {-1, 1, -1, 1}, sy[4] = {-1, -1, 1, 1};
    for (int t = 0; t < 4; ++t) {
        set4(f, 16 + t, sx[t] / 2048.0f, sy[t] / 2048.0f, -0.0002f, 0.0f);    // tcb_A, 1024
        set4(f, 20 + t, sx[t] / 4096.0f, sy[t] / 4096.0f, -0.00067f, 0.0f);   // tcb_C, 2048
        set4(f, 24 + t, sx[t] / 2048.0f, sy[t] / 2048.0f, -0.0002f, 0.0f);    // tcb_E, 1024
        set4(f, 41 + t, sx[t] / 2048.0f, sy[t] / 2048.0f, -0.0002f, 0.0f);    // tcb_10, 1024
    }
    set4(f, 34, 1024, 1024, 1024, 1024);
    set4(f, 35, 2048, 2048, 1024, 1024);
    set4(f, 7, 0.25f, 0.5f, 0.75f, 1.0f);    // translations: uv in .xy, depth in .z
    set4(f, 11, 0.125f, 0.625f, 0.5f, 1.0f);
    set4(f, 15, 0.375f, 0.875f, 0.25f, 1.0f);
    set4(f, 40, 0.0625f, 0.4375f, 0.5f, 1.0f);
}

void apply_all(float* f, size_t n, float s) {
    for (const TexScaleRule& r : kRules) nxrt::gfx::apply_tex_scale_rule(f, n, r, s, game_size(r.sampler), game_size(r.sampler));
}

bool near(float a, float b) { return std::fabs(a - b) <= 1e-7f * std::fmax(1.0f, std::fabs(b)); }

}  // namespace

NXTEST(scale_4_gives_the_filter_of_the_larger_maps) {
    float f[kFloats], g[kFloats];
    fill(f);
    std::memcpy(g, f, sizeof f);
    apply_all(f, kFloats, 4.0f);

    // sizes: [34] = 4096 (tcb_10 in .xy, tcb_A in .zw), [35] = (8192, 8192, 4096, 4096)
    for (int c = 0; c < 4; ++c) CHECK_EQ(f[34 * 4 + c], 4096.0f);
    CHECK_EQ(f[35 * 4], 8192.0f);
    CHECK_EQ(f[35 * 4 + 1], 8192.0f);
    CHECK_EQ(f[35 * 4 + 2], 4096.0f);
    CHECK_EQ(f[35 * 4 + 3], 4096.0f);
    // taps: half a texel of the larger map; the depth bias (.z) and .w stay
    const int rows[4] = {16, 20, 24, 41};
    const float half[4] = {1.0f / 8192.0f, 1.0f / 16384.0f, 1.0f / 8192.0f, 1.0f / 8192.0f};
    for (int m = 0; m < 4; ++m)
        for (int t = 0; t < 4; ++t) {
            const int at = (rows[m] + t) * 4;
            CHECK_EQ(std::fabs(f[at]), half[m]);
            CHECK_EQ(std::fabs(f[at + 1]), half[m]);
            CHECK((f[at] < 0) == (g[at] < 0) && (f[at + 1] < 0) == (g[at + 1] < 0));
            CHECK_EQ(f[at + 2], g[at + 2]);
            CHECK_EQ(f[at + 3], g[at + 3]);
        }
    // the half texel in the matrices: 0.5 console texel becomes 0.5 texel of the larger map (0.375 console texel less); depth stays
    const int mats[4] = {7, 11, 15, 40};
    const float size[4] = {1024, 2048, 1024, 1024};
    for (int m = 0; m < 4; ++m) {
        const int at = mats[m] * 4;
        CHECK(near(g[at] - f[at], 0.375f / size[m]));
        CHECK(near(g[at + 1] - f[at + 1], 0.375f / size[m]));
        CHECK_EQ(f[at + 2], g[at + 2]);
        CHECK_EQ(f[at + 3], g[at + 3]);
    }
    // nothing else moves: 4 x (2 + 8) + 8 floats changed
    size_t changed = 0;
    for (size_t i = 0; i < kFloats; ++i) changed += f[i] != g[i];
    CHECK_EQ(changed, size_t{48});
}

NXTEST(scale_2_halves) {
    float f[kFloats], g[kFloats];
    fill(f);
    std::memcpy(g, f, sizeof f);
    apply_all(f, kFloats, 2.0f);
    CHECK_EQ(f[34 * 4], 2048.0f);
    CHECK_EQ(f[35 * 4], 4096.0f);
    CHECK_EQ(f[16 * 4], -1.0f / 4096.0f);
    CHECK(near(g[7 * 4] - f[7 * 4], 0.25f / 1024.0f));
}

NXTEST(scale_1_leaves_the_block_alone) {
    float f[kFloats], g[kFloats];
    fill(f);
    std::memcpy(g, f, sizeof f);
    apply_all(f, kFloats, 1.0f);
    CHECK(std::memcmp(f, g, sizeof f) == 0);
}

NXTEST(a_short_block_is_not_written_past_its_end) {
    float f[kFloats], g[kFloats];
    fill(f);
    std::memcpy(g, f, sizeof f);
    apply_all(f, 18 * 4 + 1, 4.0f);   // ends inside row 18: rows 16 and 17 of tcb_A's taps and the matrix row 7 fit
    CHECK_EQ(f[16 * 4], -1.0f / 8192.0f);
    CHECK_EQ(f[17 * 4 + 1], -1.0f / 8192.0f);
    CHECK(std::memcmp(f + 18 * 4, g + 18 * 4, (kFloats - 18 * 4) * sizeof(float)) == 0);
}

NXTEST(the_registered_list_reports_its_blocks) {
    size_t n = 99;
    nxrt::gfx::set_tex_scale_rules(kRules, std::size(kRules));
    CHECK(nxrt::gfx::tex_scale_rules(&n) == kRules);
    CHECK_EQ(n, std::size(kRules));
    CHECK_EQ(nxrt::gfx::tex_scale_rule_blocks(), 1u << 3);
    nxrt::gfx::set_tex_scale_rules(nullptr, 0);
    CHECK_EQ(nxrt::gfx::tex_scale_rule_blocks(), 0u);
}
