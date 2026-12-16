// SPDX-License-Identifier: GPL-3.0-or-later
// Rec (src/gfx/nvn/nvn_rec.h; issue 0078, mt-replay A1): inline forwards at once; loopback encodes and plays at sync. One check per record
// type: the source memory is poisoned after the call, and the hash of what was played must equal the hash taken at the API (nvn_rec_hash's
// loopback front/played targets), i.e. every pointer argument was copied, not referenced. No device: the volk pointers are counting stubs.
// Thread mode (issue 0081): the same records through the back-end thread's queue; chunk recycling over many rounds; drop and the
// unsynced-call count. Issue 0083: end_async (the submission ends on the back end) and the buffer switch in the stream.
#include <stdexcept>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <vector>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>

#include "nvn_rec.h"
#include "nvn_rec_hash.h"
#include "nxrt/config.h"
#include "test_framework.h"

NXTEST_GROUP(gfx_nvn_rec)

using namespace nxrt::nvn;

namespace {
std::atomic<uint64_t> g_calls{0};   // the stubs run on the back end's thread in thread mode
std::atomic<bool> g_throw_next{false};   // the next stub call throws (a record that throws while it plays)
template <class F> struct StubOf;
template <class... A> struct StubOf<void (VKAPI_PTR*)(A...)> {
    static void VKAPI_CALL f(A...) {
        if (g_throw_next.exchange(false)) throw std::runtime_error("stub threw");
        ++g_calls;
    }
};
#define STUB(N) N = &StubOf<PFN_##N>::f
void install_stubs() {
    STUB(vkCmdDraw); STUB(vkCmdDrawIndexed); STUB(vkCmdDrawIndirect); STUB(vkCmdDrawIndexedIndirect); STUB(vkCmdDrawIndirectCount);
    STUB(vkCmdDrawIndexedIndirectCount); STUB(vkCmdDrawIndirectByteCountEXT); STUB(vkCmdDispatch); STUB(vkCmdDispatchIndirect);
    STUB(vkCmdBindPipeline); STUB(vkCmdBindIndexBuffer); STUB(vkCmdSetCullMode); STUB(vkCmdSetFrontFace); STUB(vkCmdSetRasterizerDiscardEnable);
    STUB(vkCmdSetLineWidth); STUB(vkCmdSetPrimitiveTopology); STUB(vkCmdSetPrimitiveRestartEnable); STUB(vkCmdSetDepthTestEnable);
    STUB(vkCmdSetDepthWriteEnable); STUB(vkCmdSetDepthCompareOp); STUB(vkCmdSetDepthBoundsTestEnable); STUB(vkCmdSetDepthBounds);
    STUB(vkCmdSetStencilTestEnable); STUB(vkCmdSetStencilOp); STUB(vkCmdSetStencilReference); STUB(vkCmdSetStencilCompareMask);
    STUB(vkCmdSetStencilWriteMask); STUB(vkCmdSetDepthBiasEnable); STUB(vkCmdSetDepthBias); STUB(vkCmdEndRendering); STUB(vkCmdResetQueryPool);
    STUB(vkCmdBeginQuery); STUB(vkCmdEndQuery); STUB(vkCmdBeginQueryIndexedEXT); STUB(vkCmdEndQueryIndexedEXT); STUB(vkCmdEndDebugUtilsLabelEXT);
    STUB(vkCmdSetCheckpointNV); STUB(vkCmdFillBuffer); STUB(vkCmdSetBlendConstants); STUB(vkCmdSetDepthBias2EXT); STUB(vkCmdSetViewportWithCount);
    STUB(vkCmdSetScissorWithCount); STUB(vkCmdBindVertexBuffers); STUB(vkCmdBindVertexBuffers2); STUB(vkCmdBindTransformFeedbackBuffersEXT);
    STUB(vkCmdBeginTransformFeedbackEXT); STUB(vkCmdEndTransformFeedbackEXT); STUB(vkCmdBindDescriptorSets); STUB(vkCmdPushDescriptorSetKHR);
    STUB(vkCmdPushDescriptorSetWithTemplateKHR); STUB(vkCmdPushConstants); STUB(vkCmdBeginRendering); STUB(vkCmdPipelineBarrier2);
    STUB(vkCmdClearAttachments); STUB(vkCmdClearColorImage); STUB(vkCmdClearDepthStencilImage); STUB(vkCmdBeginDebugUtilsLabelEXT);
    STUB(vkCmdUpdateBuffer); STUB(vkCmdCopyBuffer);
    STUB(vkCmdCopyQueryPoolResults); STUB(vkCmdWriteTimestamp); STUB(vkCmdSetViewport); STUB(vkCmdSetScissor); STUB(vkCmdCopyBufferToImage);
    STUB(vkCmdCopyImageToBuffer); STUB(vkCmdCopyImage); STUB(vkCmdBlitImage); STUB(vkCmdPipelineBarrier);
}

const VkCommandBuffer kCb = reinterpret_cast<VkCommandBuffer>(static_cast<uintptr_t>(0xC0FFEE00));
template <class T> T h(uint64_t v) { return reinterpret_cast<T>(static_cast<uintptr_t>(v)); }
// Volatile stores: a plain memset of a local that dies right after would be removed as a dead store.
template <class T> void poison(T& x) {
    volatile unsigned char* p = reinterpret_cast<volatile unsigned char*>(&x);
    for (size_t i = 0; i < sizeof x; ++i) p[i] = 0xA5;
}

// Stubs, then the rec_hash shims over them (the shims forward to the stubs), once per process.
void setup() {
    static bool done = false;
    if (done) return;
    done = true;
    install_stubs();
    nxrt::config_set("debug", "enabled", "1");
    nxrt::config_set("nvn", "rec_hash", "1000000");
    rechash::install();
}

// One record through loopback: `call` records it, poisons its sources and syncs; the played hash must equal the front hash, 1 call each.
RecMode g_mode = RecMode::Loopback;   // the mode check_one records in
template <class Fn> void check_one(const char* what, Fn call) {
    setup();
    REQUIRE(rechash::on());
    rechash::sub_begin(kCb, 1);
    Rec r;
    r.reset(kCb, g_mode);
    const uint64_t before = g_calls;
    call(r);   // records, poisons its sources and syncs while they are still alive (a shallow copy would then play the poison)
    r.sync();
    CHECK_MSG(g_calls.load() == before + 1, what);
    const rechash::LoopCheck c = rechash::loop_check();
    CHECK_MSG(c.front_calls == 1 && c.played_calls == 1, what);
    CHECK_MSG(c.front == c.played, what);
}
}  // namespace

