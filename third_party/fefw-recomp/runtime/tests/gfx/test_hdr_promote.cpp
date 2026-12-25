// SPDX-License-Identifier: GPL-3.0-or-later
// hdr_nvn.h packed_alpha_one (issue 0136): an R11G11B10F texture kept as RGBA16F reads alpha as 1 through every swizzle.
#include "test_framework.h"

#include "extras/hdr_nvn.h"

NXTEST_GROUP(hdr_promote)

namespace {
constexpr VkComponentSwizzle I = VK_COMPONENT_SWIZZLE_IDENTITY, R = VK_COMPONENT_SWIZZLE_R, G = VK_COMPONENT_SWIZZLE_G, B = VK_COMPONENT_SWIZZLE_B,
                             A = VK_COMPONENT_SWIZZLE_A, ONE = VK_COMPONENT_SWIZZLE_ONE, ZERO = VK_COMPONENT_SWIZZLE_ZERO;
}

NXTEST(identity_alpha_reads_one) {
    const VkComponentMapping m = nxrt::extras::packed_alpha_one({I, I, I, I});
    CHECK_EQ(static_cast<int>(m.r), static_cast<int>(I));
    CHECK_EQ(static_cast<int>(m.g), static_cast<int>(I));
    CHECK_EQ(static_cast<int>(m.b), static_cast<int>(I));
    CHECK_EQ(static_cast<int>(m.a), static_cast<int>(ONE));
}

NXTEST(explicit_alpha_sources_read_one) {
    const VkComponentMapping m = nxrt::extras::packed_alpha_one({A, ZERO, B, A});   // e.g. a game swizzle that routes alpha into red
    CHECK_EQ(static_cast<int>(m.r), static_cast<int>(ONE));
    CHECK_EQ(static_cast<int>(m.g), static_cast<int>(ZERO));
    CHECK_EQ(static_cast<int>(m.b), static_cast<int>(B));
    CHECK_EQ(static_cast<int>(m.a), static_cast<int>(ONE));
    const VkComponentMapping n = nxrt::extras::packed_alpha_one({R, G, B, R});
    CHECK_EQ(static_cast<int>(n.a), static_cast<int>(R));   // a swizzle that does not read alpha is kept
}

// Issue 0138: a scene buffer kept as RGBA16F that is blended into and sampled afterwards. The NVN format has no alpha, so a blend that reads the
// destination alpha must see 1 (not the alpha the image holds); every other factor is kept.
NXTEST(blend_dst_alpha_reads_one) {
    CHECK_EQ(static_cast<int>(nxrt::extras::packed_dst_alpha_one(VK_BLEND_FACTOR_DST_ALPHA, false)), static_cast<int>(VK_BLEND_FACTOR_ONE));
    CHECK_EQ(static_cast<int>(nxrt::extras::packed_dst_alpha_one(VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA, false)), static_cast<int>(VK_BLEND_FACTOR_ZERO));
    CHECK_EQ(static_cast<int>(nxrt::extras::packed_dst_alpha_one(VK_BLEND_FACTOR_SRC_ALPHA, false)), static_cast<int>(VK_BLEND_FACTOR_SRC_ALPHA));
    CHECK_EQ(static_cast<int>(nxrt::extras::packed_dst_alpha_one(VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, false)), static_cast<int>(VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA));
    CHECK_EQ(static_cast<int>(nxrt::extras::packed_dst_alpha_one(VK_BLEND_FACTOR_DST_COLOR, false)), static_cast<int>(VK_BLEND_FACTOR_DST_COLOR));
    // min(As, 1 - Ad) with Ad = 1 is 0 for colour; for alpha the factor is 1 by definition
    CHECK_EQ(static_cast<int>(nxrt::extras::packed_dst_alpha_one(VK_BLEND_FACTOR_SRC_ALPHA_SATURATE, false)), static_cast<int>(VK_BLEND_FACTOR_ZERO));
    CHECK_EQ(static_cast<int>(nxrt::extras::packed_dst_alpha_one(VK_BLEND_FACTOR_SRC_ALPHA_SATURATE, true)), static_cast<int>(VK_BLEND_FACTOR_ONE));
    // the sampled view of that buffer reads alpha 1 whatever the blend stored
    const VkComponentMapping m = nxrt::extras::packed_alpha_one({I, I, I, I});
    CHECK_EQ(static_cast<int>(m.a), static_cast<int>(ONE));
}
