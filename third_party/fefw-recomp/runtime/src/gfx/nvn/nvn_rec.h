// SPDX-License-Identifier: GPL-3.0-or-later
// Rec: what the replay records through instead of vkCmdX(F->cb, ...) (issue 0078, step A1 of docs/plans/mt-replay.md).
//
// [nvn] replay_backend (debug key, read once per process):
//   inline   (default) every method forwards to vkCmdX(cb, ...) at once: the same calls in the same order as a direct call.
//   loopback every method appends a fixed-layout record to a chunked buffer (header = player function + size, then the arguments; the
//            data behind pointer arguments is copied behind them), and sync() plays the buffer into the command buffer on the same thread.
//            It exercises the encoder and decoder of step A2's queue with no threads.
//   thread   (issue 0081, step A2) the same records go into a single-producer / single-consumer queue of chunks that a back-end thread
//            (`nvn-vk`) plays into the command buffer: the front publishes at each pass end (end_rendering) and every [nvn] rec_publish
//            records; sync() publishes and waits until the back end has played everything, after which the front owns the buffer again.
//            One back end per process; one Rec at a time records through it (the replay's submission: render thread only).
//            Issue 0083 (A3): a submission may end without a sync (end_async): its last record ends and submits the buffer on nvn-vk,
//            and the next submission's records follow in the same stream (each Rec::reset queues the switch to its buffer).
// Every site that records into the command buffer directly goes through Frame::cmd(), which calls sync() first: in loopback the records
// made so far reach the buffer before the direct command. With [nvn] rec_hash on, loopback also hashes each record at this API (the
// "front" hash) and nvn_rec_hash compares it per submission with the hash of what the player issued, and counts direct calls made while
// records were pending (a site that missed its sync).
//
// Records hold raw Vulkan handles: destruction is deferred by submission serial, so a handle recorded here outlives the play.
// A record variant the encoder does not support (an unexpected pNext chain) falls back to sync() + the direct call.
#pragma once
#include <volk.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <string>
#include <tuple>
#include <type_traits>
#include <vector>

namespace nxrt::nvn {

enum class RecMode : uint8_t { Inline, Loopback, Thread };
// [nvn] replay_backend. Read once.
RecMode rec_mode();

// Thread mode, cumulative since start (render thread reads; the back end's fields are atomics). TSC cycles.
struct RecStats {
    uint64_t syncs = 0;          // sync() calls with records pending (front)
    uint64_t sync_waits = 0;     // ... of which found the back end still playing
    uint64_t sync_wait_cyc = 0;  // front time spent waiting in them
    uint64_t records = 0;        // records queued
    uint64_t publishes = 0;      // hand-overs to the back end
    uint64_t busy_cyc = 0;       // back end: time spent playing records
    uint64_t async_ends = 0;     // submissions ended on the back end (Rec::end_async, issue 0083)
};
RecStats rec_stats();
// Frame::cmd() synced records (loopback / thread) for a direct site: counted per call site. The `backend thread` rstats line lists the
// sites that synced most since the last line (and clears the counts). Render thread.
void rec_note_sync(const char* file, uint32_t line);
std::string rec_sync_sites(double frames, int top);
// Render thread: the back end plays everything queued (the Rec that records through it now syncs; with none, what earlier submissions left,
// issue 0083). For paths that destroy objects at once (after idling the GPU), so no queued record still names them.
void rec_sync_active();
// Any thread (a no-op on nvn-vk itself): the submissions handed to the back end with Rec::end_async have reached the queue. Called before
// anything else is put on the queue or the queue is idled (issue 0083), so queue order stays recording order.
void rec_drain_submits();
// nvn-vk only, from an end_async player: a record of this submission threw while it played (the rest was skipped). Clears the flag.
bool rec_take_fault();

namespace rec_detail {
template <class F> struct Sig;
template <class... A> struct Sig<void (*)(VkCommandBuffer, A...)> { using Tup = std::tuple<A...>; };
using PlayFn = void (*)(VkCommandBuffer cb, const void* payload);
struct Hdr { PlayFn play; uint32_t words; uint32_t pad; };   // words: the whole record (header included), 8-byte words
// The player of a record whose arguments are all values: the volk pointer is read at play time (rec_hash may have swapped it).
template <auto* PFn> struct Scalar {
    using Tup = typename Sig<std::remove_pointer_t<decltype(PFn)>>::Tup;
    static void play(VkCommandBuffer cb, const void* p) {
        std::apply([cb](auto... a) { (*PFn)(cb, a...); }, *static_cast<const Tup*>(p));
    }
};
// Loopback with rec_hash on: the same call into nvn_rec_hash's front target (no driver call). Only for functions it shims.
bool front_hashable(const void* fn);
VkCommandBuffer front_cb();
void note_template(const VkDescriptorBufferInfo* p, uint32_t n);   // rechash::note_template_buffers
}  // namespace rec_detail

class Rec {
public:
    Rec() = default;
    ~Rec();
    Rec(const Rec&) = delete;
    Rec& operator=(const Rec&) = delete;

