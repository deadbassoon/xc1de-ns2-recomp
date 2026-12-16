// SPDX-License-Identifier: GPL-3.0-or-later
// Rec: see nvn_rec.h (issue 0078, mt-replay step A1).
#include "nvn_rec.h"

#include <intrin.h>
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <deque>
#include <stdexcept>
#include <string>
#include <thread>

#include "nvn_rec_hash.h"
#include "nxrt/config.h"
#include "nxrt/diag.h"
#include "nxrt/log.h"

namespace nxrt::nvn {

RecMode rec_mode() {
    static const RecMode v = [] {
        std::string s = nxrt::config_get_str("nvn", "replay_backend", "inline");
        for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (s == "loopback") {
            NXLOG_I("nvn.rec", "replay_backend = loopback: the draw path's commands are encoded into records and played at each sync (with [nvn] rec_hash on, "
                               "the records are hashed at the API and compared with what was played, per submission)");
            return RecMode::Loopback;
        }
        if (s == "thread") {
            NXLOG_I("nvn.rec", "replay_backend = thread: the draw path's commands are encoded into records that the back-end thread nvn-vk plays into "
                               "the command buffer (with [nvn] rec_hash on, compared per submission with the records at the API)");
            return RecMode::Thread;
        }
        if (!s.empty() && s != "inline") NXLOG_W("nvn.rec", "replay_backend = %s is not inline, loopback or thread: inline", s.c_str());
        return RecMode::Inline;
    }();
    return v;
}

namespace rec_detail {
bool front_hashable(const void* fn) { return rechash::on() && rechash::is_shim(fn); }
VkCommandBuffer front_cb() { return rechash::front_cb(); }
void note_template(const VkDescriptorBufferInfo* p, uint32_t n) { rechash::note_template_buffers(p, n); }
}  // namespace rec_detail

// ---- [nvn] replay_backend = thread: the back end (issue 0081) ----------------------------------------------------------------
// A single-producer / single-consumer stream of records in chunks. The producer (the render thread, through the Rec that owns the back
// end) writes records into its chunk and publishes: chunk->pub = words of that chunk the consumer may read, then published_ = records
// queued so far (release). When a record does not fit, the producer publishes the chunk's final size, links a free chunk behind it
// (chunk->next, release) and goes on there. The consumer (nvn-vk) plays records until it has played `published_`, following `next`
// when it reaches a chunk's end, and counts the chunks it has left (chunks_done_): the producer recycles them in order. played_ (release)
// is what sync() waits for; once played_ == records queued, the consumer touches no command buffer until the next publish, so the front
// may record directly, end, submit or reset the buffer. The target buffer changes in the stream (a `target` control record at each
// Rec::reset / retarget), so a submission may start while the back end still plays the end of the one before (Rec::end_async, issue
// 0083: its last record ends and submits the buffer on nvn-vk).
namespace {
uint32_t publish_every() {
    static const uint32_t n = static_cast<uint32_t>(std::clamp<int64_t>(nxrt::config_get_int("nvn", "rec_publish", 32), 1, 1 << 20));
    return n;
}
uint32_t spin_count() {   // [nvn] rec_spin: pause iterations before a waiting thread yields its processor (0: yield at once)
    static const uint32_t n = static_cast<uint32_t>(std::clamp<int64_t>(nxrt::config_get_int("nvn", "rec_spin", 4000), 0, 1 << 30));
    return n;
}

struct TChunk {
    std::unique_ptr<uint64_t[]> w;
    size_t cap = 0;
    size_t used = 0;                        // producer
    std::atomic<size_t> pub{0};             // words the consumer may read
    std::atomic<TChunk*> next{nullptr};     // set once the producer has moved on (after the final pub)
};

// Control records (header pad = kControl) run on nvn-vk even after a record threw or inside a dropped range: the command-buffer switch
// at the start of a submission and the end_async player (issue 0083). They are not commands of the buffer.
constexpr uint32_t kControl = 1;
void play_target(VkCommandBuffer, const void*) {}   // recognised by address: the buffer the following records go into
thread_local bool t_backend = false;                 // nvn-vk

class Backend {
public:
    Backend() {
        wr_ = new_chunk(Rec::kChunkWords);
        inflight_.push_back(wr_);
        rd_ = wr_;
        std::thread([this] { run(); }).detach();   // lives as long as the process (blocked in wait() between submissions)
    }

