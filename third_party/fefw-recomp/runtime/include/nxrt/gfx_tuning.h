// SPDX-License-Identifier: GPL-3.0-or-later
// Display tuning that the NVN back end reads on the render thread (S10): texture filtering overrides. Play mode writes them
// from the settings page; the sampler cache includes them in its key, so a change takes effect on the next draw without a restart.
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace nxrt::gfx {

// Process-wide snapshot of the physical GPU chosen by Device::create(), kept header-light (no Vulkan headers)
// so media/FFmpeg (nxrt) can read it without depending on nxrt_gfx (issues #63/#87).
struct RenderGpuInfo {
    int vulkan_index = -1;       // index in vkEnumeratePhysicalDevices (-1 before Device::create)
    uint32_t vendor_id = 0;      // PCI vendor ID (0x10DE NVIDIA, 0x1002 AMD, 0x8086 Intel)
    char name[256] = {};
};
void note_render_gpu_info(int index, uint32_t vendor_id, const char* name);
RenderGpuInfo render_gpu_info();
// Asynchronously prewarm the FFmpeg hardware video device (Vulkan Video / D3D11VA) once gfx::Device::create() has finished,
// avoiding both the #42 driver-init race at t=0.001s and the ~100 ms cold-start hitch on the first cutscene.
void prewarm_hwdec_async();

struct Tuning {
    std::atomic<int> anisotropy{0};        // 0 = what the game's samplers ask for; 2, 4, 8, 16 = at least this much on every filtering sampler
    std::atomic<float> lod_bias{0.0f};     // added to the LOD bias of every sampler (negative = sharper)
    std::atomic<float> upscale_lod_bias{0.0f};   // automatic negative mip bias from temporal upscaler (material samplers only, issue #79)
    std::atomic<float> render_scale{0.0f};  // the NVN back end's resolution scale from the game's play settings ([display] render_scale); 0 = not set
    std::atomic<bool> game_handles_render_quality{false};   // true when the game module implements [upscale] render_quality in-engine; NVN stays 1.0x
    // A game's live scale on some floats of one fragment shader's uniform block (Pokopia: the fog strength on its height-fog pass). When the
    // scale is not 1, that block is bound from a copy in the upload ring with the chosen floats multiplied; the game's memory is left alone.
    std::atomic<uint64_t> ufs_hash{0};     // the fragment shader's hash (its 16 hex digits as a number); 0 = off
    std::atomic<int> ufs_block{-1};        // the uniform block (NVN index, the N of fp_cN)
    std::atomic<uint32_t> ufs_mask{0};     // bit i: the float at byte offset 4 * i of the block
    std::atomic<float> ufs_scale{1.0f};
    // [gfx] shadow_scale, live: 0 = not read yet (the NVN back end reads the key the first time it needs it); 1, 2 or 4 after that. A game's
    // settings page may store 1, 2 or 4 at any time: shadow maps are remade at the new size the next time they are drawn into.
    std::atomic<int> shadow_scale{0};
};

Tuning& tuning();                          // process-wide

// Constants of a fragment shader that are tied to the size of a texture the same draw samples, kept right when the runtime renders that
// texture larger than the game made it ([gfx] shadow_scale: XC1DE's sun-shadow resolve filters its maps with the console's texel size, map
// size and half-texel shift as numbers in a uniform block, not with textureSize, so the support buffer's scale cannot reach them). When a
// listed sampler's texture has a scale s other than 1 in a draw of the listed shader, the block is bound from a copy in the upload ring with
// the rule applied; the game's memory is left alone. Unscaled textures cost nothing: the block is bound as it is.
// A rule covers `rows` pairs of floats (x, y), the first at float index `first` (byte offset 4 * first), the next 4 floats later (the .xy or
// .zw of consecutive vec4 rows).
struct TexScaleRule {
    enum Kind : uint8_t {
        Mul,         // x, y *= s: a map size in texels
        Div,         // x, y /= s: an offset in uv of a number of texels
        HalfTexel,   // x -= 0.5 / w * (1 - 1 / s), y the same with h: a uv translation that has half a texel of the game's size (w x h) in it
    };
    uint64_t fs_hash;      // the fragment shader's hash (its 16 hex digits as a number)
    const char* sampler;   // the sampler's name in the translated shader ("fp_t_tcb_A")
    uint8_t block;         // the uniform block: its NVN index, which is N - 3 for the translated shader's fp_cN (fp_c3 is block 0)
    Kind kind;
    uint16_t first;
    uint8_t rows;
};
// The process's rules: set once at start by the game module, before the first draw. `rules` must stay valid (static data). At most 16 rules
// a shader.
void set_tex_scale_rules(const TexScaleRule* rules, size_t count);
const TexScaleRule* tex_scale_rules(size_t* count);
uint32_t tex_scale_rule_blocks();          // bit N: some rule names block N (0 = no rules)
// One rule applied to a copy of the block (`floats` of `n` floats) for a texture of the game's size w x h rendered at scale s. Floats past
// the end are left out; s = 1 changes nothing.
void apply_tex_scale_rule(float* floats, size_t n, const TexScaleRule& rule, float s, uint32_t w, uint32_t h);

}  // namespace nxrt::gfx