    // A new command buffer and the mode (loopback / thread only for the replay's submissions). Loopback: pending records are dropped (the
    // abort path). Thread: the back end first finishes what it holds (drop() before resetting the buffer's pool), then this Rec owns it.
    void reset(VkCommandBuffer cb, RecMode mode = RecMode::Inline);
    // The abort path, before the command buffer's pool is reset: loopback drops the pending records; thread skips the ones the back end
    // has not played yet (they may name objects the unwind destroyed) and waits until it no longer uses the buffer. Never throws.
    void drop();
    // The end of the submission's recording (after its last sync): the back end may sleep until the next one.
    void end();
    // Thread mode, issue 0083 (A3): the end of the submission's recording without a sync. `play` (with a copy of `bytes` of `payload`) is
    // queued as the submission's last record and runs on nvn-vk after everything recorded before it, also after a record that threw
    // (rec_take_fault): it ends the command buffer and submits it. The front goes on at once; this Rec records nothing more (inline after).
    void end_async(rec_detail::PlayFn play, const void* payload, size_t bytes);
    // Switch to another command buffer of the same submission (split_flush): the caller has synced.
    void retarget(VkCommandBuffer cb);
    VkCommandBuffer handle() const { return cb_; }   // identity only (caches keyed by buffer); recording directly goes through Frame::cmd()
    bool loopback() const { return loop_; }          // records (loopback or thread)
    bool threaded() const { return thr_; }
    // Plays every pending record into the command buffer (thread: waits until the back end has). A no-op inline (nothing is ever pending).
    void sync() {
        if (pending_) play();
    }
    // Tests only ([nvn] test_throw_every, issue 0083): a record that throws std::bad_alloc where it plays (nvn-vk in thread mode).
    void test_throw_record() {
        alloc(8, +[](VkCommandBuffer, const void*) { throw std::bad_alloc(); });
    }
    uint64_t records_played() const { return played_; }
    uint32_t pending() const { return pending_; }

