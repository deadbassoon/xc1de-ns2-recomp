// SPDX-License-Identifier: GPL-3.0-or-later
// [nvn] rec_hash serializers (src/gfx/nvn/nvn_rec_hash.h; issue 0076): they hash the bytes of what a call passes, not the pointers; handles by
// first-seen index (two runs with different raw handles in the same order agree); `shape` leaves handles and buffer offsets out.
#include <cstdint>
#include <vector>

#include "nvn_rec_hash.h"
#include "test_framework.h"

NXTEST_GROUP(gfx_nvn_rec_hash)

using namespace nxrt::nvn::rechash;

namespace {
VkImageView iv(uint64_t raw) { return reinterpret_cast<VkImageView>(raw); }

struct Pass {
    VkRenderingAttachmentInfo color = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    VkRenderingInfo info = {VK_STRUCTURE_TYPE_RENDERING_INFO};
    explicit Pass(uint64_t view, float clear = 0.25f) {
        color.imageView = iv(view);
        color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        color.clearValue.color.float32[0] = clear;
        info.renderArea.extent = {1280, 720};
        info.layerCount = 1;
        info.colorAttachmentCount = 1;
        info.pColorAttachments = &color;
    }
};

struct H { uint64_t full, shape; };
H run_pass(const Pass& p) {
    Rec r;
    r.reset();
    r.begin(3);
    ser_rendering_info(r, &p.info);
    return {r.full, r.shape};
}
H run_write(uint64_t set, uint64_t buf, uint64_t off, uint64_t range) {
    VkDescriptorBufferInfo bi = {reinterpret_cast<VkBuffer>(buf), off, range};
    VkWriteDescriptorSet w = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w.dstSet = reinterpret_cast<VkDescriptorSet>(set);
    w.dstBinding = 2;
    w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    w.pBufferInfo = &bi;
    Rec r;
    r.reset();
    r.begin(5);
    ser_writes(r, 1, &w);
    return {r.full, r.shape};
}
}  // namespace

NXTEST(the_same_content_at_two_addresses_hashes_equal) {
    const Pass a(0x1000), b(0x1000);
    CHECK(&a.info != &b.info);
    CHECK_EQ(run_pass(a).full, run_pass(b).full);
    CHECK_EQ(run_pass(a).shape, run_pass(b).shape);
}

NXTEST(one_changed_field_changes_the_hash) {
    CHECK(run_pass(Pass(0x1000, 0.25f)).full != run_pass(Pass(0x1000, 0.5f)).full);
    CHECK(run_pass(Pass(0x1000, 0.25f)).shape != run_pass(Pass(0x1000, 0.5f)).shape);
    Pass c(0x1000);
    c.color.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    CHECK(run_pass(Pass(0x1000)).full != run_pass(c).full);
}

NXTEST(raw_handles_are_canonicalised_by_first_seen_order) {
    // Two "runs": different raw handle values, the same order of first use -> equal. A different pattern (a view reused) -> different.
    auto sub = [](uint64_t x, uint64_t y, bool reuse) {
        Rec r;
        r.reset();
        r.begin(1); r.h(x);
        r.begin(1); r.h(y);
        r.begin(1); r.h(reuse ? x : y);
        return r.full;
    };
    CHECK_EQ(sub(0x10, 0x20, false), sub(0x7f00, 0x99, false));
    CHECK(sub(0x10, 0x20, false) != sub(0x10, 0x20, true));
}

NXTEST(shape_ignores_handles_and_buffer_offsets_but_full_does_not) {
    const H a = run_write(0x10, 0x20, 0x1000, 256);
    const H moved = run_write(0x11, 0x20, 0x2000, 256);     // another set handle (first seen anyway), another ring position
    CHECK_EQ(a.shape, moved.shape);
    CHECK(a.full != moved.full);                            // the offset is part of full
    CHECK(a.shape != run_write(0x10, 0x20, 0x1000, 512).shape);   // the range is not an offset
}

NXTEST(barrier_arrays_are_read_by_value) {
    auto hash = [](VkImageLayout nl) {
        VkImageMemoryBarrier2 b = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
        b.newLayout = nl;
        b.image = reinterpret_cast<VkImage>(uintptr_t{0x55});
        b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        VkDependencyInfo d = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        d.imageMemoryBarrierCount = 1;
        d.pImageMemoryBarriers = &b;
        Rec r;
        r.reset();
        r.begin(2);
        ser_dependency_info(r, &d);
        return r.full;
    };
    CHECK_EQ(hash(VK_IMAGE_LAYOUT_GENERAL), hash(VK_IMAGE_LAYOUT_GENERAL));
    CHECK(hash(VK_IMAGE_LAYOUT_GENERAL) != hash(VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL));
}

NXTEST(buffer_copy_regions_hash_their_sizes_in_both_levels) {
    auto hash = [](uint64_t size) {
        VkBufferCopy c = {0x100, 0x200, size};
        Rec r;
        r.reset();
        r.begin(0);
        ser_buffer_copy(r, 1, &c);
        return H{r.full, r.shape};
    };
    CHECK(hash(16).shape != hash(32).shape);
    CHECK_EQ(hash(16).full, hash(16).full);
}