NXTEST(inline_forwards_at_once) {
    install_stubs();
    Rec r;
    r.reset(kCb, RecMode::Inline);
    const uint64_t before = g_calls;
    r.draw(3, 1, 0, 0);
    CHECK_EQ(g_calls.load(), before + 1);
    r.sync();
    CHECK_EQ(g_calls.load(), before + 1);
    CHECK_EQ(r.records_played(), 0u);
}

NXTEST(loopback_plays_at_sync_in_order) {
    install_stubs();
    Rec r;
    r.reset(kCb, RecMode::Loopback);
    const uint64_t before = g_calls;
    r.bind_pipeline(VK_PIPELINE_BIND_POINT_GRAPHICS, h<VkPipeline>(0x10));
    r.draw(3, 1, 0, 0);
    CHECK_EQ(g_calls.load(), before);
    r.sync();
    CHECK_EQ(g_calls.load(), before + 2);
    CHECK_EQ(r.records_played(), 2u);
    r.draw(3, 1, 0, 0);
    r.reset(kCb, RecMode::Loopback);   // the abort path drops what is pending
    r.sync();
    CHECK_EQ(g_calls.load(), before + 2);
}

void value_records() {
    check_one("draw", [](Rec& r) { r.draw(3, 2, 1, 7); });
    check_one("draw_indexed", [](Rec& r) { r.draw_indexed(6, 1, 2, -4, 9); });
    check_one("draw_indirect_count", [](Rec& r) { r.draw_indexed_indirect_count(h<VkBuffer>(1), 16, h<VkBuffer>(2), 32, 8, 20); });
    check_one("byte_count", [](Rec& r) { r.draw_indirect_byte_count(1, 0, h<VkBuffer>(3), 48, 0, 12); });
    check_one("bind_pipeline", [](Rec& r) { r.bind_pipeline(VK_PIPELINE_BIND_POINT_COMPUTE, h<VkPipeline>(0x77)); });
    check_one("index", [](Rec& r) { r.bind_index_buffer(h<VkBuffer>(4), 256, VK_INDEX_TYPE_UINT16); });
    check_one("stencil_op", [](Rec& r) { r.set_stencil_op(VK_STENCIL_FACE_FRONT_BIT, VK_STENCIL_OP_KEEP, VK_STENCIL_OP_INVERT, VK_STENCIL_OP_ZERO, VK_COMPARE_OP_EQUAL); });
    check_one("depth_bias", [](Rec& r) { r.set_depth_bias(1.5f, 0.25f, -2.0f); });
    check_one("depth_bounds", [](Rec& r) { r.set_depth_bounds(0.1f, 0.9f); });
    check_one("end_rendering", [](Rec& r) { r.end_rendering(); });
    check_one("query", [](Rec& r) { r.begin_query_indexed(h<VkQueryPool>(5), 3, 0, 0); });
    check_one("checkpoint", [](Rec& r) { static const char m[] = "pass"; r.set_checkpoint(m); });
    check_one("copy_query", [](Rec& r) { r.copy_query_pool_results(h<VkQueryPool>(6), 4, 3, h<VkBuffer>(7), 64, 8, VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT); });
    check_one("timestamp", [](Rec& r) { r.write_timestamp(VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, h<VkQueryPool>(8), 9); });
}

