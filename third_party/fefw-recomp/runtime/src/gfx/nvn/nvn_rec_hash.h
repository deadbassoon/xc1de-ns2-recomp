// SPDX-License-Identifier: GPL-3.0-or-later
// [nvn] rec_hash (debug key; issue 0076, step A0 of docs/plans/mt-replay.md): a running hash over every vkCmd* call the replay records
// into one submission's command buffer, so two builds (or two runs) can be compared for "records the same Vulkan stream".
//   full  = function id + every argument, handles canonicalised to their first-seen index within the submission.
//   shape = function id + arguments with handles, buffer offsets and dynamic offsets left out (tolerates ring positions and set reuse).
// Off (the default) nothing is installed: the volk pointers stay the driver's. On, install() replaces the vkCmd* pointers by shims that hash
// the calls made on the render thread into the submission's buffer (and its prologue buffer) and forward them unchanged.
// The serializers are field by field (never sizeof(struct): padding) and are exported so the unit test can check them.
#pragma once
#include <volk.h>

#include <cstdint>
#include <unordered_map>

namespace nxrt::nvn::rechash {

constexpr uint32_t kMaxFn = 96;

class Rec {
public:
    uint64_t full = 0, shape = 0;
    uint32_t calls = 0;
    uint32_t per_fn[kMaxFn] = {};

    void reset();
    void begin(uint32_t fn);                 // a new call: counts it and folds the function id into both hashes
    void v(uint64_t x) { mix(full, x); mix(shape, x); }            // a value both hashes see
    void f(float x);                         // a float, by bit pattern
    void h(uint64_t handle);                 // a handle: full gets its first-seen index, shape only whether it is null
    void o(uint64_t x) { mix(full, x); }     // a buffer offset or dynamic offset: full only
    void str(const char* s);
    static void mix(uint64_t& acc, uint64_t x);

private:
    std::unordered_map<uint64_t, uint32_t> canon_;
};

// Serializers of the calls whose arguments are structures or arrays (r.begin() already done by the caller).
void ser_rendering_info(Rec& r, const VkRenderingInfo* p);
void ser_dependency_info(Rec& r, const VkDependencyInfo* p);
void ser_barrier_legacy(Rec& r, uint32_t nm, const VkMemoryBarrier* m, uint32_t nb, const VkBufferMemoryBarrier* b, uint32_t ni, const VkImageMemoryBarrier* i);
void ser_writes(Rec& r, uint32_t n, const VkWriteDescriptorSet* w);
void ser_buffer_copy(Rec& r, uint32_t n, const VkBufferCopy* p);
void ser_image_subresource_layers(Rec& r, const VkImageSubresourceLayers& s);

// 0 = off. Reads [nvn] rec_hash; when > 0 and not yet installed, swaps the volk vkCmd* pointers. Call right after volkLoadDevice.
void install();
bool on();

// Render thread, around one submission's recording. begin: after vkBeginCommandBuffer (also again after the abort path's re-begin).
void sub_begin(VkCommandBuffer cb, uint64_t serial);
// [nvn] split_draws moved the submission's recording to a fresh command buffer: hash what is played into it as the same submission
void retarget_main(VkCommandBuffer cb);
void sub_end(uint64_t frame);                       // after record(), before vkEndCommandBuffer: logs when due
void pro_begin(VkCommandBuffer pro);                // Frame::prologue opened the prologue buffer
// The data pointer of the next vkCmdPushDescriptorSetWithTemplateKHR (an array of `n` VkDescriptorBufferInfo): the template's layout is
// only known to the pipeline code, so the call site tells the hasher what the data is. No-op when off.
void note_template_buffers(const VkDescriptorBufferInfo* p, uint32_t n);

// ---- [nvn] replay_backend = loopback (issue 0078): in-run equality of the records and what was played ----
// Rec hashes each record at its API by calling the same vkCmd* with front_cb() (the shim hashes into the "front" target and does not call
// the driver); while Rec plays its records (set_playing) the shims also hash the calls into the "played" target. sub_end compares the two per
// submission. set_pending: Rec holds records not played yet; a call into the submission's buffer that is not played by Rec meanwhile is a
// direct site that missed its sync (counted and logged).
VkCommandBuffer front_cb();
bool is_shim(const void* fn);
void set_pending(bool on);
void set_playing(bool on);
struct LoopCheck {
    uint64_t front = 0, played = 0;          // this submission's full hashes so far
    uint32_t front_calls = 0, played_calls = 0;
    uint64_t subs = 0, mismatches = 0;       // since install: submissions compared (with records), and those that differed
    uint64_t unsynced = 0;                   // since install: direct calls made while records were pending
};
LoopCheck loop_check();

}  // namespace nxrt::nvn::rechash
