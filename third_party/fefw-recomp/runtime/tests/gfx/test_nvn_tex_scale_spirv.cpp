// SPDX-License-Identifier: GPL-3.0-or-later
// spirv_tex_scale_floats (src/gfx/nvn/nvn_spirv_patch.{h,cpp}, issue 0046): the filter constants a fragment shader keeps in a uniform block
// for a texture's own size follow the scale of the texture the draw binds, read from the support buffer inside the shader. A hand-built
// module checks the rewrite's shape; the four sun-shadow resolve shaders of XC1DE NS2 are rewritten and validated when the shader cache
// (work/shader_cache/spirv) is there. spirv-val runs when a Vulkan SDK is found (VULKAN_SDK).
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "nvn_shaders.h"
#include "nxrt/gfx_tuning.h"
#include "nvn_spirv_patch.h"
#include "project_root.h"
#include "test_framework.h"
NXTEST_GROUP(gfx_nvn_tex_scale_spirv)

using namespace nxrt::nvn::be;
namespace gpu = nxrt::nvn::be::gpu;
namespace fs = std::filesystem;
using gpu::SpvTexScaleRule;

namespace {

std::string spirv_val_path() {
    const char* sdk = std::getenv("VULKAN_SDK");
    if (!sdk || !*sdk) return {};
    const fs::path p = fs::path(sdk) / "Bin" / "spirv-val.exe";
    std::error_code ec;
    return fs::exists(p, ec) ? p.string() : std::string();
}

// 0 = valid, -2 = no spirv-val (not judged)
int validate(const std::vector<uint32_t>& w, const std::string& tag, std::string& log) {
    const std::string val = spirv_val_path();
    static bool said = false;
    if (!said) { said = true; std::printf("  (spirv-val: %s)\n", val.empty() ? "not found, modules are not validated" : val.c_str()); }
    if (val.empty()) return -2;
    const std::string spv = tag + ".spv", txt = tag + ".log";
    {
        std::ofstream f(spv, std::ios::binary);
        f.write(reinterpret_cast<const char*>(w.data()), static_cast<std::streamsize>(w.size() * 4));
    }
    const int rc = std::system(("\"\"" + val + "\" --target-env vulkan1.3 " + spv + " > " + txt + " 2>&1\"").c_str());
    std::ifstream f(txt);
    log.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    log = log.substr(0, 600);
    f.close();
    std::error_code ec;
    fs::remove(spv, ec);
    fs::remove(txt, ec);
    return rc;
}

struct Mod {
    std::vector<uint32_t> w;
    void op(uint32_t opcode, std::initializer_list<uint32_t> operands) {
        w.push_back(static_cast<uint32_t>((operands.size() + 1) << 16) | opcode);
        w.insert(w.end(), operands.begin(), operands.end());
    }
    void name(uint32_t id, const char* s) {
        const size_t n = std::strlen(s) / 4 + 1;
        std::vector<uint32_t> str(n, 0u);
        std::memcpy(str.data(), s, std::strlen(s));
        w.push_back(static_cast<uint32_t>((n + 2) << 16) | 5u);
        w.push_back(id);
        w.insert(w.end(), str.begin(), str.end());
    }
};

// A fragment shader with the resolve's shape: a block fp_c3 { vec4 c[64]; } (set 0, binding 22), the support buffer (set 0, binding 0:
// a float at 0 and float render_scale[73] at 0xc0, declared and unused), a shadow map fp_t_tcb_A (set 2, binding 131). It loads
// c[7].x (%33), c[7].y (%35), c[16].x (%37), c[34].z (%39) and c[16].z (%41: a depth bias, not listed).
// row_load: also loads the whole row c[16] through a two-index chain, which the rewrite cannot follow.
std::vector<uint32_t> resolve_like(bool row_load) {
    Mod m;
    m.w = {0x07230203u, 0x00010000u, 0u, 50u, 0u};
    m.op(17, {1});                                   // OpCapability Shader
    m.w.insert(m.w.end(), {(6u << 16) | 11u, 30u, 0x4c534c47u, 0x6474732eu, 0x3035342eu, 0u});   // %30 = OpExtInstImport "GLSL.std.450"
    m.op(14, {0, 1});                                // OpMemoryModel Logical GLSL450
    m.w.insert(m.w.end(), {(5u << 16) | 15u, 4u, 1u, 0x6e69616du, 0u});                          // OpEntryPoint Fragment %1 "main"
    m.op(16, {1, 7});                                // OriginUpperLeft
    m.name(13, "fp_c3");
    m.name(18, "support_buffer");
    m.name(23, "fp_t_tcb_A");
    m.op(71, {10, 6, 16});                           // ArrayStride 16
    m.op(72, {11, 0, 35, 0});                        // Offset 0
    m.op(71, {11, 2});                               // Block
    m.op(71, {13, 34, 0});
    m.op(71, {13, 33, 22});
    m.op(71, {15, 6, 16});
    m.op(72, {16, 0, 35, 0});
    m.op(72, {16, 1, 35, 0xc0});
    m.op(71, {16, 2});
    m.op(71, {18, 34, 0});
    m.op(71, {18, 33, 0});
    m.op(71, {23, 34, 2});
    m.op(71, {23, 33, 131});
    m.op(19, {2});                                   // void
    m.op(33, {3, 2});                                // fn
    m.op(22, {4, 32});                               // float
    m.op(21, {5, 32, 1});                            // int
    m.op(21, {6, 32, 0});                            // uint
    m.op(23, {7, 4, 4});                             // vec4
    m.op(43, {6, 9, 64});
    m.op(28, {10, 7, 9});                            // vec4[64]
    m.op(30, {11, 10});
    m.op(32, {12, 2, 11});
    m.op(59, {12, 13, 2});                           // fp_c3
    m.op(43, {6, 14, 73});
    m.op(28, {15, 4, 14});                           // float[73]
    m.op(30, {16, 4, 15});
    m.op(32, {17, 2, 16});
    m.op(59, {17, 18, 2});                           // support_buffer
    m.op(32, {19, 2, 4});                            // ptr Uniform float
    m.op(25, {20, 4, 1, 1, 0, 0, 1, 0});             // image2D, depth
    m.op(27, {21, 20});
    m.op(32, {22, 0, 21});
    m.op(59, {22, 23, 0});                           // fp_t_tcb_A
    m.op(43, {5, 24, 0});
    m.op(43, {5, 25, 7});
    m.op(43, {5, 26, 16});
    m.op(43, {5, 27, 34});
    m.op(43, {5, 28, 1});
    m.op(43, {5, 29, 2});
    m.op(32, {42, 2, 7});                            // ptr Uniform vec4
    m.op(54, {2, 1, 0, 3});
    m.op(248, {31});
    m.op(65, {19, 32, 13, 24, 25, 24});
    m.op(61, {4, 33, 32});
    m.op(65, {19, 34, 13, 24, 25, 28});
    m.op(61, {4, 35, 34});
    m.op(65, {19, 36, 13, 24, 26, 24});
    m.op(61, {4, 37, 36});
    m.op(65, {19, 38, 13, 24, 27, 29});
    m.op(61, {4, 39, 38});
    m.op(65, {19, 40, 13, 24, 26, 29});
    m.op(61, {4, 41, 40});
    if (row_load) {
        m.op(65, {42, 43, 13, 24, 26});
        m.op(61, {7, 44, 43});
    }
    m.op(253, {});
    m.op(56, {});
    return m.w;
}

const SpvTexScaleRule kRules[] = {
    {"fp_c3", "fp_t_tcb_A", 7 * 4, 1, SpvTexScaleRule::HalfTexel},
    {"fp_c3", "fp_t_tcb_A", 16 * 4, 4, SpvTexScaleRule::Div},
    {"fp_c3", "fp_t_tcb_A", 34 * 4 + 2, 1, SpvTexScaleRule::Mul},
};

// the opcode of the instruction whose result id is `id` inside the functions (0: none)
uint32_t producer(const std::vector<uint32_t>& w, uint32_t id) {
    bool in_fn = false;
    for (size_t i = 5; i < w.size();) {
        const uint32_t op = w[i] & 0xffff, len = w[i] >> 16;
        if (!len) return 0;
        if (op == 54) in_fn = true;
        if (in_fn && len >= 3 && op != 248 && op != 54 && w[i + 2] == id) return op;
        i += len;
    }
    return 0;
}

bool has_int_constant(const std::vector<uint32_t>& w, uint32_t value) {
    for (size_t i = 5; i < w.size();) {
        const uint32_t op = w[i] & 0xffff, len = w[i] >> 16;
        if (!len) return false;
        if (op == 43 && len == 4 && w[i + 1] == 5 && w[i + 3] == value) return true;
        i += len;
    }
    return false;
}

}  // namespace