    // ---- values only ----
    void draw(uint32_t vc, uint32_t ic, uint32_t fv, uint32_t fi) { cmd<&vkCmdDraw>(vc, ic, fv, fi); }
    void draw_indexed(uint32_t n, uint32_t ic, uint32_t fi, int32_t vo, uint32_t fin) { cmd<&vkCmdDrawIndexed>(n, ic, fi, vo, fin); }
    void draw_indirect(VkBuffer b, VkDeviceSize o, uint32_t n, uint32_t s) { cmd<&vkCmdDrawIndirect>(b, o, n, s); }
    void draw_indexed_indirect(VkBuffer b, VkDeviceSize o, uint32_t n, uint32_t s) { cmd<&vkCmdDrawIndexedIndirect>(b, o, n, s); }
    void draw_indirect_count(VkBuffer b, VkDeviceSize o, VkBuffer c, VkDeviceSize co, uint32_t m, uint32_t s) { cmd<&vkCmdDrawIndirectCount>(b, o, c, co, m, s); }
    void draw_indexed_indirect_count(VkBuffer b, VkDeviceSize o, VkBuffer c, VkDeviceSize co, uint32_t m, uint32_t s) {
        cmd<&vkCmdDrawIndexedIndirectCount>(b, o, c, co, m, s);
    }
    void draw_indirect_byte_count(uint32_t ic, uint32_t fi, VkBuffer b, VkDeviceSize bo, uint32_t co, uint32_t vs) {
        cmd<&vkCmdDrawIndirectByteCountEXT>(ic, fi, b, bo, co, vs);
    }
    void dispatch(uint32_t x, uint32_t y, uint32_t z) { cmd<&vkCmdDispatch>(x, y, z); }
    void dispatch_indirect(VkBuffer b, VkDeviceSize o) { cmd<&vkCmdDispatchIndirect>(b, o); }
    void bind_pipeline(VkPipelineBindPoint bp, VkPipeline p) { cmd<&vkCmdBindPipeline>(bp, p); }
    void bind_index_buffer(VkBuffer b, VkDeviceSize o, VkIndexType t) { cmd<&vkCmdBindIndexBuffer>(b, o, t); }
    void set_cull_mode(VkCullModeFlags m) { cmd<&vkCmdSetCullMode>(m); }
    void set_front_face(VkFrontFace m) { cmd<&vkCmdSetFrontFace>(m); }
    void set_rasterizer_discard_enable(VkBool32 m) { cmd<&vkCmdSetRasterizerDiscardEnable>(m); }
    void set_line_width(float w) { cmd<&vkCmdSetLineWidth>(w); }
    void set_primitive_topology(VkPrimitiveTopology t) { cmd<&vkCmdSetPrimitiveTopology>(t); }
    void set_primitive_restart_enable(VkBool32 m) { cmd<&vkCmdSetPrimitiveRestartEnable>(m); }
    void set_depth_test_enable(VkBool32 m) { cmd<&vkCmdSetDepthTestEnable>(m); }
    void set_depth_write_enable(VkBool32 m) { cmd<&vkCmdSetDepthWriteEnable>(m); }
    void set_depth_compare_op(VkCompareOp m) { cmd<&vkCmdSetDepthCompareOp>(m); }
    void set_depth_bounds_test_enable(VkBool32 m) { cmd<&vkCmdSetDepthBoundsTestEnable>(m); }
    void set_depth_bounds(float a, float b) { cmd<&vkCmdSetDepthBounds>(a, b); }
    void set_stencil_test_enable(VkBool32 m) { cmd<&vkCmdSetStencilTestEnable>(m); }
    void set_stencil_op(VkStencilFaceFlags f, VkStencilOp a, VkStencilOp b, VkStencilOp c, VkCompareOp d) { cmd<&vkCmdSetStencilOp>(f, a, b, c, d); }
    void set_stencil_reference(VkStencilFaceFlags f, uint32_t v) { cmd<&vkCmdSetStencilReference>(f, v); }
    void set_stencil_compare_mask(VkStencilFaceFlags f, uint32_t v) { cmd<&vkCmdSetStencilCompareMask>(f, v); }
    void set_stencil_write_mask(VkStencilFaceFlags f, uint32_t v) { cmd<&vkCmdSetStencilWriteMask>(f, v); }
    void set_depth_bias_enable(VkBool32 m) { cmd<&vkCmdSetDepthBiasEnable>(m); }
    void set_depth_bias(float c, float clamp, float s) { cmd<&vkCmdSetDepthBias>(c, clamp, s); }
    void end_rendering() {
        cmd<&vkCmdEndRendering>();
        if (thr_) publish();   // a pass end: hand the pass to the back end
    }
    void reset_query_pool(VkQueryPool p, uint32_t f, uint32_t n) { cmd<&vkCmdResetQueryPool>(p, f, n); }
    void begin_query(VkQueryPool p, uint32_t q, VkQueryControlFlags f) { cmd<&vkCmdBeginQuery>(p, q, f); }
    void end_query(VkQueryPool p, uint32_t q) { cmd<&vkCmdEndQuery>(p, q); }
    void begin_query_indexed(VkQueryPool p, uint32_t q, VkQueryControlFlags f, uint32_t i) { cmd<&vkCmdBeginQueryIndexedEXT>(p, q, f, i); }
    void end_query_indexed(VkQueryPool p, uint32_t q, uint32_t i) { cmd<&vkCmdEndQueryIndexedEXT>(p, q, i); }
    void end_debug_label() { cmd<&vkCmdEndDebugUtilsLabelEXT>(); }
    void set_checkpoint(const void* marker) { cmd<&vkCmdSetCheckpointNV>(marker); }   // an interned, stable marker (Device::intern_checkpoint)
    void fill_buffer(VkBuffer b, VkDeviceSize o, VkDeviceSize n, uint32_t v) { cmd<&vkCmdFillBuffer>(b, o, n, v); }
    void copy_query_pool_results(VkQueryPool p, uint32_t f, uint32_t n, VkBuffer d, VkDeviceSize o, VkDeviceSize st, VkQueryResultFlags fl) {
        cmd<&vkCmdCopyQueryPoolResults>(p, f, n, d, o, st, fl);
    }
    void write_timestamp(VkPipelineStageFlagBits s, VkQueryPool p, uint32_t q) { cmd<&vkCmdWriteTimestamp>(s, p, q); }

