// SPDX-License-Identifier: GPL-3.0-or-later
// [nvn] rec_hash: see nvn_rec_hash.h.
#include "nvn_rec_hash.h"

#include <intrin.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <vector>

#include "nxrt/config.h"
#include "nxrt/log.h"
#include "nxrt/tt.h"

namespace nxrt::nvn::rechash {

// ---- Rec ---------------------------------------------------------------------------------------------------------------
void Rec::mix(uint64_t& acc, uint64_t x) {
    x += 0x9e3779b97f4a7c15ull;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    x ^= x >> 31;
    acc = (acc ^ x) * 0x100000001b3ull + 0x7f4a7c15ull;
}
void Rec::reset() {
    full = shape = 0xcbf29ce484222325ull;
    calls = 0;
    std::memset(per_fn, 0, sizeof(per_fn));
    canon_.clear();
}
void Rec::begin(uint32_t fn) {
    ++calls;
    if (fn < kMaxFn) ++per_fn[fn];
    v(0xC0DE0000ull | fn);
}
void Rec::f(float x) {
    uint32_t b;
    std::memcpy(&b, &x, 4);
    v(b);
}
void Rec::h(uint64_t handle) {
    if (!handle) { mix(full, 0); mix(shape, 0); return; }
    auto it = canon_.emplace(handle, static_cast<uint32_t>(canon_.size() + 1)).first;
    mix(full, 0x100000000ull | it->second);
    mix(shape, 1);
}
void Rec::str(const char* s) {
    const size_t n = s ? std::strlen(s) : 0;
    v(n);
    for (size_t i = 0; i < n; ++i) v(static_cast<uint8_t>(s[i]));
}

// ---- serializers -------------------------------------------------------------------------------------------------------
namespace {
void ser_range(Rec& r, const VkImageSubresourceRange& s) {
    r.v(s.aspectMask); r.v(s.baseMipLevel); r.v(s.levelCount); r.v(s.baseArrayLayer); r.v(s.layerCount);
}
void ser_rect(Rec& r, const VkRect2D& a) { r.v(static_cast<uint32_t>(a.offset.x)); r.v(static_cast<uint32_t>(a.offset.y)); r.v(a.extent.width); r.v(a.extent.height); }
void ser_off3(Rec& r, const VkOffset3D& o) { r.v(static_cast<uint32_t>(o.x)); r.v(static_cast<uint32_t>(o.y)); r.v(static_cast<uint32_t>(o.z)); }
void ser_ext3(Rec& r, const VkExtent3D& e) { r.v(e.width); r.v(e.height); r.v(e.depth); }
void ser_clear(Rec& r, const VkClearValue& c) {
    for (int i = 0; i < 4; ++i) r.v(c.color.uint32[i]);   // the union: color bits cover depth/stencil's bytes too
}
void ser_attachment(Rec& r, const VkRenderingAttachmentInfo& a) {
    r.v(a.sType); r.h(reinterpret_cast<uint64_t>(a.imageView)); r.v(a.imageLayout); r.v(a.resolveMode);
    r.h(reinterpret_cast<uint64_t>(a.resolveImageView)); r.v(a.resolveImageLayout); r.v(a.loadOp); r.v(a.storeOp);
    ser_clear(r, a.clearValue);
}
void ser_pnext(Rec& r, const void* p) {
    for (const VkBaseInStructure* s = static_cast<const VkBaseInStructure*>(p); s; s = s->pNext) r.v(s->sType);   // sType only
}
}  // namespace

void ser_image_subresource_layers(Rec& r, const VkImageSubresourceLayers& s) { r.v(s.aspectMask); r.v(s.mipLevel); r.v(s.baseArrayLayer); r.v(s.layerCount); }

void ser_rendering_info(Rec& r, const VkRenderingInfo* p) {
    r.v(p->flags); ser_rect(r, p->renderArea); r.v(p->layerCount); r.v(p->viewMask); r.v(p->colorAttachmentCount);
    for (uint32_t i = 0; i < p->colorAttachmentCount; ++i) ser_attachment(r, p->pColorAttachments[i]);
    r.v(p->pDepthAttachment != nullptr);
    if (p->pDepthAttachment) ser_attachment(r, *p->pDepthAttachment);
    r.v(p->pStencilAttachment != nullptr);
    if (p->pStencilAttachment) ser_attachment(r, *p->pStencilAttachment);
    ser_pnext(r, p->pNext);
}

void ser_dependency_info(Rec& r, const VkDependencyInfo* p) {
    r.v(p->dependencyFlags);
    r.v(p->memoryBarrierCount);
    for (uint32_t i = 0; i < p->memoryBarrierCount; ++i) {
        const auto& m = p->pMemoryBarriers[i];
        r.v(m.srcStageMask); r.v(m.srcAccessMask); r.v(m.dstStageMask); r.v(m.dstAccessMask);
    }
    r.v(p->bufferMemoryBarrierCount);
    for (uint32_t i = 0; i < p->bufferMemoryBarrierCount; ++i) {
        const auto& b = p->pBufferMemoryBarriers[i];
        r.v(b.srcStageMask); r.v(b.srcAccessMask); r.v(b.dstStageMask); r.v(b.dstAccessMask); r.v(b.srcQueueFamilyIndex); r.v(b.dstQueueFamilyIndex);
        r.h(reinterpret_cast<uint64_t>(b.buffer)); r.o(b.offset); r.v(b.size);
    }
    r.v(p->imageMemoryBarrierCount);
    for (uint32_t i = 0; i < p->imageMemoryBarrierCount; ++i) {
        const auto& m = p->pImageMemoryBarriers[i];
        r.v(m.srcStageMask); r.v(m.srcAccessMask); r.v(m.dstStageMask); r.v(m.dstAccessMask); r.v(m.oldLayout); r.v(m.newLayout);
        r.v(m.srcQueueFamilyIndex); r.v(m.dstQueueFamilyIndex); r.h(reinterpret_cast<uint64_t>(m.image)); ser_range(r, m.subresourceRange);
    }
}

void ser_barrier_legacy(Rec& r, uint32_t nm, const VkMemoryBarrier* m, uint32_t nb, const VkBufferMemoryBarrier* b, uint32_t ni, const VkImageMemoryBarrier* i) {
    r.v(nm);
    for (uint32_t k = 0; k < nm; ++k) { r.v(m[k].srcAccessMask); r.v(m[k].dstAccessMask); }
    r.v(nb);
    for (uint32_t k = 0; k < nb; ++k) {
        r.v(b[k].srcAccessMask); r.v(b[k].dstAccessMask); r.v(b[k].srcQueueFamilyIndex); r.v(b[k].dstQueueFamilyIndex);
        r.h(reinterpret_cast<uint64_t>(b[k].buffer)); r.o(b[k].offset); r.v(b[k].size);
    }
    r.v(ni);
    for (uint32_t k = 0; k < ni; ++k) {
        r.v(i[k].srcAccessMask); r.v(i[k].dstAccessMask); r.v(i[k].oldLayout); r.v(i[k].newLayout); r.v(i[k].srcQueueFamilyIndex);
        r.v(i[k].dstQueueFamilyIndex); r.h(reinterpret_cast<uint64_t>(i[k].image)); ser_range(r, i[k].subresourceRange);
    }
}

void ser_writes(Rec& r, uint32_t n, const VkWriteDescriptorSet* w) {
    r.v(n);
    for (uint32_t k = 0; k < n; ++k) {
        const auto& x = w[k];
        r.h(reinterpret_cast<uint64_t>(x.dstSet)); r.v(x.dstBinding); r.v(x.dstArrayElement); r.v(x.descriptorCount); r.v(x.descriptorType);
        for (uint32_t i = 0; i < x.descriptorCount; ++i) {
            switch (x.descriptorType) {
                case VK_DESCRIPTOR_TYPE_SAMPLER: case VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER: case VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:
                case VK_DESCRIPTOR_TYPE_STORAGE_IMAGE: case VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT:
                    if (x.pImageInfo) { r.h(reinterpret_cast<uint64_t>(x.pImageInfo[i].sampler)); r.h(reinterpret_cast<uint64_t>(x.pImageInfo[i].imageView)); r.v(x.pImageInfo[i].imageLayout); }
                    break;
                case VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER: case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:
                case VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC: case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC:
                    if (x.pBufferInfo) { r.h(reinterpret_cast<uint64_t>(x.pBufferInfo[i].buffer)); r.o(x.pBufferInfo[i].offset); r.v(x.pBufferInfo[i].range); }
                    break;
                case VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER: case VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER:
                    if (x.pTexelBufferView) r.h(reinterpret_cast<uint64_t>(x.pTexelBufferView[i]));
                    break;
                default: break;
            }
        }
    }
}

void ser_buffer_copy(Rec& r, uint32_t n, const VkBufferCopy* p) {
    r.v(n);
    for (uint32_t i = 0; i < n; ++i) { r.o(p[i].srcOffset); r.o(p[i].dstOffset); r.v(p[i].size); }
}

namespace {
void ser_bic(Rec& r, uint32_t n, const VkBufferImageCopy* p) {
    r.v(n);
    for (uint32_t i = 0; i < n; ++i) {
        r.o(p[i].bufferOffset); r.v(p[i].bufferRowLength); r.v(p[i].bufferImageHeight); ser_image_subresource_layers(r, p[i].imageSubresource);
        ser_off3(r, p[i].imageOffset); ser_ext3(r, p[i].imageExtent);
    }
}
void ser_handles(Rec& r, uint32_t n, const VkBuffer* b) { r.v(n); for (uint32_t i = 0; i < n; ++i) r.h(reinterpret_cast<uint64_t>(b[i])); }
void ser_offsets(Rec& r, uint32_t n, const VkDeviceSize* o) { if (!o) { r.v(0); return; } r.v(1); for (uint32_t i = 0; i < n; ++i) r.o(o[i]); }
void ser_sizes(Rec& r, uint32_t n, const VkDeviceSize* o) { if (!o) { r.v(0); return; } r.v(1); for (uint32_t i = 0; i < n; ++i) r.v(o[i]); }
void ser_viewports(Rec& r, uint32_t n, const VkViewport* p) {
    r.v(n);
    for (uint32_t i = 0; i < n; ++i) { r.f(p[i].x); r.f(p[i].y); r.f(p[i].width); r.f(p[i].height); r.f(p[i].minDepth); r.f(p[i].maxDepth); }
}
void ser_scissors(Rec& r, uint32_t n, const VkRect2D* p) { r.v(n); for (uint32_t i = 0; i < n; ++i) ser_rect(r, p[i]); }
void ser_ranges(Rec& r, uint32_t n, const VkImageSubresourceRange* p) { r.v(n); for (uint32_t i = 0; i < n; ++i) ser_range(r, p[i]); }
void ser_bytes(Rec& r, const void* p, size_t n) {
    r.v(n);
    const uint8_t* b = static_cast<const uint8_t*>(p);
    size_t i = 0;
    for (; i + 8 <= n; i += 8) { uint64_t w; std::memcpy(&w, b + i, 8); r.v(w); }
    uint64_t t = 0;
    if (i < n) { std::memcpy(&t, b + i, n - i); r.v(t); }
}
}  // namespace

// ---- state --------------------------------------------------------------------------------------------------------------
namespace {
struct Tgt { VkCommandBuffer cb = VK_NULL_HANDLE; uint64_t serial = 0; Rec rec; };
// The submission's buffer and the played stream are shared: with [nvn] replay_backend = thread the front's direct calls and the back end's
// played records both go into the submission's buffer (Rec::sync orders them; g_main_lock covers a site that missed its sync, which is
// counted). The prologue and the front stream are the front's own.
Tgt t_main;
std::atomic<VkCommandBuffer> g_main_cb{VK_NULL_HANDLE};
std::atomic_flag g_main_lock = ATOMIC_FLAG_INIT;
thread_local Tgt t_pro;
thread_local Rec t_front;               // [nvn] replay_backend = loopback / thread: records hashed at Rec's API
Rec g_played;                           // ... and as Rec played them (thread: on nvn-vk)
thread_local bool t_pending = false, t_playing = false;
const VkCommandBuffer kFrontCb = reinterpret_cast<VkCommandBuffer>(static_cast<uintptr_t>(0x5EC0F0F0F0F0F0F1ull));
std::vector<const void*> g_shims;       // the installed shim addresses (sorted): Rec hashes at its API only through these
uint64_t g_loop_subs = 0, g_loop_bad = 0, g_unsynced = 0, g_loop_bad_win = 0, g_unsynced_win = 0, g_loop_subs_win = 0;
thread_local const VkDescriptorBufferInfo* t_tmpl = nullptr;
thread_local uint32_t t_tmpl_n = 0;
bool g_on = false;
int64_t g_every = 0;

struct Entry { const char* name; void (*inst)(); };
std::vector<Entry>& reg() { static std::vector<Entry> v; return v; }
uint32_t add(const char* name, void (*inst)()) { reg().push_back({name, inst}); return static_cast<uint32_t>(reg().size() - 1); }

const char* fn_name(uint32_t id);
void note_unsynced(uint32_t id);
// The accumulators a call is hashed into (at most two: the submission's and, while Rec plays, the played one).
inline int targets(VkCommandBuffer cb, uint32_t id, Rec** ts, bool* lock) {
    if (!cb) return 0;
    if (cb == kFrontCb) { ts[0] = &t_front; return 1; }
    if (cb == g_main_cb.load(std::memory_order_relaxed)) {
        *lock = true;
        while (g_main_lock.test_and_set(std::memory_order_acquire)) _mm_pause();
        ts[0] = &t_main.rec;
        if (t_playing) { ts[1] = &g_played; return 2; }
        if (t_pending) note_unsynced(id);
        return 1;
    }
    if (cb == t_pro.cb) { ts[0] = &t_pro.rec; return 1; }
    return 0;
}

struct MainLock {
    bool held = false;
    ~MainLock() { if (held) g_main_lock.clear(std::memory_order_release); }
};

// The 10 s summary and the log trigger (render thread only).
struct Stats {
    uint64_t total = 0, subs = 0, calls = 0, fn[kMaxFn] = {};
    uint64_t last_frame = 0;
    int64_t t0_ms = 0;
    uint32_t last_cp = 0;
} g_st;
}  // namespace

#define SHIM(NAME, SIG, CALL, BODY)                                                               \
    namespace {                                                                                   \
    PFN_##NAME real_##NAME;                                                                       \
    uint32_t id_##NAME;                                                                           \
    void VKAPI_CALL shim_##NAME SIG {                                                             \
        {                                                                                         \
            Rec* ts_[2];                                                                          \
            MainLock lk_;   /* released even if BODY throws */                                    \
            const int nt_ = targets(cb, id_##NAME, ts_, &lk_.held);                               \
            for (int k_ = 0; k_ < nt_; ++k_) { Rec* r_ = ts_[k_]; r_->begin(id_##NAME); BODY }   \
        }                                                                                         \
        if (cb == kFrontCb) return;                                                               \
        real_##NAME CALL;                                                                         \
    }                                                                                             \
    void inst_##NAME() {                                                                          \
        real_##NAME = NAME;                                                                       \
        if (real_##NAME) { NAME = shim_##NAME; g_shims.push_back(reinterpret_cast<const void*>(shim_##NAME)); } \
    }                                                                                             \
    const bool reg_##NAME = (id_##NAME = add(#NAME, inst_##NAME), true);                          \
    }

#define H(x) r_->h(reinterpret_cast<uint64_t>(x))
#define V(x) r_->v(static_cast<uint64_t>(x))
#define O(x) r_->o(static_cast<uint64_t>(x))

// ---- draws, dispatches, state ----
SHIM(vkCmdDraw, (VkCommandBuffer cb, uint32_t a, uint32_t b, uint32_t c, uint32_t d), (cb, a, b, c, d), V(a); V(b); V(c); V(d);)
SHIM(vkCmdDrawIndexed, (VkCommandBuffer cb, uint32_t a, uint32_t b, uint32_t c, int32_t d, uint32_t e), (cb, a, b, c, d, e), V(a); V(b); V(c); V(static_cast<uint32_t>(d)); V(e);)
SHIM(vkCmdDrawIndirect, (VkCommandBuffer cb, VkBuffer b, VkDeviceSize o, uint32_t n, uint32_t s), (cb, b, o, n, s), H(b); O(o); V(n); V(s);)
SHIM(vkCmdDrawIndexedIndirect, (VkCommandBuffer cb, VkBuffer b, VkDeviceSize o, uint32_t n, uint32_t s), (cb, b, o, n, s), H(b); O(o); V(n); V(s);)
SHIM(vkCmdDrawIndirectCount, (VkCommandBuffer cb, VkBuffer b, VkDeviceSize o, VkBuffer cbuf, VkDeviceSize co, uint32_t m, uint32_t s), (cb, b, o, cbuf, co, m, s), H(b); O(o); H(cbuf); O(co); V(m); V(s);)
SHIM(vkCmdDrawIndexedIndirectCount, (VkCommandBuffer cb, VkBuffer b, VkDeviceSize o, VkBuffer cbuf, VkDeviceSize co, uint32_t m, uint32_t s), (cb, b, o, cbuf, co, m, s), H(b); O(o); H(cbuf); O(co); V(m); V(s);)
SHIM(vkCmdDrawIndirectByteCountEXT, (VkCommandBuffer cb, uint32_t ic, uint32_t fi, VkBuffer b, VkDeviceSize bo, uint32_t co, uint32_t vs), (cb, ic, fi, b, bo, co, vs), V(ic); V(fi); H(b); O(bo); V(co); V(vs);)
SHIM(vkCmdDispatch, (VkCommandBuffer cb, uint32_t x, uint32_t y, uint32_t z), (cb, x, y, z), V(x); V(y); V(z);)
SHIM(vkCmdDispatchIndirect, (VkCommandBuffer cb, VkBuffer b, VkDeviceSize o), (cb, b, o), H(b); O(o);)
SHIM(vkCmdBindPipeline, (VkCommandBuffer cb, VkPipelineBindPoint bp, VkPipeline p), (cb, bp, p), V(bp); H(p);)
SHIM(vkCmdBindIndexBuffer, (VkCommandBuffer cb, VkBuffer b, VkDeviceSize o, VkIndexType t), (cb, b, o, t), H(b); O(o); V(t);)
SHIM(vkCmdBindVertexBuffers, (VkCommandBuffer cb, uint32_t f, uint32_t n, const VkBuffer* b, const VkDeviceSize* o), (cb, f, n, b, o), V(f); ser_handles(*r_, n, b); ser_offsets(*r_, n, o);)
SHIM(vkCmdBindVertexBuffers2, (VkCommandBuffer cb, uint32_t f, uint32_t n, const VkBuffer* b, const VkDeviceSize* o, const VkDeviceSize* sz, const VkDeviceSize* st), (cb, f, n, b, o, sz, st),
     V(f); ser_handles(*r_, n, b); ser_offsets(*r_, n, o); ser_sizes(*r_, n, sz); ser_sizes(*r_, n, st);)
SHIM(vkCmdBindTransformFeedbackBuffersEXT, (VkCommandBuffer cb, uint32_t f, uint32_t n, const VkBuffer* b, const VkDeviceSize* o, const VkDeviceSize* sz), (cb, f, n, b, o, sz),
     V(f); ser_handles(*r_, n, b); ser_offsets(*r_, n, o); ser_sizes(*r_, n, sz);)
SHIM(vkCmdBeginTransformFeedbackEXT, (VkCommandBuffer cb, uint32_t f, uint32_t n, const VkBuffer* b, const VkDeviceSize* o), (cb, f, n, b, o), V(f); if (b) ser_handles(*r_, n, b); ser_offsets(*r_, n, o);)
SHIM(vkCmdEndTransformFeedbackEXT, (VkCommandBuffer cb, uint32_t f, uint32_t n, const VkBuffer* b, const VkDeviceSize* o), (cb, f, n, b, o), V(f); if (b) ser_handles(*r_, n, b); ser_offsets(*r_, n, o);)
SHIM(vkCmdBindDescriptorSets, (VkCommandBuffer cb, VkPipelineBindPoint bp, VkPipelineLayout l, uint32_t f, uint32_t n, const VkDescriptorSet* s, uint32_t dn, const uint32_t* d), (cb, bp, l, f, n, s, dn, d),
     V(bp); H(l); V(f); V(n); for (uint32_t i = 0; i < n; ++i) H(s[i]); V(dn); for (uint32_t i = 0; i < dn; ++i) O(d[i]);)
SHIM(vkCmdPushDescriptorSetKHR, (VkCommandBuffer cb, VkPipelineBindPoint bp, VkPipelineLayout l, uint32_t set, uint32_t n, const VkWriteDescriptorSet* w), (cb, bp, l, set, n, w), V(bp); H(l); V(set); ser_writes(*r_, n, w);)
SHIM(vkCmdPushDescriptorSetWithTemplateKHR, (VkCommandBuffer cb, VkDescriptorUpdateTemplate t, VkPipelineLayout l, uint32_t set, const void* data), (cb, t, l, set, data),
     H(t); H(l); V(set);
     if (t_tmpl && static_cast<const void*>(t_tmpl) == data) { V(t_tmpl_n); for (uint32_t i = 0; i < t_tmpl_n; ++i) { H(t_tmpl[i].buffer); O(t_tmpl[i].offset); V(t_tmpl[i].range); } } else V(0xdeadull);
     if (k_ + 1 == nt_) t_tmpl = nullptr;)
SHIM(vkCmdPushConstants, (VkCommandBuffer cb, VkPipelineLayout l, VkShaderStageFlags st, uint32_t o, uint32_t sz, const void* d), (cb, l, st, o, sz, d), H(l); V(st); V(o); ser_bytes(*r_, d, sz);)
SHIM(vkCmdSetViewport, (VkCommandBuffer cb, uint32_t f, uint32_t n, const VkViewport* p), (cb, f, n, p), V(f); ser_viewports(*r_, n, p);)
SHIM(vkCmdSetViewportWithCount, (VkCommandBuffer cb, uint32_t n, const VkViewport* p), (cb, n, p), ser_viewports(*r_, n, p);)
SHIM(vkCmdSetScissor, (VkCommandBuffer cb, uint32_t f, uint32_t n, const VkRect2D* p), (cb, f, n, p), V(f); ser_scissors(*r_, n, p);)
SHIM(vkCmdSetScissorWithCount, (VkCommandBuffer cb, uint32_t n, const VkRect2D* p), (cb, n, p), ser_scissors(*r_, n, p);)
SHIM(vkCmdSetLineWidth, (VkCommandBuffer cb, float w), (cb, w), r_->f(w);)
SHIM(vkCmdSetDepthBias, (VkCommandBuffer cb, float c, float k, float s), (cb, c, k, s), r_->f(c); r_->f(k); r_->f(s);)
SHIM(vkCmdSetDepthBias2EXT, (VkCommandBuffer cb, const VkDepthBiasInfoEXT* p), (cb, p), r_->f(p->depthBiasConstantFactor); r_->f(p->depthBiasClamp); r_->f(p->depthBiasSlopeFactor); ser_pnext(*r_, p->pNext);)
SHIM(vkCmdSetBlendConstants, (VkCommandBuffer cb, const float c[4]), (cb, c), for (int i = 0; i < 4; ++i) r_->f(c[i]);)
SHIM(vkCmdSetDepthBounds, (VkCommandBuffer cb, float a, float b), (cb, a, b), r_->f(a); r_->f(b);)
SHIM(vkCmdSetStencilCompareMask, (VkCommandBuffer cb, VkStencilFaceFlags f, uint32_t m), (cb, f, m), V(f); V(m);)
SHIM(vkCmdSetStencilWriteMask, (VkCommandBuffer cb, VkStencilFaceFlags f, uint32_t m), (cb, f, m), V(f); V(m);)
SHIM(vkCmdSetStencilReference, (VkCommandBuffer cb, VkStencilFaceFlags f, uint32_t m), (cb, f, m), V(f); V(m);)
SHIM(vkCmdSetStencilOp, (VkCommandBuffer cb, VkStencilFaceFlags f, VkStencilOp a, VkStencilOp b, VkStencilOp c, VkCompareOp d), (cb, f, a, b, c, d), V(f); V(a); V(b); V(c); V(d);)
SHIM(vkCmdSetCullMode, (VkCommandBuffer cb, VkCullModeFlags m), (cb, m), V(m);)
SHIM(vkCmdSetFrontFace, (VkCommandBuffer cb, VkFrontFace m), (cb, m), V(m);)
SHIM(vkCmdSetPrimitiveTopology, (VkCommandBuffer cb, VkPrimitiveTopology m), (cb, m), V(m);)
SHIM(vkCmdSetDepthCompareOp, (VkCommandBuffer cb, VkCompareOp m), (cb, m), V(m);)
SHIM(vkCmdSetDepthTestEnable, (VkCommandBuffer cb, VkBool32 m), (cb, m), V(m);)
SHIM(vkCmdSetDepthWriteEnable, (VkCommandBuffer cb, VkBool32 m), (cb, m), V(m);)
SHIM(vkCmdSetDepthBoundsTestEnable, (VkCommandBuffer cb, VkBool32 m), (cb, m), V(m);)
SHIM(vkCmdSetStencilTestEnable, (VkCommandBuffer cb, VkBool32 m), (cb, m), V(m);)
SHIM(vkCmdSetDepthBiasEnable, (VkCommandBuffer cb, VkBool32 m), (cb, m), V(m);)
SHIM(vkCmdSetRasterizerDiscardEnable, (VkCommandBuffer cb, VkBool32 m), (cb, m), V(m);)
SHIM(vkCmdSetPrimitiveRestartEnable, (VkCommandBuffer cb, VkBool32 m), (cb, m), V(m);)

// ---- rendering, barriers ----
SHIM(vkCmdBeginRendering, (VkCommandBuffer cb, const VkRenderingInfo* p), (cb, p), ser_rendering_info(*r_, p);)
SHIM(vkCmdEndRendering, (VkCommandBuffer cb), (cb), )
SHIM(vkCmdPipelineBarrier2, (VkCommandBuffer cb, const VkDependencyInfo* p), (cb, p), ser_dependency_info(*r_, p);)
SHIM(vkCmdPipelineBarrier, (VkCommandBuffer cb, VkPipelineStageFlags s, VkPipelineStageFlags d, VkDependencyFlags f, uint32_t nm, const VkMemoryBarrier* m, uint32_t nb, const VkBufferMemoryBarrier* b, uint32_t ni, const VkImageMemoryBarrier* i),
     (cb, s, d, f, nm, m, nb, b, ni, i), V(s); V(d); V(f); ser_barrier_legacy(*r_, nm, m, nb, b, ni, i);)

// ---- copies, clears ----
SHIM(vkCmdCopyBuffer, (VkCommandBuffer cb, VkBuffer s, VkBuffer d, uint32_t n, const VkBufferCopy* p), (cb, s, d, n, p), H(s); H(d); ser_buffer_copy(*r_, n, p);)
SHIM(vkCmdCopyImageToBuffer, (VkCommandBuffer cb, VkImage s, VkImageLayout l, VkBuffer d, uint32_t n, const VkBufferImageCopy* p), (cb, s, l, d, n, p), H(s); V(l); H(d); ser_bic(*r_, n, p);)
SHIM(vkCmdCopyBufferToImage, (VkCommandBuffer cb, VkBuffer s, VkImage d, VkImageLayout l, uint32_t n, const VkBufferImageCopy* p), (cb, s, d, l, n, p), H(s); H(d); V(l); ser_bic(*r_, n, p);)
SHIM(vkCmdCopyImage, (VkCommandBuffer cb, VkImage s, VkImageLayout sl, VkImage d, VkImageLayout dl, uint32_t n, const VkImageCopy* p), (cb, s, sl, d, dl, n, p),
     H(s); V(sl); H(d); V(dl); V(n); for (uint32_t i = 0; i < n; ++i) { ser_image_subresource_layers(*r_, p[i].srcSubresource); ser_off3(*r_, p[i].srcOffset); ser_image_subresource_layers(*r_, p[i].dstSubresource); ser_off3(*r_, p[i].dstOffset); ser_ext3(*r_, p[i].extent); })
SHIM(vkCmdBlitImage, (VkCommandBuffer cb, VkImage s, VkImageLayout sl, VkImage d, VkImageLayout dl, uint32_t n, const VkImageBlit* p, VkFilter f), (cb, s, sl, d, dl, n, p, f),
     H(s); V(sl); H(d); V(dl); V(f); V(n); for (uint32_t i = 0; i < n; ++i) { ser_image_subresource_layers(*r_, p[i].srcSubresource); ser_off3(*r_, p[i].srcOffsets[0]); ser_off3(*r_, p[i].srcOffsets[1]); ser_image_subresource_layers(*r_, p[i].dstSubresource); ser_off3(*r_, p[i].dstOffsets[0]); ser_off3(*r_, p[i].dstOffsets[1]); })
SHIM(vkCmdResolveImage, (VkCommandBuffer cb, VkImage s, VkImageLayout sl, VkImage d, VkImageLayout dl, uint32_t n, const VkImageResolve* p), (cb, s, sl, d, dl, n, p),
     H(s); V(sl); H(d); V(dl); V(n); for (uint32_t i = 0; i < n; ++i) { ser_image_subresource_layers(*r_, p[i].srcSubresource); ser_off3(*r_, p[i].srcOffset); ser_image_subresource_layers(*r_, p[i].dstSubresource); ser_off3(*r_, p[i].dstOffset); ser_ext3(*r_, p[i].extent); })
SHIM(vkCmdUpdateBuffer, (VkCommandBuffer cb, VkBuffer b, VkDeviceSize o, VkDeviceSize n, const void* d), (cb, b, o, n, d), H(b); O(o); ser_bytes(*r_, d, static_cast<size_t>(n));)
SHIM(vkCmdFillBuffer, (VkCommandBuffer cb, VkBuffer b, VkDeviceSize o, VkDeviceSize n, uint32_t d), (cb, b, o, n, d), H(b); O(o); V(n); V(d);)
SHIM(vkCmdClearColorImage, (VkCommandBuffer cb, VkImage i, VkImageLayout l, const VkClearColorValue* c, uint32_t n, const VkImageSubresourceRange* p), (cb, i, l, c, n, p),
     H(i); V(l); for (int k = 0; k < 4; ++k) V(c->uint32[k]); ser_ranges(*r_, n, p);)
SHIM(vkCmdClearDepthStencilImage, (VkCommandBuffer cb, VkImage i, VkImageLayout l, const VkClearDepthStencilValue* c, uint32_t n, const VkImageSubresourceRange* p), (cb, i, l, c, n, p),
     H(i); V(l); r_->f(c->depth); V(c->stencil); ser_ranges(*r_, n, p);)
SHIM(vkCmdClearAttachments, (VkCommandBuffer cb, uint32_t na, const VkClearAttachment* a, uint32_t nr, const VkClearRect* r), (cb, na, a, nr, r),
     V(na); for (uint32_t i = 0; i < na; ++i) { V(a[i].aspectMask); V(a[i].colorAttachment); for (int k = 0; k < 4; ++k) V(a[i].clearValue.color.uint32[k]); }
     V(nr); for (uint32_t i = 0; i < nr; ++i) { ser_rect(*r_, r[i].rect); V(r[i].baseArrayLayer); V(r[i].layerCount); })

// ---- queries, labels ----
SHIM(vkCmdResetQueryPool, (VkCommandBuffer cb, VkQueryPool p, uint32_t f, uint32_t n), (cb, p, f, n), H(p); V(f); V(n);)
SHIM(vkCmdBeginQuery, (VkCommandBuffer cb, VkQueryPool p, uint32_t q, VkQueryControlFlags f), (cb, p, q, f), H(p); V(q); V(f);)
SHIM(vkCmdEndQuery, (VkCommandBuffer cb, VkQueryPool p, uint32_t q), (cb, p, q), H(p); V(q);)
SHIM(vkCmdBeginQueryIndexedEXT, (VkCommandBuffer cb, VkQueryPool p, uint32_t q, VkQueryControlFlags f, uint32_t i), (cb, p, q, f, i), H(p); V(q); V(f); V(i);)
SHIM(vkCmdEndQueryIndexedEXT, (VkCommandBuffer cb, VkQueryPool p, uint32_t q, uint32_t i), (cb, p, q, i), H(p); V(q); V(i);)
SHIM(vkCmdWriteTimestamp, (VkCommandBuffer cb, VkPipelineStageFlagBits s, VkQueryPool p, uint32_t q), (cb, s, p, q), V(s); H(p); V(q);)
SHIM(vkCmdWriteTimestamp2, (VkCommandBuffer cb, VkPipelineStageFlags2 s, VkQueryPool p, uint32_t q), (cb, s, p, q), V(s); H(p); V(q);)
SHIM(vkCmdCopyQueryPoolResults, (VkCommandBuffer cb, VkQueryPool p, uint32_t f, uint32_t n, VkBuffer d, VkDeviceSize o, VkDeviceSize st, VkQueryResultFlags fl), (cb, p, f, n, d, o, st, fl), H(p); V(f); V(n); H(d); O(o); V(st); V(fl);)
SHIM(vkCmdBeginDebugUtilsLabelEXT, (VkCommandBuffer cb, const VkDebugUtilsLabelEXT* l), (cb, l), r_->str(l->pLabelName); for (int k = 0; k < 4; ++k) r_->f(l->color[k]);)
SHIM(vkCmdEndDebugUtilsLabelEXT, (VkCommandBuffer cb), (cb), )
SHIM(vkCmdSetCheckpointNV, (VkCommandBuffer cb, const void* m), (cb, m), H(m);)

// ---- install and the per-submission API ----
bool on() { return g_on; }

void install() {
    g_every = nxrt::config_get_int("nvn", "rec_hash", 0);
    if (g_every <= 0) return;
    for (auto& e : reg()) e.inst();
    std::sort(g_shims.begin(), g_shims.end());
    g_on = true;
    NXLOG_I("nvn.rechash", "on: %zu vkCmd* functions hashed, a line every %lld submissions and at each script @hash; template pushes hash their buffer infos when the call site notes them",
            reg().size(), static_cast<long long>(g_every));
}

void note_template_buffers(const VkDescriptorBufferInfo* p, uint32_t n) {
    if (!g_on) return;
    t_tmpl = p;
    t_tmpl_n = n;
}

void retarget_main(VkCommandBuffer cb) {
    if (!g_on) return;
    g_main_cb.store(cb, std::memory_order_relaxed);
    t_main.cb = cb;    // the hash, the serial and the front/played streams carry on: one submission across its split command buffers
}

void sub_begin(VkCommandBuffer cb, uint64_t serial) {
    if (!g_on) return;
    g_main_cb.store(cb, std::memory_order_relaxed);
    t_main.cb = cb;
    t_main.serial = serial;
    t_main.rec.reset();
    t_pro.cb = VK_NULL_HANDLE;
    t_pro.rec.reset();
    t_front.reset();
    g_played.reset();
}

VkCommandBuffer front_cb() { return kFrontCb; }
bool is_shim(const void* fn) { return g_on && std::binary_search(g_shims.begin(), g_shims.end(), fn); }
void set_pending(bool on) { t_pending = on; }
void set_playing(bool on) { t_playing = on; }
LoopCheck loop_check() {
    LoopCheck c;
    c.front = t_front.full;
    c.played = g_played.full;
    c.front_calls = t_front.calls;
    c.played_calls = g_played.calls;
    c.subs = g_loop_subs;
    c.mismatches = g_loop_bad;
    c.unsynced = g_unsynced;
    return c;
}
namespace {
const char* fn_name(uint32_t id) { return id < reg().size() ? reg()[id].name : "?"; }
void note_unsynced(uint32_t id) {
    ++g_unsynced;
    ++g_unsynced_win;
    if (g_unsynced <= 20)
        NXLOG_W("nvn.rechash", "loopback: %s recorded directly while Rec records were pending (a site without sync: the order differs from inline)", fn_name(id));
}
}  // namespace

void pro_begin(VkCommandBuffer pro) {
    if (!g_on) return;
    t_pro.cb = pro;
}

static int64_t now_ms() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

void sub_end(uint64_t frame) {
    if (!g_on) return;
    Stats& st = g_st;
    ++st.subs;
    ++st.total;
    st.calls += t_main.rec.calls + t_pro.rec.calls;
    if (t_front.calls || g_played.calls) {   // [nvn] replay_backend = loopback
        ++g_loop_subs;
        ++g_loop_subs_win;
        if (t_front.full != g_played.full || t_front.calls != g_played.calls) {
            ++g_loop_bad;
            ++g_loop_bad_win;
            if (g_loop_bad <= 10)
                NXLOG_W("nvn.rechash", "loopback: sub %llu: records at the API %u calls %016llx, played %u calls %016llx: MISMATCH",
                        static_cast<unsigned long long>(t_main.serial), t_front.calls, static_cast<unsigned long long>(t_front.full), g_played.calls,
                        static_cast<unsigned long long>(g_played.full));
        }
    }
    for (uint32_t i = 0; i < kMaxFn; ++i) st.fn[i] += t_main.rec.per_fn[i] + t_pro.rec.per_fn[i];
    const uint32_t cp = nxrt::tt::checkpoint_count();
    const bool mark = cp != st.last_cp;
    st.last_cp = cp;
    if (mark || st.total % static_cast<uint64_t>(g_every) == 0)
        NXLOG_I("nvn.rechash", "sub %llu frame %llu calls %u full %016llx shape %016llx pro %016llx procalls %u shapepro %016llx%s", static_cast<unsigned long long>(t_main.serial),
                static_cast<unsigned long long>(frame), t_main.rec.calls, static_cast<unsigned long long>(t_main.rec.full), static_cast<unsigned long long>(t_main.rec.shape),
                static_cast<unsigned long long>(t_pro.rec.full), t_pro.rec.calls, static_cast<unsigned long long>(t_pro.rec.shape), mark ? " (script mark)" : "");
    const int64_t t = now_ms();
    if (!st.t0_ms) { st.t0_ms = t; st.last_frame = frame; return; }
    if (t - st.t0_ms < 10000) return;
    const uint64_t frames = frame > st.last_frame ? frame - st.last_frame : 1;
    // top 10 functions by calls
    uint32_t idx[kMaxFn];
    const uint32_t nfn = static_cast<uint32_t>(std::min<size_t>(reg().size(), kMaxFn));
    for (uint32_t i = 0; i < nfn; ++i) idx[i] = i;
    std::sort(idx, idx + nfn, [&](uint32_t a, uint32_t b) { return st.fn[a] > st.fn[b]; });
    char top[512];
    int len = 0;
    top[0] = 0;
    for (uint32_t k = 0; k < std::min<uint32_t>(10, nfn) && len < 440; ++k)
        len += std::snprintf(top + len, sizeof(top) - len, " %s=%.1f", reg()[idx[k]].name + 5, static_cast<double>(st.fn[idx[k]]) / static_cast<double>(frames));
    NXLOG_I("nvn.rechash", "vk calls/frame %.1f over %llu frames (%llu submissions); per frame:%s", static_cast<double>(st.calls) / static_cast<double>(frames),
            static_cast<unsigned long long>(frames), static_cast<unsigned long long>(st.subs), top);
    if (g_loop_subs)
        NXLOG_I("nvn.rechash", "loopback: %llu submissions compared, %llu mismatches, %llu unsynced direct calls (10 s); totals %llu / %llu / %llu",
                static_cast<unsigned long long>(g_loop_subs_win), static_cast<unsigned long long>(g_loop_bad_win), static_cast<unsigned long long>(g_unsynced_win),
                static_cast<unsigned long long>(g_loop_subs), static_cast<unsigned long long>(g_loop_bad), static_cast<unsigned long long>(g_unsynced));
    g_loop_subs_win = g_loop_bad_win = g_unsynced_win = 0;
    st.calls = 0;
    st.subs = 0;
    std::memset(st.fn, 0, sizeof(st.fn));
    st.t0_ms = t;
    st.last_frame = frame;
}

}  // namespace nxrt::nvn::rechash