    // ---- producer (render thread) ----
    Rec* owner = nullptr;
    // The start of a record of `words` words (header included), stable until played.
    uint64_t* alloc(size_t words) {
        if (since_pub_ >= publish_every()) publish();   // every record before this one is complete
        if (wr_->used + words > wr_->cap) next_chunk(words);
        uint64_t* p = wr_->w.get() + wr_->used;
        wr_->used += words;
        ++queued_;
        ++since_pub_;
        ++st_records_;
        return p;
    }
    void publish() {
        if (!since_pub_) return;
        wr_->pub.store(wr_->used, std::memory_order_release);
        published_.store(queued_, std::memory_order_seq_cst);
        since_pub_ = 0;
        ++st_publishes_;
        if (!active_.load(std::memory_order_relaxed)) activate(true);
        // The consumer sleeps on published_ between submissions (issue 0083): either it sees this store in its re-check before it
        // blocks, or this load sees its flag and wakes it (both seq_cst). A notify before it blocks is not lost: the wait compares first.
        if (sleeping_.load(std::memory_order_seq_cst)) published_.notify_one();
    }
    // Publishes, then waits until the back end has played everything. Counts one sync. A record that threw while it played (the back
    // end skips the rest up to here) throws on the front, where the submission's catch drops it (`rethrow`), or is logged (end / drop).
    void wait(bool rethrow = true) {
        publish();
        wait_played();
        if (fault_.load(std::memory_order_acquire)) {
            fault_.store(false, std::memory_order_relaxed);
            if (rethrow) throw std::runtime_error("nvn-vk: a record threw while it played");
            NXLOG_E("nvn.rec", "nvn-vk: a record threw while it played; the records after it up to this sync were skipped");
        }
    }
    // The abort path: the queued records from `from` on that have not played yet are skipped (they may name objects the unwind destroyed),
    // then waits. Records before `from` (earlier submissions, end_async) still play. A consumer that reads the old bound with the new start
    // skips nothing it should play: the old range was played or skipped before the old drop's wait returned.
    void discard(uint64_t from) {
        discard_from_.store(from, std::memory_order_relaxed);
        discard_to_.store(queued_, std::memory_order_release);
        wait(false);
    }
    uint64_t queued() const { return queued_; }
    // Publishes, then waits until the first n records have played (not counted as a sync).
    void wait_until(uint64_t n) {
        publish();
        for (uint32_t i = 0; played_.load(std::memory_order_acquire) < n; ++i) {
            if (i < spin_count()) _mm_pause();
            else SwitchToThread();
        }
    }
    // A control record of `words` words (header included): its payload.
    uint64_t* control(rec_detail::PlayFn play, size_t words) {
        uint64_t* p = alloc(words);
        auto* h = reinterpret_cast<rec_detail::Hdr*>(p);
        h->play = play;
        h->words = static_cast<uint32_t>(words);
        h->pad = kControl;
        return p + 2;
    }
    // The records queued from here on go into cb (a control record: the back end may still be playing an earlier submission's tail).
    void target(VkCommandBuffer cb) { std::memcpy(control(play_target, 3), &cb, sizeof cb); }
    // The record just queued is a submission's end_async player: drain_submits() waits for it.
    void mark_submit() {
        submit_mark_.store(queued_, std::memory_order_release);
        ++st_async_;
    }
    // Any thread: waits until every end_async player queued so far has run.
    void drain_submits() {
        const uint64_t m = submit_mark_.load(std::memory_order_acquire);
        for (uint32_t i = 0; played_.load(std::memory_order_acquire) < m; ++i) {
            if (i < spin_count()) _mm_pause();
            else SwitchToThread();
        }
    }
    bool take_fault() { return fault_.exchange(false, std::memory_order_acq_rel); }

private:
    void wait_played() {
        ++st_syncs_;
        if (played_.load(std::memory_order_acquire) >= queued_) return;
        ++st_waits_;
        const uint64_t t0 = __rdtsc();
        const uint32_t spin = spin_count();
        for (uint32_t i = 0; played_.load(std::memory_order_acquire) < queued_; ++i) {
            if (i < spin) _mm_pause();
            else SwitchToThread();
        }
        st_wait_cyc_ += __rdtsc() - t0;
    }

public:
    // On: the consumer spins (then yields) when it has caught up; off (between submissions): it sleeps until the next publish.
    void activate(bool on) { active_.store(on ? 1u : 0u, std::memory_order_release); }
    RecStats stats() const {
        RecStats s;
        s.syncs = st_syncs_;
        s.sync_waits = st_waits_;
        s.sync_wait_cyc = st_wait_cyc_;
        s.records = st_records_;
        s.publishes = st_publishes_;
        s.busy_cyc = busy_cyc_.load(std::memory_order_relaxed);
        s.async_ends = st_async_;
        return s;
    }

private:
    TChunk* new_chunk(size_t words) {
        all_.push_back(std::make_unique<TChunk>());
        TChunk* c = all_.back().get();
        c->cap = std::max(Rec::kChunkWords, words);
        c->w = std::make_unique<uint64_t[]>(c->cap);
        return c;
    }
    void next_chunk(size_t words) {
        const uint64_t done = chunks_done_.load(std::memory_order_acquire);
        while (retired_ < done) {
            free_.push_back(inflight_.front());
            inflight_.pop_front();
            ++retired_;
        }
        TChunk* c = nullptr;
        for (size_t i = 0; i < free_.size(); ++i) {
            if (free_[i]->cap >= words) {
                c = free_[i];
                free_.erase(free_.begin() + static_cast<std::ptrdiff_t>(i));
                break;
            }
        }
        if (!c) c = new_chunk(words);
        c->used = 0;
        c->pub.store(0, std::memory_order_relaxed);
        c->next.store(nullptr, std::memory_order_relaxed);
        wr_->pub.store(wr_->used, std::memory_order_release);
        wr_->next.store(c, std::memory_order_release);   // publishes c's reset too
        inflight_.push_back(c);
        wr_ = c;
    }