    // ---- pointer arguments: the data is copied into the record ----
    void set_blend_constants(const float c[4]) { if (!loop_) vkCmdSetBlendConstants(cb_, c); else enc_blend_constants(c); }
    void set_depth_bias2(const VkDepthBiasInfoEXT* p) { if (!loop_) vkCmdSetDepthBias2EXT(cb_, p); else enc_depth_bias2(p); }
    void set_viewport_with_count(uint32_t n, const VkViewport* p) { if (!loop_) vkCmdSetViewportWithCount(cb_, n, p); else enc_viewports(n, p); }
    void set_scissor_with_count(uint32_t n, const VkRect2D* p) { if (!loop_) vkCmdSetScissorWithCount(cb_, n, p); else enc_scissors(n, p); }
    void bind_vertex_buffers(uint32_t f, uint32_t n, const VkBuffer* b, const VkDeviceSize* o) {
        if (!loop_) vkCmdBindVertexBuffers(cb_, f, n, b, o); else enc_vb(f, n, b, o, nullptr, nullptr, 0);
    }
    void bind_vertex_buffers2(uint32_t f, uint32_t n, const VkBuffer* b, const VkDeviceSize* o, const VkDeviceSize* sz, const VkDeviceSize* st) {
        if (!loop_) vkCmdBindVertexBuffers2(cb_, f, n, b, o, sz, st); else enc_vb(f, n, b, o, sz, st, 1);
    }
    void bind_transform_feedback_buffers(uint32_t f, uint32_t n, const VkBuffer* b, const VkDeviceSize* o, const VkDeviceSize* sz) {
        if (!loop_) vkCmdBindTransformFeedbackBuffersEXT(cb_, f, n, b, o, sz); else enc_vb(f, n, b, o, sz, nullptr, 2);
    }
    void begin_transform_feedback(uint32_t f, uint32_t n, const VkBuffer* b, const VkDeviceSize* o) {
        if (!loop_) vkCmdBeginTransformFeedbackEXT(cb_, f, n, b, o); else enc_vb(f, n, b, o, nullptr, nullptr, 3);
    }
    void end_transform_feedback(uint32_t f, uint32_t n, const VkBuffer* b, const VkDeviceSize* o) {
        if (!loop_) vkCmdEndTransformFeedbackEXT(cb_, f, n, b, o); else enc_vb(f, n, b, o, nullptr, nullptr, 4);
    }
    void bind_descriptor_sets(VkPipelineBindPoint bp, VkPipelineLayout l, uint32_t first, uint32_t n, const VkDescriptorSet* s, uint32_t dn, const uint32_t* d) {
        if (!loop_) vkCmdBindDescriptorSets(cb_, bp, l, first, n, s, dn, d); else enc_bind_sets(bp, l, first, n, s, dn, d);
    }
    void push_descriptor_set(VkPipelineBindPoint bp, VkPipelineLayout l, uint32_t set, uint32_t n, const VkWriteDescriptorSet* w) {
        if (!loop_) vkCmdPushDescriptorSetKHR(cb_, bp, l, set, n, w); else enc_push_set(bp, l, set, n, w);
    }
    // The template's data is an array of n VkDescriptorBufferInfo (the only template the replay builds: nvn_pipeline.cpp).
    void push_descriptor_set_with_template(VkDescriptorUpdateTemplate t, VkPipelineLayout l, uint32_t set, const VkDescriptorBufferInfo* bufs, uint32_t n) {
        if (!loop_) {
            if (note_) rec_detail::note_template(bufs, n);   // [nvn] rec_hash on: what the template's data is
            vkCmdPushDescriptorSetWithTemplateKHR(cb_, t, l, set, bufs);
        } else {
            enc_tmpl(t, l, set, bufs, n);
        }
    }
    void push_constants(VkPipelineLayout l, VkShaderStageFlags st, uint32_t o, uint32_t sz, const void* d) {
        if (!loop_) vkCmdPushConstants(cb_, l, st, o, sz, d); else enc_push_constants(l, st, o, sz, d);
    }
    void begin_rendering(const VkRenderingInfo* ri) { if (!loop_) vkCmdBeginRendering(cb_, ri); else enc_begin_rendering(ri); }
    void pipeline_barrier2(const VkDependencyInfo* di) { if (!loop_) vkCmdPipelineBarrier2(cb_, di); else enc_barrier2(di); }
    void clear_attachments(uint32_t na, const VkClearAttachment* a, uint32_t nr, const VkClearRect* r) {
        if (!loop_) vkCmdClearAttachments(cb_, na, a, nr, r); else enc_clear_attachments(na, a, nr, r);
    }
    void clear_color_image(VkImage i, VkImageLayout l, const VkClearColorValue* c, uint32_t n, const VkImageSubresourceRange* r) {
        if (!loop_) vkCmdClearColorImage(cb_, i, l, c, n, r); else enc_clear_image(i, l, c, nullptr, n, r);
    }
    void clear_depth_stencil_image(VkImage i, VkImageLayout l, const VkClearDepthStencilValue* c, uint32_t n, const VkImageSubresourceRange* r) {
        if (!loop_) vkCmdClearDepthStencilImage(cb_, i, l, c, n, r); else enc_clear_image(i, l, nullptr, c, n, r);
    }
    void begin_debug_label(const VkDebugUtilsLabelEXT* l) { if (!loop_) vkCmdBeginDebugUtilsLabelEXT(cb_, l); else enc_label(l); }
    void update_buffer(VkBuffer b, VkDeviceSize o, VkDeviceSize n, const void* d) {
        if (!loop_) vkCmdUpdateBuffer(cb_, b, o, n, d); else enc_update_buffer(b, o, n, d);
    }
    void copy_buffer(VkBuffer s, VkBuffer d, uint32_t n, const VkBufferCopy* r) { if (!loop_) vkCmdCopyBuffer(cb_, s, d, n, r); else enc_copy_buffer(s, d, n, r); }
    // Issue 0083 (A3): the direct sites that synced most (reports, copies, masked clears, write-backs) record through these.
    void set_viewport(uint32_t f, uint32_t n, const VkViewport* p) { if (!loop_) vkCmdSetViewport(cb_, f, n, p); else enc_viewport1(f, n, p); }
    void set_scissor(uint32_t f, uint32_t n, const VkRect2D* p) { if (!loop_) vkCmdSetScissor(cb_, f, n, p); else enc_scissor1(f, n, p); }
    void copy_buffer_to_image(VkBuffer s, VkImage d, VkImageLayout l, uint32_t n, const VkBufferImageCopy* r) {
        if (!loop_) vkCmdCopyBufferToImage(cb_, s, d, l, n, r); else enc_bic(0, d, l, s, n, r);
    }
    void copy_image_to_buffer(VkImage s, VkImageLayout l, VkBuffer d, uint32_t n, const VkBufferImageCopy* r) {
        if (!loop_) vkCmdCopyImageToBuffer(cb_, s, l, d, n, r); else enc_bic(1, s, l, d, n, r);
    }
    void copy_image(VkImage s, VkImageLayout sl, VkImage d, VkImageLayout dl, uint32_t n, const VkImageCopy* r) {
        if (!loop_) vkCmdCopyImage(cb_, s, sl, d, dl, n, r); else enc_copy_image(s, sl, d, dl, n, r, nullptr, VK_FILTER_NEAREST);
    }
    void blit_image(VkImage s, VkImageLayout sl, VkImage d, VkImageLayout dl, uint32_t n, const VkImageBlit* r, VkFilter f) {
        if (!loop_) vkCmdBlitImage(cb_, s, sl, d, dl, n, r, f); else enc_copy_image(s, sl, d, dl, n, nullptr, r, f);
    }
    // The Vulkan 1.0 barrier (a few direct sites use it; inline must keep making the same call).
    void pipeline_barrier(VkPipelineStageFlags ss, VkPipelineStageFlags ds, VkDependencyFlags fl, uint32_t nm, const VkMemoryBarrier* m, uint32_t nb,
                          const VkBufferMemoryBarrier* b, uint32_t ni, const VkImageMemoryBarrier* i) {
        if (!loop_) vkCmdPipelineBarrier(cb_, ss, ds, fl, nm, m, nb, b, ni, i); else enc_barrier1(ss, ds, fl, nm, m, nb, b, ni, i);
    }

