// SPDX-License-Identifier: GPL-3.0-or-later
// Rec: see nvn_rec.h (issue 0078, mt-replay step A1).
#include "nvn_rec.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <string>

#include "nvn_rec_hash.h"
#include "nxrt/config.h"
#include "nxrt/log.h"

namespace nxrt::nvn {

bool rec_loopback() {
    static const bool v = [] {
        std::string s = nxrt::config_get_str("nvn", "replay_backend", "inline");
        for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (s == "loopback") {
            NXLOG_I("nvn.rec", "replay_backend = loopback: the draw path's commands are encoded into records and played at each sync (with [nvn] rec_hash on, "
                               "the records are hashed at the API and compared with what was played, per submission)");
            return true;
        }
        if (!s.empty() && s != "inline") NXLOG_W("nvn.rec", "replay_backend = %s is not inline or loopback (thread is step A2): inline", s.c_str());
        return false;
    }();
    return v;
}

namespace rec_detail {
bool front_hashable(const void* fn) { return rechash::on() && rechash::is_shim(fn); }
VkCommandBuffer front_cb() { return rechash::front_cb(); }
}  // namespace rec_detail

namespace {
constexpr size_t words_of(size_t bytes) { return (bytes + 7) / 8; }
constexpr size_t r8(size_t bytes) { return words_of(bytes) * 8; }

// Copies n elements behind the fixed part of a record; cur advances by whole words. Null in, null out.
template <class T> T* put(uint8_t*& cur, const T* src, size_t n) {
    if (!src || !n) return nullptr;
    T* d = reinterpret_cast<T*>(cur);
    std::memcpy(d, src, n * sizeof(T));
    cur += r8(n * sizeof(T));
    return d;
}
template <class T> size_t arr(const T* p, size_t n) { return p ? r8(n * sizeof(T)) : 0; }
template <class T> T* at(void* payload) { return static_cast<T*>(payload); }
template <class T> const T& of(const void* payload) { return *static_cast<const T*>(payload); }

#define FRONT(FN, ...) \
    do {                                                                                                  \
        if (hash_ && rec_detail::front_hashable(reinterpret_cast<const void*>(FN))) FN(rec_detail::front_cb(), __VA_ARGS__); \
    } while (0)
}  // namespace

void Rec::reset(VkCommandBuffer cb, bool loopback) {
    cb_ = cb;
    loop_ = loopback;
    hash_ = loopback && rechash::on();
    for (size_t i = 0; i <= chunk_ && i < chunks_.size(); ++i) chunks_[i].used = 0;
    chunk_ = 0;
    pending_ = 0;
    if (loop_) rechash::set_pending(false);
}

void* Rec::alloc(size_t bytes, rec_detail::PlayFn play) {
    const size_t words = 2 + words_of(bytes);
    if (chunks_.empty()) chunks_.push_back({std::make_unique<uint64_t[]>(std::max(kChunkWords, words)), std::max(kChunkWords, words), 0});
    if (chunks_[chunk_].used + words > chunks_[chunk_].cap) {
        if (chunks_[chunk_].used) ++chunk_;
        if (chunk_ == chunks_.size()) chunks_.push_back({});
        Chunk& c = chunks_[chunk_];
        if (c.cap < words) {
            c.cap = std::max(kChunkWords, words);
            c.w = std::make_unique<uint64_t[]>(c.cap);
        }
        c.used = 0;
    }
    Chunk& c = chunks_[chunk_];
    uint64_t* p = c.w.get() + c.used;
    auto* h = reinterpret_cast<rec_detail::Hdr*>(p);
    h->play = play;
    h->words = static_cast<uint32_t>(words);
    h->pad = 0;
    c.used += words;
    if (!pending_++) rechash::set_pending(true);
    return p + 2;
}

void Rec::play() {
    rechash::set_playing(true);
    for (size_t i = 0; i <= chunk_ && i < chunks_.size(); ++i) {
        Chunk& c = chunks_[i];
        const uint64_t* p = c.w.get();
        const uint64_t* e = p + c.used;
        while (p < e) {
            const auto* h = reinterpret_cast<const rec_detail::Hdr*>(p);
            h->play(cb_, p + 2);
            p += h->words;
        }
        c.used = 0;
    }
    rechash::set_playing(false);
    rechash::set_pending(false);
    chunk_ = 0;
    played_ += pending_;
    pending_ = 0;
}

// ---- records with pointer arguments ---------------------------------------------------------------------------------------
namespace {
struct RBlend { float c[4]; };
void play_blend(VkCommandBuffer cb, const void* p) { vkCmdSetBlendConstants(cb, of<RBlend>(p).c); }

struct RBias2 { VkDepthBiasInfoEXT info; VkDepthBiasRepresentationInfoEXT rep; };
void play_bias2(VkCommandBuffer cb, const void* p) { vkCmdSetDepthBias2EXT(cb, &of<RBias2>(p).info); }

struct RViewports { uint32_t n; const VkViewport* p; };
void play_viewports(VkCommandBuffer cb, const void* p) { vkCmdSetViewportWithCount(cb, of<RViewports>(p).n, of<RViewports>(p).p); }
struct RScissors { uint32_t n; const VkRect2D* p; };
void play_scissors(VkCommandBuffer cb, const void* p) { vkCmdSetScissorWithCount(cb, of<RScissors>(p).n, of<RScissors>(p).p); }

struct RVb { int kind; uint32_t f, n; const VkBuffer* b; const VkDeviceSize *o, *sz, *st; };
void play_vb(VkCommandBuffer cb, const void* p) {
    const RVb& r = of<RVb>(p);
    switch (r.kind) {
        case 0: vkCmdBindVertexBuffers(cb, r.f, r.n, r.b, r.o); break;
        case 1: vkCmdBindVertexBuffers2(cb, r.f, r.n, r.b, r.o, r.sz, r.st); break;
        case 2: vkCmdBindTransformFeedbackBuffersEXT(cb, r.f, r.n, r.b, r.o, r.sz); break;
        case 3: vkCmdBeginTransformFeedbackEXT(cb, r.f, r.n, r.b, r.o); break;
        default: vkCmdEndTransformFeedbackEXT(cb, r.f, r.n, r.b, r.o); break;
    }
}

struct RSets { VkPipelineBindPoint bp; VkPipelineLayout l; uint32_t first, n; const VkDescriptorSet* s; uint32_t dn; const uint32_t* d; };
void play_sets(VkCommandBuffer cb, const void* p) {
    const RSets& r = of<RSets>(p);
    vkCmdBindDescriptorSets(cb, r.bp, r.l, r.first, r.n, r.s, r.dn, r.d);
}

struct RPush { VkPipelineBindPoint bp; VkPipelineLayout l; uint32_t set, n; const VkWriteDescriptorSet* w; };
void play_push(VkCommandBuffer cb, const void* p) {
    const RPush& r = of<RPush>(p);
    vkCmdPushDescriptorSetKHR(cb, r.bp, r.l, r.set, r.n, r.w);
}
enum class WKind { None, Image, Buffer, Texel };
WKind write_kind(VkDescriptorType t) {
    switch (t) {
        case VK_DESCRIPTOR_TYPE_SAMPLER: case VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER: case VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:
        case VK_DESCRIPTOR_TYPE_STORAGE_IMAGE: case VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT:
            return WKind::Image;
        case VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER: case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:
        case VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC: case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC:
            return WKind::Buffer;
        case VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER: case VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER:
            return WKind::Texel;
        default: return WKind::None;
    }
}

struct RTmpl { VkDescriptorUpdateTemplate t; VkPipelineLayout l; uint32_t set, n; const VkDescriptorBufferInfo* bufs; };
void play_tmpl(VkCommandBuffer cb, const void* p) {
    const RTmpl& r = of<RTmpl>(p);
    rechash::note_template_buffers(r.bufs, r.n);
    vkCmdPushDescriptorSetWithTemplateKHR(cb, r.t, r.l, r.set, r.bufs);
}

struct RConst { VkPipelineLayout l; VkShaderStageFlags st; uint32_t o, sz; const void* d; };
void play_const(VkCommandBuffer cb, const void* p) {
    const RConst& r = of<RConst>(p);
    vkCmdPushConstants(cb, r.l, r.st, r.o, r.sz, r.d);
}

struct RRender { VkRenderingInfo ri; };
void play_render(VkCommandBuffer cb, const void* p) { vkCmdBeginRendering(cb, &of<RRender>(p).ri); }

struct RBarrier { VkDependencyInfo di; };
void play_barrier(VkCommandBuffer cb, const void* p) { vkCmdPipelineBarrier2(cb, &of<RBarrier>(p).di); }

struct RClearAtt { uint32_t na, nr; const VkClearAttachment* a; const VkClearRect* r; };
void play_clear_att(VkCommandBuffer cb, const void* p) {
    const RClearAtt& r = of<RClearAtt>(p);
    vkCmdClearAttachments(cb, r.na, r.a, r.nr, r.r);
}

struct RClearImg { VkImage i; VkImageLayout l; bool depth; VkClearColorValue c; VkClearDepthStencilValue ds; uint32_t n; const VkImageSubresourceRange* r; };
void play_clear_img(VkCommandBuffer cb, const void* p) {
    const RClearImg& r = of<RClearImg>(p);
    if (r.depth) vkCmdClearDepthStencilImage(cb, r.i, r.l, &r.ds, r.n, r.r);
    else vkCmdClearColorImage(cb, r.i, r.l, &r.c, r.n, r.r);
}

struct RLabel { VkDebugUtilsLabelEXT l; };
void play_label(VkCommandBuffer cb, const void* p) { vkCmdBeginDebugUtilsLabelEXT(cb, &of<RLabel>(p).l); }

struct RUpdate { VkBuffer b; VkDeviceSize o, n; const void* d; };
void play_update(VkCommandBuffer cb, const void* p) {
    const RUpdate& r = of<RUpdate>(p);
    vkCmdUpdateBuffer(cb, r.b, r.o, r.n, r.d);
}

struct RCopyBuf { VkBuffer s, d; uint32_t n; const VkBufferCopy* r; };
void play_copy_buf(VkCommandBuffer cb, const void* p) {
    const RCopyBuf& r = of<RCopyBuf>(p);
    vkCmdCopyBuffer(cb, r.s, r.d, r.n, r.r);
}
}  // namespace

void Rec::enc_blend_constants(const float c[4]) {
    FRONT(vkCmdSetBlendConstants, c);
    auto* r = at<RBlend>(alloc(sizeof(RBlend), play_blend));
    std::memcpy(r->c, c, sizeof r->c);
}

void Rec::enc_depth_bias2(const VkDepthBiasInfoEXT* p) {
    const auto* rep = static_cast<const VkDepthBiasRepresentationInfoEXT*>(p->pNext);
    if (rep && (rep->sType != VK_STRUCTURE_TYPE_DEPTH_BIAS_REPRESENTATION_INFO_EXT || rep->pNext)) {   // a chain the encoder does not know
        sync();
        vkCmdSetDepthBias2EXT(cb_, p);
        return;
    }
    FRONT(vkCmdSetDepthBias2EXT, p);
    auto* r = at<RBias2>(alloc(sizeof(RBias2), play_bias2));
    r->info = *p;
    if (rep) {
        r->rep = *rep;
        r->info.pNext = &r->rep;
    } else {
        r->info.pNext = nullptr;
    }
}

void Rec::enc_viewports(uint32_t n, const VkViewport* p) {
    FRONT(vkCmdSetViewportWithCount, n, p);
    void* pl = alloc(sizeof(RViewports) + arr(p, n), play_viewports);
    auto* r = at<RViewports>(pl);
    uint8_t* cur = static_cast<uint8_t*>(pl) + r8(sizeof(RViewports));
    r->n = n;
    r->p = put(cur, p, n);
}

void Rec::enc_scissors(uint32_t n, const VkRect2D* p) {
    FRONT(vkCmdSetScissorWithCount, n, p);
    void* pl = alloc(sizeof(RScissors) + arr(p, n), play_scissors);
    auto* r = at<RScissors>(pl);
    uint8_t* cur = static_cast<uint8_t*>(pl) + r8(sizeof(RScissors));
    r->n = n;
    r->p = put(cur, p, n);
}

void Rec::enc_vb(uint32_t f, uint32_t n, const VkBuffer* b, const VkDeviceSize* o, const VkDeviceSize* sz, const VkDeviceSize* st, int kind) {
    switch (kind) {
        case 0: FRONT(vkCmdBindVertexBuffers, f, n, b, o); break;
        case 1: FRONT(vkCmdBindVertexBuffers2, f, n, b, o, sz, st); break;
        case 2: FRONT(vkCmdBindTransformFeedbackBuffersEXT, f, n, b, o, sz); break;
        case 3: FRONT(vkCmdBeginTransformFeedbackEXT, f, n, b, o); break;
        default: FRONT(vkCmdEndTransformFeedbackEXT, f, n, b, o); break;
    }
    void* pl = alloc(r8(sizeof(RVb)) + arr(b, n) + arr(o, n) + arr(sz, n) + arr(st, n), play_vb);
    auto* r = at<RVb>(pl);
    uint8_t* cur = static_cast<uint8_t*>(pl) + r8(sizeof(RVb));
    r->kind = kind;
    r->f = f;
    r->n = n;
    r->b = put(cur, b, n);
    r->o = put(cur, o, n);
    r->sz = put(cur, sz, n);
    r->st = put(cur, st, n);
}

void Rec::enc_bind_sets(VkPipelineBindPoint bp, VkPipelineLayout l, uint32_t first, uint32_t n, const VkDescriptorSet* s, uint32_t dn, const uint32_t* d) {
    FRONT(vkCmdBindDescriptorSets, bp, l, first, n, s, dn, d);
    void* pl = alloc(r8(sizeof(RSets)) + arr(s, n) + arr(d, dn), play_sets);
    auto* r = at<RSets>(pl);
    uint8_t* cur = static_cast<uint8_t*>(pl) + r8(sizeof(RSets));
    r->bp = bp;
    r->l = l;
    r->first = first;
    r->n = n;
    r->s = put(cur, s, n);
    r->dn = dn;
    r->d = put(cur, d, dn);
}

void Rec::enc_push_set(VkPipelineBindPoint bp, VkPipelineLayout l, uint32_t set, uint32_t n, const VkWriteDescriptorSet* w) {
    size_t extra = 0;
    for (uint32_t k = 0; k < n; ++k) {
        if (w[k].pNext) {   // inline uniform blocks and the like: not used by the replay's push path
            sync();
            vkCmdPushDescriptorSetKHR(cb_, bp, l, set, n, w);
            return;
        }
        switch (write_kind(w[k].descriptorType)) {
            case WKind::Image: extra += arr(w[k].pImageInfo, w[k].descriptorCount); break;
            case WKind::Buffer: extra += arr(w[k].pBufferInfo, w[k].descriptorCount); break;
            case WKind::Texel: extra += arr(w[k].pTexelBufferView, w[k].descriptorCount); break;
            default: break;
        }
    }
    FRONT(vkCmdPushDescriptorSetKHR, bp, l, set, n, w);
    void* pl = alloc(r8(sizeof(RPush)) + arr(w, n) + extra, play_push);
    auto* r = at<RPush>(pl);
    uint8_t* cur = static_cast<uint8_t*>(pl) + r8(sizeof(RPush));
    r->bp = bp;
    r->l = l;
    r->set = set;
    r->n = n;
    VkWriteDescriptorSet* ws = put(cur, w, n);
    r->w = ws;
    for (uint32_t k = 0; k < n; ++k) {
        VkWriteDescriptorSet& x = ws[k];
        const WKind kind = write_kind(x.descriptorType);
        x.pImageInfo = kind == WKind::Image ? put(cur, w[k].pImageInfo, x.descriptorCount) : nullptr;
        x.pBufferInfo = kind == WKind::Buffer ? put(cur, w[k].pBufferInfo, x.descriptorCount) : nullptr;
        x.pTexelBufferView = kind == WKind::Texel ? put(cur, w[k].pTexelBufferView, x.descriptorCount) : nullptr;
    }
}

void Rec::push_descriptor_set_with_template(VkDescriptorUpdateTemplate t, VkPipelineLayout l, uint32_t set, const VkDescriptorBufferInfo* bufs, uint32_t n) {
    if (!loop_) {
        rechash::note_template_buffers(bufs, n);   // [nvn] rec_hash: what the template's data is (no-op when off)
        vkCmdPushDescriptorSetWithTemplateKHR(cb_, t, l, set, bufs);
        return;
    }
    if (hash_ && rec_detail::front_hashable(reinterpret_cast<const void*>(vkCmdPushDescriptorSetWithTemplateKHR))) {
        rechash::note_template_buffers(bufs, n);
        vkCmdPushDescriptorSetWithTemplateKHR(rec_detail::front_cb(), t, l, set, bufs);
    }
    void* pl = alloc(r8(sizeof(RTmpl)) + arr(bufs, n), play_tmpl);
    auto* r = at<RTmpl>(pl);
    uint8_t* cur = static_cast<uint8_t*>(pl) + r8(sizeof(RTmpl));
    r->t = t;
    r->l = l;
    r->set = set;
    r->n = n;
    r->bufs = put(cur, bufs, n);
}

void Rec::enc_push_constants(VkPipelineLayout l, VkShaderStageFlags st, uint32_t o, uint32_t sz, const void* d) {
    FRONT(vkCmdPushConstants, l, st, o, sz, d);
    void* pl = alloc(r8(sizeof(RConst)) + arr(static_cast<const uint8_t*>(d), sz), play_const);
    auto* r = at<RConst>(pl);
    uint8_t* cur = static_cast<uint8_t*>(pl) + r8(sizeof(RConst));
    r->l = l;
    r->st = st;
    r->o = o;
    r->sz = sz;
    r->d = put(cur, static_cast<const uint8_t*>(d), sz);
}

void Rec::enc_begin_rendering(const VkRenderingInfo* ri) {
    bool chained = ri->pNext != nullptr;
    for (uint32_t i = 0; i < ri->colorAttachmentCount && !chained; ++i) chained = ri->pColorAttachments[i].pNext != nullptr;
    if ((ri->pDepthAttachment && ri->pDepthAttachment->pNext) || (ri->pStencilAttachment && ri->pStencilAttachment->pNext)) chained = true;
    if (chained) {
        sync();
        vkCmdBeginRendering(cb_, ri);
        return;
    }
    FRONT(vkCmdBeginRendering, ri);
    void* pl = alloc(r8(sizeof(RRender)) + arr(ri->pColorAttachments, ri->colorAttachmentCount) + arr(ri->pDepthAttachment, 1) + arr(ri->pStencilAttachment, 1),
                     play_render);
    auto* r = at<RRender>(pl);
    uint8_t* cur = static_cast<uint8_t*>(pl) + r8(sizeof(RRender));
    r->ri = *ri;
    r->ri.pColorAttachments = put(cur, ri->pColorAttachments, ri->colorAttachmentCount);
    r->ri.pDepthAttachment = put(cur, ri->pDepthAttachment, 1);
    r->ri.pStencilAttachment = put(cur, ri->pStencilAttachment, 1);
}

void Rec::enc_barrier2(const VkDependencyInfo* di) {
    bool chained = di->pNext != nullptr;
    for (uint32_t i = 0; i < di->memoryBarrierCount && !chained; ++i) chained = di->pMemoryBarriers[i].pNext != nullptr;
    for (uint32_t i = 0; i < di->bufferMemoryBarrierCount && !chained; ++i) chained = di->pBufferMemoryBarriers[i].pNext != nullptr;
    for (uint32_t i = 0; i < di->imageMemoryBarrierCount && !chained; ++i) chained = di->pImageMemoryBarriers[i].pNext != nullptr;
    if (chained) {
        sync();
        vkCmdPipelineBarrier2(cb_, di);
        return;
    }
    FRONT(vkCmdPipelineBarrier2, di);
    void* pl = alloc(r8(sizeof(RBarrier)) + arr(di->pMemoryBarriers, di->memoryBarrierCount) + arr(di->pBufferMemoryBarriers, di->bufferMemoryBarrierCount) +
                         arr(di->pImageMemoryBarriers, di->imageMemoryBarrierCount),
                     play_barrier);
    auto* r = at<RBarrier>(pl);
    uint8_t* cur = static_cast<uint8_t*>(pl) + r8(sizeof(RBarrier));
    r->di = *di;
    r->di.pMemoryBarriers = put(cur, di->pMemoryBarriers, di->memoryBarrierCount);
    r->di.pBufferMemoryBarriers = put(cur, di->pBufferMemoryBarriers, di->bufferMemoryBarrierCount);
    r->di.pImageMemoryBarriers = put(cur, di->pImageMemoryBarriers, di->imageMemoryBarrierCount);
}

void Rec::enc_clear_attachments(uint32_t na, const VkClearAttachment* a, uint32_t nr, const VkClearRect* rc) {
    FRONT(vkCmdClearAttachments, na, a, nr, rc);
    void* pl = alloc(r8(sizeof(RClearAtt)) + arr(a, na) + arr(rc, nr), play_clear_att);
    auto* r = at<RClearAtt>(pl);
    uint8_t* cur = static_cast<uint8_t*>(pl) + r8(sizeof(RClearAtt));
    r->na = na;
    r->nr = nr;
    r->a = put(cur, a, na);
    r->r = put(cur, rc, nr);
}

void Rec::enc_clear_image(VkImage i, VkImageLayout l, const VkClearColorValue* c, const VkClearDepthStencilValue* ds, uint32_t n, const VkImageSubresourceRange* rg) {
    if (ds) {
        FRONT(vkCmdClearDepthStencilImage, i, l, ds, n, rg);
    } else {
        FRONT(vkCmdClearColorImage, i, l, c, n, rg);
    }
    void* pl = alloc(r8(sizeof(RClearImg)) + arr(rg, n), play_clear_img);
    auto* r = at<RClearImg>(pl);
    uint8_t* cur = static_cast<uint8_t*>(pl) + r8(sizeof(RClearImg));
    std::memset(r, 0, sizeof *r);
    r->i = i;
    r->l = l;
    r->depth = ds != nullptr;
    if (ds) r->ds = *ds;
    else r->c = *c;
    r->n = n;
    r->r = put(cur, rg, n);
}

void Rec::enc_label(const VkDebugUtilsLabelEXT* l) {
    if (l->pNext) {
        sync();
        vkCmdBeginDebugUtilsLabelEXT(cb_, l);
        return;
    }
    FRONT(vkCmdBeginDebugUtilsLabelEXT, l);
    const size_t len = l->pLabelName ? std::strlen(l->pLabelName) + 1 : 0;
    void* pl = alloc(r8(sizeof(RLabel)) + r8(len), play_label);
    auto* r = at<RLabel>(pl);
    uint8_t* cur = static_cast<uint8_t*>(pl) + r8(sizeof(RLabel));
    r->l = *l;
    r->l.pLabelName = put(cur, l->pLabelName, len);
}

void Rec::enc_update_buffer(VkBuffer b, VkDeviceSize o, VkDeviceSize n, const void* d) {
    FRONT(vkCmdUpdateBuffer, b, o, n, d);
    void* pl = alloc(r8(sizeof(RUpdate)) + arr(static_cast<const uint8_t*>(d), static_cast<size_t>(n)), play_update);
    auto* r = at<RUpdate>(pl);
    uint8_t* cur = static_cast<uint8_t*>(pl) + r8(sizeof(RUpdate));
    r->b = b;
    r->o = o;
    r->n = n;
    r->d = put(cur, static_cast<const uint8_t*>(d), static_cast<size_t>(n));
}

void Rec::enc_copy_buffer(VkBuffer s, VkBuffer d, uint32_t n, const VkBufferCopy* rg) {
    FRONT(vkCmdCopyBuffer, s, d, n, rg);
    void* pl = alloc(r8(sizeof(RCopyBuf)) + arr(rg, n), play_copy_buf);
    auto* r = at<RCopyBuf>(pl);
    uint8_t* cur = static_cast<uint8_t*>(pl) + r8(sizeof(RCopyBuf));
    r->s = s;
    r->d = d;
    r->n = n;
    r->r = put(cur, rg, n);
}

}  // namespace nxrt::nvn