NXTEST(each_listed_load_follows_its_rule_and_the_rest_stay) {
    const std::vector<uint32_t> in = resolve_like(false);
    std::string log;
    const int v0 = validate(in, "tex_scale_in", log);
    CHECK_MSG(v0 == 0 || v0 == -2, "the test's own module: " + log);
    std::vector<uint32_t> out;
    uint32_t sites = 0;
    REQUIRE(gpu::spirv_tex_scale_floats(in, kRules, 3, out, &sites));
    CHECK_EQ(sites, 4u);
    CHECK_EQ(producer(in, 33), 61u);    // before: plain loads
    CHECK_EQ(producer(out, 33), 131u);  // c[7].x: OpFSub (the half texel)
    CHECK_EQ(producer(out, 35), 131u);  // c[7].y
    CHECK_EQ(producer(out, 37), 136u);  // c[16].x: OpFDiv (a tap offset)
    CHECK_EQ(producer(out, 39), 133u);  // c[34].z: OpFMul (the map size)
    CHECK_EQ(producer(out, 41), 61u);   // c[16].z, the depth bias: still the load
    CHECK(has_int_constant(out, 4));    // render_scale[1 + 131 % 64]
    // the support buffer is read now (the program layout must bind it), and the module is still valid
    ShaderReflection refl;
    std::string err;
    REQUIRE(reflect_spirv(out.data(), out.size(), refl, &err));
    bool support_used = false;
    for (const DescriptorBinding& b : refl.bindings)
        if (b.set == 0 && b.binding == 0) support_used = b.used;
    CHECK(support_used);
    const int v = validate(out, "tex_scale_out", log);
    CHECK_MSG(v == 0 || v == -2, log);
}