    static constexpr size_t kChunkWords = 8192;   // 64 KiB; a larger record gets a chunk of its own

private:
    template <auto* PFn, class... X> void cmd(X... x) {
        if (!loop_) {
            (*PFn)(cb_, x...);
            return;
        }
        using T = typename rec_detail::Scalar<PFn>::Tup;
        if (hash_) front<PFn>(x...);
        new (alloc(sizeof(T), &rec_detail::Scalar<PFn>::play)) T(x...);
    }
    template <auto* PFn, class... X> void front(X... x) {
        if (!rec_detail::front_hashable(reinterpret_cast<const void*>(*PFn))) return;
        (*PFn)(rec_detail::front_cb(), x...);
    }
    void* alloc(size_t bytes, rec_detail::PlayFn play);   // the payload of a new record (8-byte aligned, stable until played)
    void play();
    void publish();                                        // thread: hand what is queued to the back end

    void enc_blend_constants(const float c[4]);
    void enc_depth_bias2(const VkDepthBiasInfoEXT* p);
    void enc_viewports(uint32_t n, const VkViewport* p);
    void enc_scissors(uint32_t n, const VkRect2D* p);
    void enc_vb(uint32_t f, uint32_t n, const VkBuffer* b, const VkDeviceSize* o, const VkDeviceSize* sz, const VkDeviceSize* st, int kind);
    void enc_bind_sets(VkPipelineBindPoint bp, VkPipelineLayout l, uint32_t first, uint32_t n, const VkDescriptorSet* s, uint32_t dn, const uint32_t* d);
    void enc_push_set(VkPipelineBindPoint bp, VkPipelineLayout l, uint32_t set, uint32_t n, const VkWriteDescriptorSet* w);
    void enc_tmpl(VkDescriptorUpdateTemplate t, VkPipelineLayout l, uint32_t set, const VkDescriptorBufferInfo* bufs, uint32_t n);
    void enc_push_constants(VkPipelineLayout l, VkShaderStageFlags st, uint32_t o, uint32_t sz, const void* d);
    void enc_begin_rendering(const VkRenderingInfo* ri);
    void enc_barrier2(const VkDependencyInfo* di);
    void enc_clear_attachments(uint32_t na, const VkClearAttachment* a, uint32_t nr, const VkClearRect* r);
    void enc_clear_image(VkImage i, VkImageLayout l, const VkClearColorValue* c, const VkClearDepthStencilValue* ds, uint32_t n, const VkImageSubresourceRange* r);
    void enc_label(const VkDebugUtilsLabelEXT* l);
    void enc_update_buffer(VkBuffer b, VkDeviceSize o, VkDeviceSize n, const void* d);
    void enc_copy_buffer(VkBuffer s, VkBuffer d, uint32_t n, const VkBufferCopy* r);
    void enc_viewport1(uint32_t f, uint32_t n, const VkViewport* p);
    void enc_scissor1(uint32_t f, uint32_t n, const VkRect2D* p);
    void enc_bic(int to_buffer, VkImage i, VkImageLayout l, VkBuffer b, uint32_t n, const VkBufferImageCopy* r);
    void enc_copy_image(VkImage s, VkImageLayout sl, VkImage d, VkImageLayout dl, uint32_t n, const VkImageCopy* c, const VkImageBlit* b, VkFilter f);
    void enc_barrier1(VkPipelineStageFlags ss, VkPipelineStageFlags ds, VkDependencyFlags fl, uint32_t nm, const VkMemoryBarrier* m, uint32_t nb,
                      const VkBufferMemoryBarrier* b, uint32_t ni, const VkImageMemoryBarrier* i);

    VkCommandBuffer cb_ = VK_NULL_HANDLE;
    bool loop_ = false;      // records instead of calling (loopback or thread)
    bool thr_ = false;       // thread: the records go to the back end's queue
    bool note_ = false;      // inline and rec_hash on: note the template data of each push
    bool hash_ = false;      // loopback and rec_hash on: hash each record at this API
    // Loopback buffer: chunks of kChunkWords words (an oversized record has its own, larger chunk); chunk_ = index of the one being
    // written. Chunks stay allocated across submissions.
    struct Chunk { std::unique_ptr<uint64_t[]> w; size_t cap = 0, used = 0; };
    std::vector<Chunk> chunks_;
    size_t chunk_ = 0;
    uint32_t pending_ = 0;   // records not played yet (thread: queued since the last sync)
    uint64_t played_ = 0;
    uint64_t start_ = 0;     // thread: the back end's record count when this Rec took it over (records before it belong to earlier submissions)
};

}  // namespace nxrt::nvn