    // ---- consumer (nvn-vk) ----
    void run() {
        t_backend = true;
        log_set_thread_name("nvn-vk");
        diag_register_thread("nvn-vk", nullptr);
        rechash::set_playing(true);   // [nvn] rec_hash: every call this thread makes is a played record
        uint64_t played = 0;
        const uint32_t spin = spin_count();
        uint32_t idle_n = 0;
        for (;;) {
            const uint64_t pub = published_.load(std::memory_order_acquire);
            if (played == pub) {
                if (!active_.load(std::memory_order_acquire)) {
                    // Between submissions: sleep until the next publish. It used to sleep on active_ (0 -> 1 at the next submission), which
                    // could miss a whole submission (1 then 0 again) between its check and its wait, and end_async now deactivates with
                    // records still unplayed: sleeping on published_ itself loses neither.
                    sleeping_.store(true, std::memory_order_seq_cst);
                    if (published_.load(std::memory_order_seq_cst) == pub) published_.wait(pub, std::memory_order_acquire);
                    sleeping_.store(false, std::memory_order_relaxed);
                    idle_n = 0;
                } else if (idle_n++ < spin) {
                    _mm_pause();
                } else {
                    SwitchToThread();
                }
                continue;
            }
            idle_n = 0;
            const uint64_t t0 = __rdtsc();
            while (played < pub) {
                const size_t end = rd_->pub.load(std::memory_order_acquire);
                if (rpos_ < end) {
                    const uint64_t* p = rd_->w.get() + rpos_;
                    const auto* h = reinterpret_cast<const rec_detail::Hdr*>(p);
                    if (h->pad == kControl) {
                        if (h->play == &play_target) {
                            std::memcpy(&cb_, p + 2, sizeof cb_);
                        } else {
                            try {
                                h->play(cb_, p + 2);
                            } catch (...) {
                                NXLOG_E("nvn.rec", "nvn-vk: a control record threw");
                            }
                        }
                    } else if (!dropped(played) && !fault_.load(std::memory_order_relaxed)) {
                        try {
                            h->play(cb_, p + 2);
                        } catch (...) {   // reported by the front's next wait; this thread must not end the process
                            fault_.store(true, std::memory_order_release);
                        }
                    }
                    rpos_ += h->words;
                    ++played;
                    continue;
                }
                TChunk* n = rd_->next.load(std::memory_order_acquire);
                if (!n) {   // cannot happen: a published record past this chunk's end means the producer linked the next one first
                    _mm_pause();
                    continue;
                }
                rd_ = n;
                rpos_ = 0;
                chunks_done_.fetch_add(1, std::memory_order_release);
            }
            played_.store(played, std::memory_order_release);
            busy_cyc_.fetch_add(__rdtsc() - t0, std::memory_order_relaxed);
        }
    }