void pointer_records() {
    check_one("blend", [](Rec& r) { float c[4] = {0.1f, 0.2f, 0.3f, 0.4f}; r.set_blend_constants(c); poison(c); r.sync(); });
    check_one("bias2", [](Rec& r) {
        VkDepthBiasRepresentationInfoEXT rep = {VK_STRUCTURE_TYPE_DEPTH_BIAS_REPRESENTATION_INFO_EXT};
        rep.depthBiasRepresentation = VK_DEPTH_BIAS_REPRESENTATION_LEAST_REPRESENTABLE_VALUE_FORCE_UNORM_EXT;
        VkDepthBiasInfoEXT i = {VK_STRUCTURE_TYPE_DEPTH_BIAS_INFO_EXT};
        i.pNext = &rep;
        i.depthBiasConstantFactor = 2.0f;
        i.depthBiasSlopeFactor = 1.0f;
        r.set_depth_bias2(&i);
        poison(i);
        poison(rep); r.sync();
    });
    check_one("viewports", [](Rec& r) {
        VkViewport v[2] = {{0, 0, 1280, 720, 0, 1}, {10, 20, 30, 40, 0.5f, 1}};
        r.set_viewport_with_count(2, v);
        poison(v); r.sync();
    });
    check_one("scissors", [](Rec& r) { VkRect2D s[1] = {{{1, 2}, {3, 4}}}; r.set_scissor_with_count(1, s); poison(s); r.sync(); });
    check_one("vb2", [](Rec& r) {
        VkBuffer b[2] = {h<VkBuffer>(10), h<VkBuffer>(11)};
        VkDeviceSize o[2] = {0, 64}, sz[2] = {128, 256}, st[2] = {16, 32};
        r.bind_vertex_buffers2(1, 2, b, o, sz, st);
        poison(b); poison(o); poison(sz); poison(st); r.sync();
    });
    check_one("vb", [](Rec& r) { VkBuffer b = h<VkBuffer>(12); VkDeviceSize o = 8; r.bind_vertex_buffers(3, 1, &b, &o); poison(b); poison(o); r.sync(); });
    check_one("xfb_bind", [](Rec& r) {
        VkBuffer b = h<VkBuffer>(13); VkDeviceSize o = 0, s = 4096;
        r.bind_transform_feedback_buffers(0, 1, &b, &o, &s); poison(b); poison(o); poison(s); r.sync();
    });
    check_one("xfb_begin_null", [](Rec& r) { r.begin_transform_feedback(0, 0, nullptr, nullptr); });
    check_one("xfb_end", [](Rec& r) { VkBuffer b = h<VkBuffer>(14); VkDeviceSize o = 32; r.end_transform_feedback(0, 1, &b, &o); poison(b); poison(o); r.sync(); });
    check_one("sets", [](Rec& r) {
        VkDescriptorSet s[3] = {h<VkDescriptorSet>(20), h<VkDescriptorSet>(21), h<VkDescriptorSet>(20)};
        uint32_t d[2] = {256, 512};
        r.bind_descriptor_sets(VK_PIPELINE_BIND_POINT_GRAPHICS, h<VkPipelineLayout>(30), 1, 3, s, 2, d);
        poison(s); poison(d); r.sync();
    });
    check_one("push_set", [](Rec& r) {
        VkDescriptorBufferInfo bi[2] = {{h<VkBuffer>(40), 0, 64}, {h<VkBuffer>(41), 128, 64}};
        VkDescriptorImageInfo ii = {h<VkSampler>(42), h<VkImageView>(43), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet w[2] = {{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}};
        w[0].dstBinding = 0; w[0].descriptorCount = 2; w[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER; w[0].pBufferInfo = bi;
        w[1].dstBinding = 1; w[1].descriptorCount = 1; w[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w[1].pImageInfo = &ii;
        r.push_descriptor_set(VK_PIPELINE_BIND_POINT_GRAPHICS, h<VkPipelineLayout>(31), 0, 2, w);
        poison(bi); poison(ii); poison(w); r.sync();
    });
    check_one("template", [](Rec& r) {
        VkDescriptorBufferInfo bi[3] = {{h<VkBuffer>(50), 0, 16}, {h<VkBuffer>(51), 16, 32}, {h<VkBuffer>(50), 64, 16}};
        r.push_descriptor_set_with_template(h<VkDescriptorUpdateTemplate>(52), h<VkPipelineLayout>(53), 0, bi, 3);
        poison(bi); r.sync();
    });
    check_one("push_constants", [](Rec& r) { uint8_t d[20]; for (int i = 0; i < 20; ++i) d[i] = static_cast<uint8_t>(i * 7); r.push_constants(h<VkPipelineLayout>(54), VK_SHADER_STAGE_VERTEX_BIT, 0, 20, d); poison(d); r.sync(); });
    check_one("begin_rendering", [](Rec& r) {
        VkRenderingAttachmentInfo c[2] = {{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO}, {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO}};
        c[0].imageView = h<VkImageView>(60); c[0].imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL; c[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        c[0].clearValue.color.float32[0] = 0.5f;
        c[1].imageView = h<VkImageView>(61); c[1].imageLayout = VK_IMAGE_LAYOUT_GENERAL; c[1].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        VkRenderingAttachmentInfo d = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        d.imageView = h<VkImageView>(62); d.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL; d.clearValue.depthStencil = {1.0f, 0};
        VkRenderingInfo ri = {VK_STRUCTURE_TYPE_RENDERING_INFO};
        ri.renderArea = {{0, 0}, {1280, 720}}; ri.layerCount = 1; ri.colorAttachmentCount = 2; ri.pColorAttachments = c; ri.pDepthAttachment = &d;
        ri.pStencilAttachment = &d;
        r.begin_rendering(&ri);
        poison(c); poison(d); poison(ri); r.sync();
    });
    check_one("barrier2", [](Rec& r) {
        VkMemoryBarrier2 m = {VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
        m.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT; m.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT;
        VkImageMemoryBarrier2 i = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
        i.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED; i.newLayout = VK_IMAGE_LAYOUT_GENERAL; i.image = h<VkImage>(70); i.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        VkDependencyInfo di = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        di.memoryBarrierCount = 1; di.pMemoryBarriers = &m; di.imageMemoryBarrierCount = 1; di.pImageMemoryBarriers = &i;
        r.pipeline_barrier2(&di);
        poison(m); poison(i); poison(di); r.sync();
    });
    check_one("clear_attachments", [](Rec& r) {
        VkClearAttachment a = {VK_IMAGE_ASPECT_COLOR_BIT, 1, {}};
        a.clearValue.color.float32[2] = 0.75f;
        VkClearRect rc[2] = {{{{0, 0}, {16, 16}}, 0, 1}, {{{32, 0}, {8, 8}}, 0, 1}};
        r.clear_attachments(1, &a, 2, rc);
        poison(a); poison(rc); r.sync();
    });
    check_one("clear_color", [](Rec& r) {
        VkClearColorValue v = {}; v.uint32[1] = 0x1234;
        VkImageSubresourceRange rg = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 2, 0, 1};
        r.clear_color_image(h<VkImage>(71), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &v, 1, &rg);
        poison(v); poison(rg); r.sync();
    });
    check_one("clear_depth", [](Rec& r) {
        VkClearDepthStencilValue v = {0.25f, 3};
        VkImageSubresourceRange rg = {VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT, 0, 1, 0, 1};
        r.clear_depth_stencil_image(h<VkImage>(72), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &v, 1, &rg);
        poison(v); poison(rg); r.sync();
    });
    check_one("label", [](Rec& r) {
        char name[16] = "gbuffer pass";
        VkDebugUtilsLabelEXT l = {VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT};
        l.pLabelName = name; l.color[1] = 1.0f;
        r.begin_debug_label(&l);
        poison(name); poison(l); r.sync();
    });
    check_one("update_buffer", [](Rec& r) { uint64_t d[3] = {1, 2, 3}; r.update_buffer(h<VkBuffer>(80), 8, sizeof d, d); poison(d); r.sync(); });
    check_one("copy_buffer", [](Rec& r) { VkBufferCopy c[2] = {{0, 16, 8}, {32, 64, 4}}; r.copy_buffer(h<VkBuffer>(81), h<VkBuffer>(82), 2, c); poison(c); r.sync(); });
    // issue 0083 (A3)
    check_one("viewport1", [](Rec& r) { VkViewport v[2] = {{0, 0, 64, 32, 0.5f, 0.5f}, {8, 8, 16, 16, 0, 1}}; r.set_viewport(0, 2, v); poison(v); r.sync(); });
    check_one("scissor1", [](Rec& r) { VkRect2D s[1] = {{{4, 4}, {60, 28}}}; r.set_scissor(0, 1, s); poison(s); r.sync(); });
    check_one("buffer_to_image", [](Rec& r) {
        VkBufferImageCopy c[2] = {};
        c[0].bufferOffset = 256; c[0].imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; c[0].imageExtent = {64, 32, 1};
        c[1].bufferOffset = 8448; c[1].imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 1, 0, 1}; c[1].imageExtent = {32, 16, 1};
        r.copy_buffer_to_image(h<VkBuffer>(83), h<VkImage>(84), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 2, c);
        poison(c); r.sync();
    });
    check_one("image_to_buffer", [](Rec& r) {
        VkBufferImageCopy c = {};
        c.bufferOffset = 64; c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; c.imageExtent = {1, 1, 1};
        r.copy_image_to_buffer(h<VkImage>(85), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, h<VkBuffer>(86), 1, &c);
        poison(c); r.sync();
    });
    check_one("copy_image", [](Rec& r) {
        VkImageCopy c = {};
        c.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; c.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; c.extent = {1920, 1080, 1};
        r.copy_image(h<VkImage>(87), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, h<VkImage>(88), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
        poison(c); r.sync();
    });
    check_one("blit_image", [](Rec& r) {
        VkImageBlit b = {};
        b.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; b.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        b.srcOffsets[1] = {1920, 1080, 1}; b.dstOffsets[1] = {3840, 2160, 1};
        r.blit_image(h<VkImage>(89), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, h<VkImage>(90), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &b, VK_FILTER_LINEAR);
        poison(b); r.sync();
    });
    check_one("barrier1", [](Rec& r) {
        VkMemoryBarrier m = {VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        m.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; m.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        VkImageMemoryBarrier i = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        i.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED; i.newLayout = VK_IMAGE_LAYOUT_GENERAL; i.image = h<VkImage>(91); i.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        r.pipeline_barrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &m, 0, nullptr, 1, &i);
        poison(m); poison(i); r.sync();
    });
}

NXTEST(value_records_hash_equal_after_play) {
    g_mode = RecMode::Loopback;
    value_records();
}
NXTEST(pointer_records_copy_their_data) {
    g_mode = RecMode::Loopback;
    pointer_records();
}
NXTEST(thread_value_and_pointer_records_hash_equal_after_play) {
    g_mode = RecMode::Thread;
    value_records();
    pointer_records();
    g_mode = RecMode::Loopback;
}

NXTEST(many_records_span_chunks_and_a_large_one_gets_its_own) {
    setup();
    rechash::sub_begin(kCb, 2);
    Rec r;
    r.reset(kCb, RecMode::Loopback);
    const uint64_t before = g_calls;
    std::vector<uint8_t> big(65536);
    for (size_t i = 0; i < big.size(); ++i) big[i] = static_cast<uint8_t>(i * 13);
    for (uint32_t i = 0; i < 5000; ++i) r.draw(i, 1, 0, 0);
    r.update_buffer(h<VkBuffer>(90), 0, big.size(), big.data());   // > one 64 KiB chunk with its header
    std::fill(big.begin(), big.end(), uint8_t{0xA5});
    for (uint32_t i = 0; i < 5000; ++i) r.draw_indexed(i, 1, 0, 0, 0);
    r.sync();
    CHECK_EQ(g_calls.load(), before + 10001);
    const rechash::LoopCheck c = rechash::loop_check();
    CHECK_EQ(c.front_calls, 10001u);
    CHECK_EQ(c.played_calls, 10001u);
    CHECK(c.front == c.played);
    rechash::sub_end(0);
    CHECK_EQ(rechash::loop_check().mismatches, 0u);
}

NXTEST(a_direct_call_while_records_are_pending_is_counted) {
    setup();
    rechash::sub_begin(kCb, 3);
    Rec r;
    r.reset(kCb, RecMode::Loopback);
    const uint64_t u0 = rechash::loop_check().unsynced;
    r.draw(3, 1, 0, 0);
    vkCmdDraw(kCb, 4, 1, 0, 0);       // a site that forgot its sync
    CHECK_EQ(rechash::loop_check().unsynced, u0 + 1);
    r.sync();
    vkCmdDraw(kCb, 4, 1, 0, 0);       // after the sync: in order
    CHECK_EQ(rechash::loop_check().unsynced, u0 + 1);
}

// Thread mode: rounds of records over many chunks (the back end recycles them), syncs at uneven points, a 64 KiB record in its own chunk,
// pass ends that publish at once; the played stream equals the API stream and every record is played exactly once, in order.
NXTEST(thread_many_rounds_recycle_chunks_in_order) {
    setup();
    rechash::sub_begin(kCb, 4);
    Rec r;
    r.reset(kCb, RecMode::Thread);
    REQUIRE(r.threaded());
    const uint64_t before = g_calls;
    std::vector<uint8_t> big(65536, uint8_t{7});
    uint64_t n = 0;
    for (uint32_t round = 0; round < 40; ++round) {
        for (uint32_t i = 0; i < 3000 + round * 37; ++i, ++n) {
            r.draw(i, round, 0, 0);
            if (i % 211 == 0) { r.end_rendering(); ++n; }
            if (i % 997 == 0) r.sync();
        }
        if (round % 7 == 0) { r.update_buffer(h<VkBuffer>(91), 0, big.size(), big.data()); ++n; }
    }
    r.sync();
    CHECK_EQ(g_calls.load(), before + n);
    const rechash::LoopCheck c = rechash::loop_check();
    CHECK_EQ(c.front_calls, static_cast<uint32_t>(n));
    CHECK_EQ(c.played_calls, static_cast<uint32_t>(n));
    CHECK(c.front == c.played);
    const RecStats st = rec_stats();
    CHECK(st.records >= n);
    CHECK(st.publishes > 0);
    r.end();
    rechash::sub_end(0);
    CHECK_EQ(rechash::loop_check().mismatches, 0u);
}

// drop() in thread mode skips what the back end has not played (those records may name objects the unwind destroyed) and returns only
// when the back end is done with the buffer. Fewer than [nvn] rec_publish (32) records are never published before the drop: none plays.
NXTEST(thread_drop_skips_unplayed_records) {
    setup();
    rechash::sub_begin(kCb, 5);
    Rec r;
    r.reset(kCb, RecMode::Thread);
    const uint64_t before = g_calls;
    for (uint32_t i = 0; i < 20; ++i) r.draw(i, 1, 0, 0);
    r.drop();
    CHECK_EQ(g_calls.load(), before);
    for (uint32_t i = 0; i < 500; ++i) r.draw(i, 1, 0, 0);   // published every 32: some may have played, never more than were queued
    r.drop();
    const uint64_t mid = g_calls;
    CHECK(mid <= before + 500);
    r.reset(kCb, RecMode::Thread);   // the abort path's re-begin
    r.draw(1, 1, 0, 0);
    r.sync();
    CHECK_EQ(g_calls.load(), mid + 1);
    r.end();
}

// A record that throws on nvn-vk does not end the process: the back end skips the rest, the front's next sync throws once (the
// submission's catch drops it), and the records after that play.
NXTEST(thread_record_that_throws_is_reported_on_the_front) {
    setup();
    rechash::sub_begin(kCb, 7);
    Rec r;
    r.reset(kCb, RecMode::Thread);
    const uint64_t before = g_calls;
    g_throw_next = true;
    for (uint32_t i = 0; i < 100; ++i) r.draw(i, 1, 0, 0);
    bool threw = false;
    try {
        r.sync();
    } catch (const std::runtime_error&) {
        threw = true;
    }
    CHECK(threw);
    CHECK_EQ(g_calls.load(), before);   // the first record threw, the other 99 were skipped
    r.drop();                           // the abort path: does not throw again
    r.reset(kCb, RecMode::Thread);
    r.draw(1, 1, 0, 0);
    r.sync();
    CHECK_EQ(g_calls.load(), before + 1);
    r.end();
    rechash::sub_end(0);
}

NXTEST(thread_direct_call_while_records_are_pending_is_counted) {
    setup();
    rechash::sub_begin(kCb, 6);
    Rec r;
    r.reset(kCb, RecMode::Thread);
    const uint64_t u0 = rechash::loop_check().unsynced;
    r.draw(3, 1, 0, 0);               // queued, not published (fewer than [nvn] rec_publish records)
    vkCmdDraw(kCb, 4, 1, 0, 0);       // a site that forgot its sync
    CHECK_EQ(rechash::loop_check().unsynced, u0 + 1);
    r.sync();
    vkCmdDraw(kCb, 4, 1, 0, 0);       // after the sync: in order
    CHECK_EQ(rechash::loop_check().unsynced, u0 + 1);
    r.end();
}

// Issue 0083 (A3): end_async queues the submission's end as a control record and returns at once; the next Rec's records follow in the
// same stream (the buffer switch is a record too). The end runs after every record before it and before any of the next submission's,
// with the first submission's buffer; it runs (and sees the fault) after a record that threw; a drop of the next submission keeps it.
namespace {
std::atomic<uint64_t> g_end_runs{0}, g_end_calls_at{0}, g_end_tag{0};
std::atomic<uintptr_t> g_end_cb{0};
std::atomic<bool> g_end_fault{false};
void end_player(VkCommandBuffer cb, const void* p) {
    g_end_cb = reinterpret_cast<uintptr_t>(cb);
    g_end_fault = rec_take_fault();
    g_end_calls_at = g_calls.load();
    g_end_tag = *static_cast<const uint64_t*>(p);
    ++g_end_runs;
}
const VkCommandBuffer kCb2 = reinterpret_cast<VkCommandBuffer>(static_cast<uintptr_t>(0xC0FFEE80));
}  // namespace

NXTEST(thread_end_async_runs_in_stream_order) {
    setup();
    rechash::sub_begin(kCb, 8);
    const uint64_t before = g_calls, runs0 = g_end_runs;
    {
        Rec r;
        r.reset(kCb, RecMode::Thread);
        for (uint32_t i = 0; i < 100; ++i) r.draw(i, 1, 0, 0);
        uint64_t tag = 42;
        r.end_async(end_player, &tag, sizeof tag);
        poison(tag);
        CHECK(!r.threaded());
    }   // ~Rec does not wait for the back end
    Rec r2;
    r2.reset(kCb2, RecMode::Thread);
    for (uint32_t i = 0; i < 50; ++i) r2.draw(i, 1, 0, 0);
    rec_drain_submits();
    CHECK_EQ(g_end_runs.load(), runs0 + 1);
    CHECK_EQ(g_end_tag.load(), 42u);   // the payload was copied
    CHECK(g_end_cb.load() == reinterpret_cast<uintptr_t>(kCb));
    CHECK_EQ(g_end_calls_at.load(), before + 100);   // after the 100 records before it, before any of the next submission
    CHECK(!g_end_fault.load());
    r2.sync();
    CHECK_EQ(g_calls.load(), before + 150);
    r2.end();
}

NXTEST(thread_end_async_after_a_record_that_threw) {
    setup();
    rechash::sub_begin(kCb, 9);
    const uint64_t before = g_calls, runs0 = g_end_runs;
    {
        Rec r;
        r.reset(kCb, RecMode::Thread);
        g_throw_next = true;
        for (uint32_t i = 0; i < 40; ++i) r.draw(i, 1, 0, 0);
        uint64_t tag = 7;
        r.end_async(end_player, &tag, sizeof tag);
    }
    Rec r2;
    r2.reset(kCb2, RecMode::Thread);
    for (uint32_t i = 0; i < 10; ++i) r2.draw(i, 1, 0, 0);
    bool threw = false;
    try {
        r2.sync();   // the fault belonged to the first submission: its end took it
    } catch (const std::runtime_error&) {
        threw = true;
    }
    CHECK(!threw);
    CHECK_EQ(g_end_runs.load(), runs0 + 1);
    CHECK(g_end_fault.load());
    CHECK_EQ(g_calls.load(), before + 10);   // the first threw, its other 39 were skipped; the next submission's 10 played
    r2.end();
}

NXTEST(thread_drop_after_end_async_keeps_the_earlier_submission) {
    setup();
    rechash::sub_begin(kCb, 10);
    const uint64_t before = g_calls, runs0 = g_end_runs;
    {
        Rec r;
        r.reset(kCb, RecMode::Thread);
        for (uint32_t i = 0; i < 100; ++i) r.draw(i, 1, 0, 0);
        uint64_t tag = 9;
        r.end_async(end_player, &tag, sizeof tag);
    }
    Rec r2;
    r2.reset(kCb2, RecMode::Thread);
    for (uint32_t i = 0; i < 10; ++i) r2.draw(i, 1, 0, 0);   // not published (fewer than [nvn] rec_publish)
    r2.drop();
    CHECK_EQ(g_end_runs.load(), runs0 + 1);
    CHECK_EQ(g_calls.load(), before + 100);   // all of the earlier submission, none of the dropped one
    r2.reset(kCb2, RecMode::Thread);
    r2.draw(1, 1, 0, 0);
    r2.sync();
    CHECK_EQ(g_calls.load(), before + 101);
    r2.end();
}

// Issue 0083: many short submissions that end on the back end, with pauses that let nvn-vk go to sleep between them. nvn-vk once slept on
// the 0 -> 1 edge of "a submission is open": a whole submission (open, records, end_async's close) between its check and its wait left it
// asleep with that submission's end unplayed, and every drain hung (the first boot froze, run 20261216-083201). A stall fails the test
// after 30 s instead of hanging the suite.
NXTEST(thread_end_async_many_short_submissions_never_stall) {
    setup();
    rechash::sub_begin(kCb, 11);
    const uint64_t runs0 = g_end_runs, before = g_calls;
    std::atomic<bool> done{false};
    std::thread dog([&done] {
        for (int i = 0; i < 300 && !done.load(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
        if (!done.load()) {
            std::fprintf(stderr, "thread_end_async_many_short_submissions_never_stall: stalled (nvn-vk asleep with records queued)\n");
            std::_Exit(3);
        }
    });
    constexpr uint32_t kSubs = 3000;
    for (uint32_t i = 0; i < kSubs; ++i) {
        Rec r;
        r.reset(i & 1 ? kCb2 : kCb, RecMode::Thread);
        r.draw(i, 1, 0, 0);
        uint64_t tag = i;
        r.end_async(end_player, &tag, sizeof tag);
        if (i % 3 == 0) std::this_thread::yield();
        if (i % 50 == 0) {
            rec_drain_submits();
            std::this_thread::sleep_for(std::chrono::microseconds(200 + (i % 7) * 100));   // nvn-vk goes to sleep
        }
    }
    rec_drain_submits();
    done = true;
    dog.join();
    CHECK_EQ(g_end_runs.load(), runs0 + kSubs);
    CHECK_EQ(g_calls.load(), before + kSubs);
    CHECK_EQ(g_end_tag.load(), kSubs - 1);
}