NXTEST(refuses_what_it_cannot_follow) {
    std::vector<uint32_t> out;
    CHECK(!gpu::spirv_tex_scale_floats(resolve_like(true), kRules, 3, out));   // a whole-row load of a listed row
    CHECK(out.empty());
    const SpvTexScaleRule other_map[] = {{"fp_c3", "fp_t_tcb_C", 20 * 4, 4, SpvTexScaleRule::Div}};
    CHECK(!gpu::spirv_tex_scale_floats(resolve_like(false), other_map, 1, out));   // the module has no such sampler: nothing to do
    const SpvTexScaleRule unread[] = {{"fp_c3", "fp_t_tcb_A", 50 * 4, 1, SpvTexScaleRule::Mul}};
    CHECK(!gpu::spirv_tex_scale_floats(resolve_like(false), unread, 1, out));      // no load of a listed float
    // a whole-row load of a row no rule lists does not stop the rewrite
    const SpvTexScaleRule only_matrix[] = {{"fp_c3", "fp_t_tcb_A", 7 * 4, 1, SpvTexScaleRule::HalfTexel}};
    uint32_t sites = 0;
    CHECK(gpu::spirv_tex_scale_floats(resolve_like(true), only_matrix, 1, out, &sites));
    CHECK_EQ(sites, 2u);
}