    // producer only
    TChunk* wr_ = nullptr;
    std::deque<TChunk*> inflight_;          // chunks the consumer may still read, oldest first (wr_ last)
    std::vector<TChunk*> free_;
    std::vector<std::unique_ptr<TChunk>> all_;
    uint64_t retired_ = 0, queued_ = 0;
    uint32_t since_pub_ = 0;
    uint64_t st_syncs_ = 0, st_waits_ = 0, st_wait_cyc_ = 0, st_records_ = 0, st_publishes_ = 0, st_async_ = 0;
    // consumer only
    TChunk* rd_ = nullptr;
    size_t rpos_ = 0;
    VkCommandBuffer cb_ = VK_NULL_HANDLE;   // the buffer records go into (target records)
    // shared, each on its own cache line
    alignas(64) std::atomic<uint64_t> published_{0};
    alignas(64) std::atomic<uint64_t> played_{0};
    alignas(64) std::atomic<uint64_t> chunks_done_{0};
    std::atomic<uint64_t> busy_cyc_{0};
    alignas(64) std::atomic<uint64_t> submit_mark_{0};   // queued_ after the last end_async player
    std::atomic<uint32_t> active_{0};
    std::atomic<bool> sleeping_{false};      // the consumer is about to block on published_ (or does)
    std::atomic<uint64_t> discard_to_{0};     // records in [discard_from_, discard_to_) are skipped (drop)
    std::atomic<uint64_t> discard_from_{0};
    bool dropped(uint64_t i) const {
        const uint64_t to = discard_to_.load(std::memory_order_acquire);
        return i < to && i >= discard_from_.load(std::memory_order_relaxed);
    }
    std::atomic<bool> fault_{false};        // a record threw: skip until the front's wait reports it
};

Backend* g_backend = nullptr;   // render thread creates it at the first thread-mode reset
Backend& backend() {
    if (!g_backend) g_backend = new Backend();   // never destroyed: its thread runs until the process ends
    return *g_backend;
}
}  // namespace

RecStats rec_stats() { return g_backend ? g_backend->stats() : RecStats{}; }

namespace {
struct SyncSite { const char* file = nullptr; uint32_t line = 0; uint64_t n = 0; };
SyncSite g_sites[128];
uint64_t g_sites_other = 0;   // the table was full
}  // namespace

void rec_note_sync(const char* file, uint32_t line) {
    size_t h = (reinterpret_cast<uintptr_t>(file) >> 3) * 31u + line;
    for (size_t k = 0; k < 128; ++k) {
        SyncSite& s = g_sites[(h + k) & 127];
        if (s.file == file && s.line == line) { ++s.n; return; }
        if (!s.file) { s.file = file; s.line = line; s.n = 1; return; }
    }
    ++g_sites_other;
}

std::string rec_sync_sites(double frames, int top) {
    std::vector<const SyncSite*> v;
    for (const SyncSite& s : g_sites)
        if (s.file && s.n) v.push_back(&s);
    std::sort(v.begin(), v.end(), [](const SyncSite* a, const SyncSite* b) { return a->n > b->n; });
    std::string out;
    char b[160];
    for (int i = 0; i < top && i < static_cast<int>(v.size()); ++i) {
        const char* f = v[i]->file;
        for (const char* p = f; *p; ++p)
            if (*p == '/' || *p == '\\') f = p + 1;
        std::snprintf(b, sizeof b, "%s%s:%u %.1f", out.empty() ? "" : ", ", f, v[i]->line, static_cast<double>(v[i]->n) / frames);
        out += b;
    }
    if (g_sites_other) {
        std::snprintf(b, sizeof b, ", (table full) %.1f", static_cast<double>(g_sites_other) / frames);
        out += b;
    }
    for (SyncSite& s : g_sites) s.n = 0;
    g_sites_other = 0;
    return out;
}

void rec_sync_active() {
    if (!g_backend) return;
    if (g_backend->owner) g_backend->owner->sync();
    g_backend->wait_until(g_backend->queued());   // and what earlier submissions left (end_async)
}

void rec_drain_submits() {
    if (g_backend && !t_backend) g_backend->drain_submits();
}

bool rec_take_fault() { return g_backend && g_backend->take_fault(); }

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

Rec::~Rec() {
    if (thr_) end();
    if (g_backend && g_backend->owner == this) g_backend->owner = nullptr;
}

void Rec::reset(VkCommandBuffer cb, RecMode mode) {
    if (thr_) drop();   // the back end is done with the old buffer
    if (mode != RecMode::Thread && g_backend && g_backend->owner == this) {
        g_backend->activate(false);
        g_backend->owner = nullptr;
    }
    if (mode == RecMode::Thread) {
        Backend& b = backend();
        if (b.owner && b.owner != this) {   // one Rec at a time records through the back end
            NXLOG_W("nvn.rec", "replay_backend = thread: a second Rec took the back end over (the first is synced)");
            b.owner->sync();
            b.owner->thr_ = false;
            b.owner->loop_ = false;
        }
        b.owner = this;
        b.target(cb);
        start_ = b.queued();
        b.activate(true);
    }
    cb_ = cb;
    thr_ = mode == RecMode::Thread;
    loop_ = mode != RecMode::Inline;
    hash_ = loop_ && rechash::on();
    note_ = !loop_ && rechash::on();
    for (size_t i = 0; i <= chunk_ && i < chunks_.size(); ++i) chunks_[i].used = 0;
    chunk_ = 0;
    pending_ = 0;
    if (loop_) rechash::set_pending(false);
}

void Rec::drop() {
    if (thr_) {   // what has not played is skipped; returns once the back end no longer uses the buffer the caller discards
        backend().discard(start_);   // earlier submissions' records (end_async) still play: only this one's are skipped
        played_ += pending_;
    }
    for (size_t i = 0; i <= chunk_ && i < chunks_.size(); ++i) chunks_[i].used = 0;
    chunk_ = 0;
    pending_ = 0;
    if (loop_) rechash::set_pending(false);
}

void Rec::end() {
    if (!thr_) return;
    backend().wait(false);   // after the last sync in the submission's try: a fault here is logged, not thrown
    rechash::set_pending(false);
    played_ += pending_;
    pending_ = 0;
    backend().activate(false);
}

void Rec::end_async(rec_detail::PlayFn play, const void* payload, size_t bytes) {
    if (!thr_) {   // not reached (the caller checks threaded()); inline: run it here
        play(cb_, payload);
        return;
    }
    Backend& b = backend();
    std::memcpy(b.control(play, 2 + words_of(bytes)), payload, bytes);
    b.mark_submit();
    b.publish();
    b.activate(false);   // the back end plays what is queued, then sleeps until the next submission starts
    rechash::set_pending(false);
    played_ += pending_;
    pending_ = 0;
    if (b.owner == this) b.owner = nullptr;
    thr_ = false;
    loop_ = false;
}

void Rec::retarget(VkCommandBuffer cb) {
    if (thr_) {
        sync();
        backend().target(cb);
    }
    cb_ = cb;
}

void Rec::publish() {
    if (thr_) backend().publish();
}

void* Rec::alloc(size_t bytes, rec_detail::PlayFn play) {
    const size_t words = 2 + words_of(bytes);
    if (thr_) {
        uint64_t* p = backend().alloc(words);
        auto* h = reinterpret_cast<rec_detail::Hdr*>(p);
        h->play = play;
        h->words = static_cast<uint32_t>(words);
        h->pad = 0;
        if (!pending_++) rechash::set_pending(true);
        return p + 2;
    }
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
    if (thr_) {
        backend().wait();
        rechash::set_pending(false);
        played_ += pending_;
        pending_ = 0;
        return;
    }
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

struct RViewport1 { uint32_t f, n; const VkViewport* p; };
void play_viewport1(VkCommandBuffer cb, const void* p) { vkCmdSetViewport(cb, of<RViewport1>(p).f, of<RViewport1>(p).n, of<RViewport1>(p).p); }
struct RScissor1 { uint32_t f, n; const VkRect2D* p; };
void play_scissor1(VkCommandBuffer cb, const void* p) { vkCmdSetScissor(cb, of<RScissor1>(p).f, of<RScissor1>(p).n, of<RScissor1>(p).p); }

struct RBic { int to_buffer; VkImage i; VkImageLayout l; VkBuffer b; uint32_t n; const VkBufferImageCopy* r; };
void play_bic(VkCommandBuffer cb, const void* p) {
    const RBic& r = of<RBic>(p);
    if (r.to_buffer) vkCmdCopyImageToBuffer(cb, r.i, r.l, r.b, r.n, r.r);
    else vkCmdCopyBufferToImage(cb, r.b, r.i, r.l, r.n, r.r);
}

struct RCopyImg { VkImage s; VkImageLayout sl; VkImage d; VkImageLayout dl; uint32_t n; VkFilter f; const VkImageCopy* c; const VkImageBlit* b; };
void play_copy_img(VkCommandBuffer cb, const void* p) {
    const RCopyImg& r = of<RCopyImg>(p);
    if (r.b) vkCmdBlitImage(cb, r.s, r.sl, r.d, r.dl, r.n, r.b, r.f);
    else vkCmdCopyImage(cb, r.s, r.sl, r.d, r.dl, r.n, r.c);
}

struct RBarrier1 {
    VkPipelineStageFlags ss, ds;
    VkDependencyFlags fl;
    uint32_t nm, nb, ni;
    const VkMemoryBarrier* m;
    const VkBufferMemoryBarrier* b;
    const VkImageMemoryBarrier* i;
};
void play_barrier1(VkCommandBuffer cb, const void* p) {
    const RBarrier1& r = of<RBarrier1>(p);
    vkCmdPipelineBarrier(cb, r.ss, r.ds, r.fl, r.nm, r.m, r.nb, r.b, r.ni, r.i);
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

void Rec::enc_tmpl(VkDescriptorUpdateTemplate t, VkPipelineLayout l, uint32_t set, const VkDescriptorBufferInfo* bufs, uint32_t n) {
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

void Rec::enc_viewport1(uint32_t f, uint32_t n, const VkViewport* p) {
    FRONT(vkCmdSetViewport, f, n, p);
    void* pl = alloc(r8(sizeof(RViewport1)) + arr(p, n), play_viewport1);
    auto* r = at<RViewport1>(pl);
    uint8_t* cur = static_cast<uint8_t*>(pl) + r8(sizeof(RViewport1));
    r->f = f;
    r->n = n;
    r->p = put(cur, p, n);
}

void Rec::enc_scissor1(uint32_t f, uint32_t n, const VkRect2D* p) {
    FRONT(vkCmdSetScissor, f, n, p);
    void* pl = alloc(r8(sizeof(RScissor1)) + arr(p, n), play_scissor1);
    auto* r = at<RScissor1>(pl);
    uint8_t* cur = static_cast<uint8_t*>(pl) + r8(sizeof(RScissor1));
    r->f = f;
    r->n = n;
    r->p = put(cur, p, n);
}

void Rec::enc_bic(int to_buffer, VkImage i, VkImageLayout l, VkBuffer b, uint32_t n, const VkBufferImageCopy* rg) {
    if (to_buffer) {
        FRONT(vkCmdCopyImageToBuffer, i, l, b, n, rg);
    } else {
        FRONT(vkCmdCopyBufferToImage, b, i, l, n, rg);
    }
    void* pl = alloc(r8(sizeof(RBic)) + arr(rg, n), play_bic);
    auto* r = at<RBic>(pl);
    uint8_t* cur = static_cast<uint8_t*>(pl) + r8(sizeof(RBic));
    r->to_buffer = to_buffer;
    r->i = i;
    r->l = l;
    r->b = b;
    r->n = n;
    r->r = put(cur, rg, n);
}

void Rec::enc_copy_image(VkImage s, VkImageLayout sl, VkImage d, VkImageLayout dl, uint32_t n, const VkImageCopy* c, const VkImageBlit* b, VkFilter f) {
    if (b) {
        FRONT(vkCmdBlitImage, s, sl, d, dl, n, b, f);
    } else {
        FRONT(vkCmdCopyImage, s, sl, d, dl, n, c);
    }
    void* pl = alloc(r8(sizeof(RCopyImg)) + (b ? arr(b, n) : arr(c, n)), play_copy_img);
    auto* r = at<RCopyImg>(pl);
    uint8_t* cur = static_cast<uint8_t*>(pl) + r8(sizeof(RCopyImg));
    r->s = s;
    r->sl = sl;
    r->d = d;
    r->dl = dl;
    r->n = n;
    r->f = f;
    r->c = b ? nullptr : put(cur, c, n);
    r->b = b ? put(cur, b, n) : nullptr;
}

void Rec::enc_barrier1(VkPipelineStageFlags ss, VkPipelineStageFlags ds, VkDependencyFlags fl, uint32_t nm, const VkMemoryBarrier* m, uint32_t nb,
                       const VkBufferMemoryBarrier* b, uint32_t ni, const VkImageMemoryBarrier* i) {
    bool chained = false;
    for (uint32_t k = 0; k < nm && !chained; ++k) chained = m[k].pNext != nullptr;
    for (uint32_t k = 0; k < nb && !chained; ++k) chained = b[k].pNext != nullptr;
    for (uint32_t k = 0; k < ni && !chained; ++k) chained = i[k].pNext != nullptr;
    if (chained) {
        sync();
        vkCmdPipelineBarrier(cb_, ss, ds, fl, nm, m, nb, b, ni, i);
        return;
    }
    FRONT(vkCmdPipelineBarrier, ss, ds, fl, nm, m, nb, b, ni, i);
    void* pl = alloc(r8(sizeof(RBarrier1)) + arr(m, nm) + arr(b, nb) + arr(i, ni), play_barrier1);
    auto* r = at<RBarrier1>(pl);
    uint8_t* cur = static_cast<uint8_t*>(pl) + r8(sizeof(RBarrier1));
    r->ss = ss;
    r->ds = ds;
    r->fl = fl;
    r->nm = nm;
    r->nb = nb;
    r->ni = ni;
    r->m = put(cur, m, nm);
    r->b = put(cur, b, nb);
    r->i = put(cur, i, ni);
}

}  // namespace nxrt::nvn