// XC1DE NS2's four resolve shaders with the game module's rules (xc1de/src/features/gfx_ns2.cpp section 4). The site counts are the
// OpLoads of the listed floats, counted from spirv-dis text independently of the rewrite.
NXTEST(xc1de_resolve_shaders_rewrite_and_validate) {
    const std::string dir = nxtest::project_path("work/shader_cache/spirv");
    std::vector<SpvTexScaleRule> rules;
    auto map = [&](const char* s, uint32_t mat, uint32_t tap) {
        rules.push_back({"fp_c3", s, mat * 4, 1, SpvTexScaleRule::HalfTexel});
        rules.push_back({"fp_c3", s, tap * 4, 4, SpvTexScaleRule::Div});
    };
    struct Case { const char* hash; bool map10, sizes10, sizes_ace; uint32_t sites; };
    const Case cases[] = {
        {"a299a459f92d0361", true, true, true, 108},
        {"3bfd76e981a8a250", true, true, false, 68},
        {"477de85c14a28f96", false, false, false, 50},
        {"d1e33c5fce50011a", false, false, false, 50},
    };
    int seen = 0;
    for (const Case& c : cases) {
        std::ifstream f(fs::path(dir) / (std::string(c.hash) + ".spv"), std::ios::binary | std::ios::ate);
        if (!f) continue;
        const std::streamsize n = f.tellg();
        f.seekg(0);
        std::vector<uint32_t> in(static_cast<size_t>(n) / 4), out;
        f.read(reinterpret_cast<char*>(in.data()), n);
        rules.clear();
        map("fp_t_tcb_A", 7, 16);
        map("fp_t_tcb_C", 11, 20);
        map("fp_t_tcb_E", 15, 24);
        if (c.map10) map("fp_t_tcb_10", 40, 41);
        if (c.sizes10) rules.push_back({"fp_c3", "fp_t_tcb_10", 34 * 4, 1, SpvTexScaleRule::Mul});
        if (c.sizes_ace) {
            rules.push_back({"fp_c3", "fp_t_tcb_A", 34 * 4 + 2, 1, SpvTexScaleRule::Mul});
            rules.push_back({"fp_c3", "fp_t_tcb_C", 35 * 4, 1, SpvTexScaleRule::Mul});
            rules.push_back({"fp_c3", "fp_t_tcb_E", 35 * 4 + 2, 1, SpvTexScaleRule::Mul});
        }
        uint32_t sites = 0;
        REQUIRE(gpu::spirv_tex_scale_floats(in, rules.data(), rules.size(), out, &sites));
        CHECK_EQ(sites, c.sites);
        std::string log;
        const int v = validate(out, std::string("tex_scale_") + c.hash, log);
        CHECK_MSG(v == 0 || v == -2, std::string(c.hash) + ": " + log);
        ++seen;
    }
    if (!seen) std::printf("  (skipped: no resolve shader under %s)\n", dir.c_str());
}

// Review round 3: the rules must be in place before the first module or program layout is made. A layout made earlier lacks the
// support buffer that a module rewritten afterwards reads (XC1DE registered them after the shader prepare had run). A late
// registration is refused and leaves the rules as they were, so old layouts never meet new modules. Order-independent: whatever
// this process registered before, a read (as create_module / prog_layout do) closes the registration.
NXTEST(rules_registered_after_the_first_read_are_refused) {
    namespace g = nxrt::gfx;
    size_t n0 = 0;
    const g::TexScaleRule* r0 = g::tex_scale_rules(&n0);   // what every module and layout asks first
    static const g::TexScaleRule late[] = {{0x1234ull, "fp_t_tcb_A", 0, g::TexScaleRule::Div, 64, 4}};
    CHECK(!g::set_tex_scale_rules(late, 1));
    size_t n1 = 0;
    const g::TexScaleRule* r1 = g::tex_scale_rules(&n1);
    CHECK(r1 == r0);
    CHECK_EQ(n1, n0);
}
