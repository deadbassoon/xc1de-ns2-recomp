// SPDX-License-Identifier: GPL-3.0-or-later
// RE notes for this area (addresses, layouts, what is known and open): docs/re/framerate.md
// The main thread's busy waits, made real waits (issue 0053; found by the surveys of issues 0047 and 0054).
//
// XC1 DE NS2's main thread never blocks while it waits. Two loops burn its core (read in the lifted code, build BB7B2F62...):
//
//   1. The job system's "wait until this job is done" (main+0x9b1ba0, called from the frame function main+0x9c7ec0 through
//      main+0x9b4d80, main+0x9b4950 and the limiter's main+0x9b31a0). Per pass it takes the job system's mutex, tests the job
//      (main+0x9b10e0), runs whatever jobs it finds itself (main+0x9b5ee0, which walks every queue under that queue's mutex),
//      and calls nn::os::YieldThread (three call sites, lr main+0x9b1cd4 / 0x9b1d48 / 0x9b1fac). On the console the yield hands
//      the core to a thread of the same priority. Here it is SwitchToThread, which returns at once when no thread is ready on
//      that processor, so the loop polls: ~20 % of main's wall time at 120 fps (0047 leg 2).
//   2. The frame limiter (main+0x979680, device vtable slot +0xe0): `do { elapsed = timer(); } while (elapsed < period x
//      interval x 0.997)` with no wait at all; the period comes from the virtual main+0x98ba00, which the frame-rate feature
//      replaces. At 60 fps that loop is 62 % of main's wall time (0054).
//
// Neither function has a hook site and both are reached by direct calls (the limiter aside), so nothing here needs a re-lift:
//   - [xc1de] job_wait = 1 (2: only in main's long wait for the render job, caller main+0x9b4ddc): wrappers on the sdk's nn::os::YieldThread and nn::os::UnlockMutex (fn_register over the sdk's
//     definitions: every import of main lands in them). Every UnlockMutex whose return address lies in the job system
//     (main+0x9b1000..0x9b6200: posting a job, taking one, the queue walk after a job has ended) counts as an event. A YieldThread
//     from one of the three sites waits (WaitOnAddress on the event counter) when the passes before it saw no event from
//     another thread: nothing was posted and no worker finished anything, so the next pass would find what this one found. The
//     counter value the wait compares is read before the pass, so an event during the pass is never lost. A pass in which the
//     thread ran a job itself counts as an event too (see wrap_yield). Each wait ends after 1 ms at the latest (one pass, then
//     the next wait). If such a timeout is followed by work or by the end of the loop, something happened without an event the
//     wrappers see: the thread then polls as the game does for kPenaltyPasses passes, doubling while it keeps happening.
//   - [xc1de] limiter_wait = N (microseconds, 0 = off): the period hook (framerate.cpp) calls limiter_poll from inside the
//     limiter loop; the loop's elapsed time is in v8 (callee-saved; the loop sets it from the timer before both period call sites, lr 0x97972c and 0x9797b0, checked in the lift). Armed only with [xc1de] fps > 60. While the deadline is
//     more than N us away the thread sleeps until N us before it; the game's own compare still ends the loop.
//   - [xc1de] main_probe = <frames> (debug key): one `xc1de.spin` line every <frames> frames with main's frame split into
//     job waits (per caller of main+0x9b1ba0), the limiter's job and its spin, and the rest; and what main did between the end
//     of a render job and the start of the next (issue 0054, probe A). The render job (main+0x9c7e40) is a direct call from the
//     worker loop, so its start and end are taken from the worker's own sleeps: wrappers on nn::os::WaitEvent and
//     TimedWaitEvent (the workers' sleep, main+0x7c0310) treat more than 2.5 ms between two sleeps of a thread as a render job.
#include "features/main_spin.h"

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <string>
#include <thread>

#include "features/framerate.h"
#include "nxrt/config.h"
#include "nxrt/dispatch.h"
#include "nxrt/kernel.h"
#include "nxrt/log.h"
#include "nxrt/nxmodule.h"

#pragma comment(lib, "synchronization.lib")

namespace xc1de_main_spin {
namespace {

constexpr const char* kCh = "xc1de.spin";
constexpr const char* kYieldName = "_ZN2nn2os11YieldThreadEv";
constexpr const char* kUnlockName = "_ZN2nn2os11UnlockMutexEPNS0_9MutexTypeE";
constexpr const char* kWaitEventName = "_ZN2nn2os9WaitEventEPNS0_9EventTypeE";   // a job worker's sleep (main+0x7c0310)
constexpr const char* kTimedWaitEventName = "_ZN2nn2os14TimedWaitEventEPNS0_9EventTypeENS_8TimeSpanE";
constexpr uint64_t kLimiter = 0x979680;
constexpr uint64_t kJobLo = 0x9b1000, kJobSpan = 0x9b6200 - 0x9b1000;   // return addresses inside the job system
constexpr uint32_t kQuietPasses = 2;      // passes without a foreign event before the first wait of a stretch
constexpr uint32_t kPenaltyPasses = 256;  // passes polled as the game does after a wait missed something; doubles up to kPenaltyMax
constexpr uint32_t kPenaltyMax = 1u << 16;
// The wait loop's own mutex traffic is not an event: each pass of main+0x9b1ba0 locks the job mutex to test its job (the test,
// main+0x9b10e0..0x9b1340, and the loop body, main+0x9b1ba0..0x9b2090, hold the unlocks). Counting those would make every polling thread
// wake the others after each pass. What stays: unlocks of the posting, taking and job-end code (main+0x9b5ee0's queue walk and the rest).
inline bool own_test_unlock(uint64_t lr) { return (lr - 0x9b10e0 < 0x9b1340 - 0x9b10e0) || (lr - 0x9b1ba0 < 0x9b2090 - 0x9b1ba0); }
constexpr uint64_t kLongCaller = 0x9b4ddc;     // main+0x9b4d80's first wait: main waits here for the render job (6 of 8.6 ms at 120 fps)
constexpr uint64_t kHelpSite = 0x9b1d48;       // the yield of the wait that runs jobs itself (the worker object is in x21)
constexpr uint64_t kWorkerJobStamp = 464;      // worker: the time its last job ended (main+0x9b60d0: x0 = worker + 464, main+0x970720)
constexpr uint64_t kTimerPtr = 0xbe6000 + 888; // -> the global holding the game's timer object (main+0x970720); state at +76

uint64_t g_main = 0;
nxrt::GuestFn g_orig_yield = nullptr, g_orig_unlock = nullptr, g_orig_limiter = nullptr, g_orig_wait_event = nullptr, g_orig_timed_wait_event = nullptr;
std::atomic<int> g_job_wait{0};   // 0 off, 1 every wait, 2 only the long wait (kLongCaller)
std::atomic<int64_t> g_limiter_margin_us{0};
int64_t g_probe_frames = 0;

alignas(64) std::atomic<uint32_t> g_events{0};    // job-system events of every thread
alignas(64) std::atomic<uint32_t> g_waiters{0};
std::atomic<uint32_t> g_frame{0};                 // main's frames (limiter calls)
thread_local uint32_t tl_own_events = 0;          // the events this thread made itself

inline bool yield_site(uint64_t lr) { return lr == 0x9b1cd4 || lr == 0x9b1d48 || lr == 0x9b1fac; }

inline uint64_t qpc() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return static_cast<uint64_t>(t.QuadPart);
}
double qpc_ms(uint64_t ticks) {
    static const double per = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return 1000.0 / static_cast<double>(f.QuadPart);
    }();
    return static_cast<double>(ticks) * per;
}

// ---- probe ([xc1de] main_probe) ----------------------------------------------------------------------------------------------
enum : int { kOther = 0, kLimJob = 1, kLimSpin = 2, kWait0 = 3 };
constexpr int kCallers = 8, kPhases = kWait0 + kCallers;
thread_local bool tl_main = false;
std::atomic<uint64_t> g_cum[kPhases];          // main's time per phase, QPC ticks (written by main only)
std::atomic<int> g_cur{kOther};                // main's phase now
struct MainProbe {
    uint64_t last = 0, frames = 0, last_log = 0, log_frames = 0;
    uint64_t caller[kCallers] = {};
    int ncallers = 0;
    uint64_t passes[kCallers] = {}, waits[kCallers] = {}, timeouts[kCallers] = {}, missed[kCallers] = {};
    uint64_t slept_job = 0, slept_lim = 0, lim_iters = 0;
    uint64_t was_cum[kPhases] = {};
} g_mp;                                        // main only
std::atomic<uint64_t> g_other_passes{0}, g_other_waits{0}, g_other_timeouts{0}, g_other_missed{0};   // the yield sites on other threads
// The render worker's side: the gap between two render jobs and what main did in it.
std::atomic<uint64_t> g_gap_n{0}, g_gap_sum{0}, g_gap_max{0}, g_gap_phase[kPhases], g_at_done[kPhases], g_at_start[kPhases];

void main_event(int phase) {
    const uint64_t now = qpc();
    const int cur = g_cur.load(std::memory_order_relaxed);
    if (g_mp.last) {
        const bool same = phase == cur || (cur == kLimJob && phase == kLimSpin) || (cur == kLimSpin && phase == kOther);
        g_cum[same ? cur : kOther].fetch_add(now - g_mp.last, std::memory_order_relaxed);
    }
    g_mp.last = now;
    g_cur.store(phase, std::memory_order_relaxed);
}

int caller_slot(::Ctx* c) {
    // The yield is called by main+0x9b1ba0, whose frame record is at x29: [x29 + 8] is the return address into its caller.
    const uint64_t lr = *reinterpret_cast<const uint64_t*>(c->x[29] + 8) - g_main;
    for (int i = 0; i < g_mp.ncallers; i++)
        if (g_mp.caller[i] == lr) return i;
    if (g_mp.ncallers < kCallers - 1) {
        g_mp.caller[g_mp.ncallers] = lr;
        return g_mp.ncallers++;
    }
    return kCallers - 1;   // the rest share the last slot
}

void probe_log() {
    MainProbe& p = g_mp;
    const uint64_t now = qpc();
    const uint64_t n = p.frames - p.log_frames;
    if (!n || !p.last_log) {
        p.last_log = now;
        p.log_frames = p.frames;
        return;
    }
    const double per = 1.0 / static_cast<double>(n);
    uint64_t d[kPhases];
    for (int i = 0; i < kPhases; i++) {
        const uint64_t v = g_cum[i].load(std::memory_order_relaxed);
        d[i] = v - p.was_cum[i];
        p.was_cum[i] = v;
    }
    std::string s;
    char b[256];
    snprintf(b, sizeof b, "main, %llu frames of %.2f ms: other %.2f, limiter job %.2f, limiter spin %.2f (%.1f rounds)",
             static_cast<unsigned long long>(n), qpc_ms(now - p.last_log) * per, qpc_ms(d[kOther]) * per, qpc_ms(d[kLimJob]) * per,
             qpc_ms(d[kLimSpin]) * per, static_cast<double>(p.lim_iters) * per);
    s += b;
    for (int i = 0; i < p.ncallers || (i == kCallers - 1 && p.passes[i]); i++) {
        snprintf(b, sizeof b, ", wait@%llx %.2f (%.1f passes, %.2f waits, %.3f timeouts, %.3f missed)",
                 static_cast<unsigned long long>(p.caller[i]), qpc_ms(d[kWait0 + i]) * per, static_cast<double>(p.passes[i]) * per,
                 static_cast<double>(p.waits[i]) * per, static_cast<double>(p.timeouts[i]) * per, static_cast<double>(p.missed[i]) * per);
        s += b;
        p.passes[i] = p.waits[i] = p.timeouts[i] = p.missed[i] = 0;
    }
    snprintf(b, sizeof b, "; asleep: job waits %.2f, limiter %.2f ms; other threads at the yield sites: %.1f passes, %.2f waits, %.3f timeouts, %.3f missed",
             qpc_ms(p.slept_job) * per, qpc_ms(p.slept_lim) * per, static_cast<double>(g_other_passes.exchange(0)) * per,
             static_cast<double>(g_other_waits.exchange(0)) * per, static_cast<double>(g_other_timeouts.exchange(0)) * per,
             static_cast<double>(g_other_missed.exchange(0)) * per);
    s += b;
    NXLOG_I(kCh, "%s", s.c_str());
    p.slept_job = p.slept_lim = p.lim_iters = 0;
    p.last_log = now;
    p.log_frames = p.frames;

    const uint64_t gn = g_gap_n.exchange(0);
    if (!gn) return;
    const double gper = 1.0 / static_cast<double>(gn);
    const uint64_t gsum = g_gap_sum.exchange(0);
    uint64_t known = 0;
    s.clear();
    static const char* const kNames[] = {"other", "limiter job", "limiter spin"};
    std::string at_done, at_start;
    for (int i = 0; i < kPhases; i++) {
        const uint64_t gp = g_gap_phase[i].exchange(0), ad = g_at_done[i].exchange(0), as = g_at_start[i].exchange(0);
        if (i != kOther) known += gp;
        char name[32];
        if (i < kWait0) snprintf(name, sizeof name, "%s", kNames[i]);
        else snprintf(name, sizeof name, "wait@%llx", static_cast<unsigned long long>(p.caller[i - kWait0]));
        if (i != kOther && gp) {
            snprintf(b, sizeof b, ", %s %.2f", name, qpc_ms(gp) * gper);
            s += b;
        }
        if (ad) {
            snprintf(b, sizeof b, " %s %.0f%%", name, 100.0 * static_cast<double>(ad) * gper);
            at_done += b;
        }
        if (as) {
            snprintf(b, sizeof b, " %s %.0f%%", name, 100.0 * static_cast<double>(as) * gper);
            at_start += b;
        }
    }
    NXLOG_I(kCh, "render gap (end of a render job to the start of the next), %llu gaps: mean %.2f ms, max %.2f; main in it: other %.2f%s; "
            "main's phase at the end of the job:%s; at the start of the next:%s",
            static_cast<unsigned long long>(gn), qpc_ms(gsum) * gper, qpc_ms(g_gap_max.exchange(0)),
            qpc_ms(gsum > known ? gsum - known : 0) * gper, s.c_str(), at_done.c_str(), at_start.c_str());
}


// ---- probe B ([xc1de] pass_probe, issue 0077): the worker update passes A/B/C (main+0x9b42a0 / 0x9b4320 / 0x9b4400) ----------------
// Each pass is one pinned entry per worker (x0 = worker index): the entry walks that worker's update list ([G+456+i*64] = the sentinel node,
// node +0 next, +16 the object; G = [main+0xbfb4a8]); pass C resumes at [G+832+i*8]. Per call: the thread, start and duration; per frame
// (read by main in the limiter wrapper, after it has waited for every entry) the start latency against the first entry of the pass to
// start, and the objects per vtable on the list (pass A: whole list, pass C: from the stop point).
constexpr uint64_t kPassFn[3] = {0x9b42a0, 0x9b4320, 0x9b4400};
constexpr uint64_t kGlobalG = 0xbfb4a8;
constexpr int kMaxW = 8, kMaxVt = 8;
int64_t g_pass_frames = 0;
nxrt::GuestFn g_orig_pass[3] = {};
struct PassSlot {
    uint64_t start = 0, end = 0;
    uint32_t tid = 0;
    bool by_main = false, valid = false;
    int nv = 0;
    uint64_t vt[kMaxVt] = {};
    uint32_t cnt[kMaxVt] = {};
};
PassSlot g_slot[3][kMaxW];
struct PassAcc {
    uint64_t calls = 0, dur = 0, dur_max = 0, lat = 0, lat_max = 0, by_main = 0, last_tid = 0;
    int nv = 0;
    uint64_t vt[16] = {};
    uint64_t cnt[16] = {};
} g_acc[3][kMaxW];
uint64_t g_pass_frames_seen = 0, g_pass_last_log = 0;

template <int P>
void wrap_pass(::Ctx* c) {
    const uint64_t i = c->x[0];
    PassSlot* sl = i < kMaxW ? &g_slot[P][i] : nullptr;
    if (sl) {
        sl->nv = 0;
        if (P != 1) {
            const uint64_t G = *reinterpret_cast<const uint64_t*>(g_main + kGlobalG);
            const uint64_t sent = *reinterpret_cast<const uint64_t*>(G + 456 + i * 64);
            uint64_t node = P == 0 ? *reinterpret_cast<const uint64_t*>(sent) : *reinterpret_cast<const uint64_t*>(G + 832 + i * 8);
            for (int n = 0; node && node != sent && n < 8192; n++) {
                const uint64_t obj = *reinterpret_cast<const uint64_t*>(node + 16);
                const uint64_t vt = obj ? *reinterpret_cast<const uint64_t*>(obj) - g_main : 0;
                int k = 0;
                while (k < sl->nv && sl->vt[k] != vt) k++;
                if (k == sl->nv && k < kMaxVt) { sl->vt[k] = vt; sl->cnt[k] = 0; sl->nv++; }
                if (k < sl->nv) sl->cnt[k]++;
                node = *reinterpret_cast<const uint64_t*>(node);
            }
        }
        sl->start = qpc();
    }
    g_orig_pass[P](c);
    if (sl) {
        sl->end = qpc();
        sl->tid = GetCurrentThreadId();
        sl->by_main = tl_main;
        sl->valid = true;
    }
}

void pass_frame() {
    bool any = false;
    for (int p = 0; p < 3; p++) {
        uint64_t first = ~0ull;
        for (int w = 0; w < kMaxW; w++)
            if (g_slot[p][w].valid && g_slot[p][w].start < first) first = g_slot[p][w].start;
        for (int w = 0; w < kMaxW; w++) {
            PassSlot& s = g_slot[p][w];
            if (!s.valid) continue;
            s.valid = false;
            any = true;
            PassAcc& a = g_acc[p][w];
            const uint64_t d = s.end - s.start, l = s.start - first;
            a.calls++; a.dur += d; a.lat += l; a.by_main += s.by_main; a.last_tid = s.tid;
            if (d > a.dur_max) a.dur_max = d;
            if (l > a.lat_max) a.lat_max = l;
            for (int k = 0; k < s.nv; k++) {
                int j = 0;
                while (j < a.nv && a.vt[j] != s.vt[k]) j++;
                if (j == a.nv && j < 16) { a.vt[j] = s.vt[k]; a.cnt[j] = 0; a.nv++; }
                if (j < a.nv) a.cnt[j] += s.cnt[k];
            }
        }
    }
    if (!any) return;
    g_pass_frames_seen++;
    if (g_pass_frames_seen < static_cast<uint64_t>(g_pass_frames)) return;
    static const char* kName[3] = {"A", "B", "C"};
    for (int p = 0; p < 3; p++) {
        std::string s;
        char b[256];
        double tot = 0;
        for (int w = 0; w < kMaxW; w++) {
            PassAcc& a = g_acc[p][w];
            if (!a.calls) continue;
            const double per = 1.0 / static_cast<double>(a.calls), fper = 1.0 / static_cast<double>(g_pass_frames_seen);
            tot += qpc_ms(a.dur) * fper;
            snprintf(b, sizeof b, " | w%d tid %llu%s dur %.3f (max %.3f) lat %.3f (max %.3f)", w, static_cast<unsigned long long>(a.last_tid),
                     a.by_main ? (a.by_main == a.calls ? " MAIN" : " part-main") : "", qpc_ms(a.dur) * per, qpc_ms(a.dur_max), qpc_ms(a.lat) * per, qpc_ms(a.lat_max));
            s += b;
            if (a.nv) {
                s += " objs";
                for (int k = 0; k < a.nv; k++) {
                    snprintf(b, sizeof b, " %llx:%.1f", static_cast<unsigned long long>(a.vt[k]), static_cast<double>(a.cnt[k]) * per);
                    s += b;
                }
            }
            a = PassAcc{};
        }
        if (!s.empty()) NXLOG_I(kCh, "pass %s, %llu frames, sum of worker durations %.3f ms/frame:%s", kName[p], static_cast<unsigned long long>(g_pass_frames_seen), tot, s.c_str());
    }
    g_pass_frames_seen = 0;
}

void wrap_limiter(::Ctx* c) {
    tl_main = true;
    g_frame.fetch_add(1, std::memory_order_relaxed);
    if (g_pass_frames > 0) pass_frame();
    if (g_probe_frames <= 0) {
        g_orig_limiter(c);
        return;
    }
    main_event(kLimJob);
    g_orig_limiter(c);
    main_event(kOther);
    if (++g_mp.frames - g_mp.log_frames >= static_cast<uint64_t>(g_probe_frames) || !g_mp.last_log) probe_log();
}

// A worker's sleep for the next job (nn::os::WaitEvent / TimedWaitEvent). A stretch of more than 2.5 ms between two sleeps of one thread is taken as a render job.
struct Snap {
    uint64_t t = 0, cum[kPhases] = {};
    int phase = 0;
};
thread_local Snap tl_wake, tl_done;
template <nxrt::GuestFn* Orig>
void wrap_worker_sleep(::Ctx* c) {
    Snap& wake = tl_wake;
    Snap& done = tl_done;
    if (!tl_main) {
        const uint64_t now = qpc();
        if (wake.t && qpc_ms(now - wake.t) > 2.5) {
            if (done.t) {
                const uint64_t gap = wake.t - done.t;
                g_gap_n.fetch_add(1, std::memory_order_relaxed);
                g_gap_sum.fetch_add(gap, std::memory_order_relaxed);
                if (gap > g_gap_max.load(std::memory_order_relaxed)) g_gap_max.store(gap, std::memory_order_relaxed);
                for (int i = 0; i < kPhases; i++) g_gap_phase[i].fetch_add(wake.cum[i] - done.cum[i], std::memory_order_relaxed);
                g_at_done[done.phase].fetch_add(1, std::memory_order_relaxed);
                g_at_start[wake.phase].fetch_add(1, std::memory_order_relaxed);
            }
            done.t = now;
            done.phase = g_cur.load(std::memory_order_relaxed);
            for (int i = 0; i < kPhases; i++) done.cum[i] = g_cum[i].load(std::memory_order_relaxed);
        }
    }
    (*Orig)(c);
    if (!tl_main) {
        wake.t = qpc();
        wake.phase = g_cur.load(std::memory_order_relaxed);
        for (int i = 0; i < kPhases; i++) wake.cum[i] = g_cum[i].load(std::memory_order_relaxed);
    }
}

// ---- the job wait ([xc1de] job_wait) -----------------------------------------------------------------------------------------
void wrap_unlock(::Ctx* c) {
    const uint64_t lr = c->x[30] - g_main;
    g_orig_unlock(c);
    if (lr - kJobLo >= kJobSpan || own_test_unlock(lr)) return;
    ++tl_own_events;
    g_events.fetch_add(1, std::memory_order_seq_cst);
    if (g_waiters.load(std::memory_order_seq_cst)) WakeByAddressAll(&g_events);
}

void wrap_yield(::Ctx* c) {
    const uint64_t lr = c->x[30] - g_main;
    if (!yield_site(lr)) {
        g_orig_yield(c);
        return;
    }
    struct State {
        uint32_t seen = 0, seen_own = 0, quiet = 0, penalty = 0, penalty_len = 0, ep_frame = 0;
        uint64_t ep_lr = 0, ep_sp = 0, stamp = 0;
        bool last_timed_out = false;
    };
    thread_local State w;
    const bool probe = g_probe_frames > 0 && tl_main;
    int slot = 0;
    if (probe) {
        slot = caller_slot(c);
        main_event(kWait0 + slot);
        g_mp.passes[slot]++;
    } else if (g_probe_frames > 0) {
        g_other_passes.fetch_add(1, std::memory_order_relaxed);
    }
    bool waited = false, timed_out = false, missed = false;
    const int mode = g_job_wait.load(std::memory_order_relaxed);
    // Mode 2 waits only in the frame's long wait; the short waits (a job main has just posted and needs back at once) poll as
    // the game does. The caller of main+0x9b1ba0 is the return address in its frame record ([x29 + 8], as caller_slot reads it). All three yield sites lie in main+0x9b1ba0, which sets x29 = sp + 16 in its prologue (saved x29/x30 there) and does not touch it until the epilogue; the yield is a host import thunk, so x29 is still the frame's (checked in the lift).
    if (mode == 1 || (mode == 2 && *reinterpret_cast<const uint64_t*>(c->x[29] + 8) - g_main == kLongCaller)) {
        // One stretch of waiting (one call of main+0x9b1ba0) is told from the next by the call site, the stack pointer and, on main,
        // the frame.
        const uint32_t frame = tl_main ? g_frame.load(std::memory_order_relaxed) : 0;
        const bool new_stretch = w.ep_lr != lr || w.ep_sp != c->x[31] || w.ep_frame != frame;
        w.ep_lr = lr;
        w.ep_sp = c->x[31];
        w.ep_frame = frame;
        // The helping site (lr main+0x9b1d48) runs jobs itself between two yields (main+0x9b5ee0 with the worker in x21), and a job
        // may be all that moves things on (a job that posts itself again makes no event of another thread). Every job the worker
        // runs stamps the worker's end-of-job time at [worker + 464] (main+0x9b60dc) while the game's timer runs: a pass that
        // changed the stamp did work, and the thread polls on. Without the timer nothing tells a working pass from an idle one,
        // so the thread does not wait at all.
        bool worked = false, can_tell = true;
        if (lr == kHelpSite) {
            const uint64_t timer = *reinterpret_cast<const uint64_t*>(*reinterpret_cast<const uint64_t*>(g_main + kTimerPtr));
            can_tell = timer && (*reinterpret_cast<const uint32_t*>(timer + 76) & ~1u) == 2;
            const uint64_t stamp = *reinterpret_cast<const uint64_t*>(c->x[21] + kWorkerJobStamp);
            worked = stamp != w.stamp;
            w.stamp = stamp;
        }
        // The last wait ended by its timeout and then the pass found work, or the stretch was over: something happened without an
        // event the wrappers see. Poll as the game does for a while, twice as long each time in a row.
        missed = w.last_timed_out && (new_stretch || worked);
        if (missed) {
            w.penalty_len = w.penalty_len ? (w.penalty_len < kPenaltyMax ? w.penalty_len * 2 : kPenaltyMax) : kPenaltyPasses;
            w.penalty = w.penalty_len;
        }
        w.last_timed_out = false;
        uint32_t g = g_events.load(std::memory_order_seq_cst);
        if (new_stretch || worked || g - w.seen != tl_own_events - w.seen_own) w.quiet = 0;   // this thread or another did something
        else if (w.quiet < kQuietPasses) w.quiet++;
        if (w.penalty) w.penalty--;
        if (can_tell && w.quiet >= kQuietPasses && !w.penalty) {
            const uint64_t t0 = probe ? qpc() : 0;
            g_waiters.fetch_add(1, std::memory_order_seq_cst);
            const BOOL ok = WaitOnAddress(&g_events, &g, sizeof g, 1);
            timed_out = !ok && GetLastError() == ERROR_TIMEOUT;
            g_waiters.fetch_sub(1, std::memory_order_seq_cst);
            waited = true;
            w.last_timed_out = timed_out;
            if (!timed_out) w.penalty_len = 0;
            if (probe) g_mp.slept_job += qpc() - t0;
        }
    }
    // The game's yield follows a wait too: it is main's only system call in this loop, and the runtime's keep-alive pump
    // (play::busy_pump, run before every SVC of the window's thread) answers the messages other threads send to the window. Without
    // it the render thread's SetWindowTitle blocked for good and the game froze at frame 5 (run 20261214-225458).
    g_orig_yield(c);
    w.seen = g_events.load(std::memory_order_seq_cst);
    w.seen_own = tl_own_events;
    if (probe) {
        main_event(kWait0 + slot);
        g_mp.waits[slot] += waited;
        g_mp.timeouts[slot] += timed_out;
        g_mp.missed[slot] += missed;
    } else if (g_probe_frames > 0) {
        if (waited) g_other_waits.fetch_add(1, std::memory_order_relaxed);
        if (timed_out) g_other_timeouts.fetch_add(1, std::memory_order_relaxed);
        if (missed) g_other_missed.fetch_add(1, std::memory_order_relaxed);
    }
}

bool wrap_export(const char* name, nxrt::GuestFn wrap, nxrt::GuestFn* orig) {
    const uint64_t def = nxrt::nxmodule_find_export(name);
    *orig = def ? nxrt::fn_lookup(def) : nullptr;
    if (!*orig) {
        NXLOG_W(kCh, "sdk export %s not found", name);
        return false;
    }
    nxrt::fn_register(def, wrap);
    return true;
}

}  // namespace

void limiter_poll(::Ctx* c, float target_s) {
    const bool probe = g_probe_frames > 0 && tl_main;
    if (probe) {
        main_event(kLimSpin);
        g_mp.lim_iters++;
    }
    const int64_t margin_us = g_limiter_margin_us.load(std::memory_order_relaxed);
    if (margin_us <= 0) return;
    const float elapsed = c->v[8].f[0];
    if (!(elapsed >= 0.0f && elapsed < 0.25f)) return;
    const int64_t ns = static_cast<int64_t>((static_cast<double>(target_s) - static_cast<double>(elapsed)) * 1e9) - margin_us * 1000;
    if (ns < 100000) return;   // the last stretch stays the game's spin
    const uint64_t t0 = probe ? qpc() : 0;
    nxrt::kernel::sleep_ns(ns);
    if (probe) {
        g_mp.slept_lim += qpc() - t0;
        main_event(kLimSpin);
    }
}

void install(uint64_t main_base) {
    const int64_t job_wait = nxrt::config_get_int("xc1de", "job_wait", 0);
    const int64_t margin_us = nxrt::config_get_int("xc1de", "limiter_wait", 0);
    const int64_t probe = nxrt::config_get_int("xc1de", "main_probe", 0);
    const int64_t pass_probe = nxrt::config_get_int("xc1de", "pass_probe", 0);
    if (job_wait <= 0 && margin_us <= 0 && probe <= 0 && pass_probe <= 0) return;
    std::thread([=] {
        if (!xc1de_framerate::wait_for_build(main_base)) {
            NXLOG_W(kCh, "main is not the XC1 DE NS2 build these addresses were found in: [xc1de] job_wait / limiter_wait / main_probe left off");
            return;
        }
        g_main = main_base;
        g_probe_frames = probe > 0 ? probe : 0;
        bool waits = false;
        if (job_wait > 0 || probe > 0) {
            waits = wrap_export(kYieldName, wrap_yield, &g_orig_yield);
            if (waits && job_wait > 0) {
                if (wrap_export(kUnlockName, wrap_unlock, &g_orig_unlock)) g_job_wait.store(job_wait >= 2 ? 2 : 1);
            }
        }
        g_pass_frames = pass_probe > 0 ? pass_probe : 0;
        if (g_job_wait.load() || probe > 0 || pass_probe > 0) {   // the frame count (the job wait tells one frame's waits from the next's) and the probe
            g_orig_limiter = nxrt::fn_lookup(main_base + kLimiter);
            if (g_orig_limiter) nxrt::fn_register(main_base + kLimiter, wrap_limiter);
        }
        if (pass_probe > 0) {
            nxrt::GuestFn (&o)[3] = g_orig_pass;
            nxrt::GuestFn w[3] = {wrap_pass<0>, wrap_pass<1>, wrap_pass<2>};
            for (int p = 0; p < 3; p++) {
                o[p] = nxrt::fn_lookup(main_base + kPassFn[p]);
                if (o[p]) nxrt::fn_register(main_base + kPassFn[p], w[p]);
                else NXLOG_W(kCh, "pass_probe: pass %d function not found", p);
            }
        }
        if (probe > 0) {
            wrap_export(kWaitEventName, wrap_worker_sleep<&g_orig_wait_event>, &g_orig_wait_event);
            wrap_export(kTimedWaitEventName, wrap_worker_sleep<&g_orig_timed_wait_event>, &g_orig_timed_wait_event);
        }
        if (margin_us > 0) g_limiter_margin_us.store(margin_us);
        if (margin_us > 0 && nxrt::config_get_int("xc1de", "fps", 0) <= 60)
            NXLOG_W(kCh, "[xc1de] limiter_wait does nothing at [xc1de] fps <= 60: the period hook it runs from (framerate.cpp) is armed only above 60 fps");
        NXLOG_I(kCh, "main's busy waits: job wait %s, limiter wait %s (%lld us before the deadline), probe every %lld frames",
                g_job_wait.load() == 2 ? "on, the long wait only (main+0x9b4ddc)" : g_job_wait.load() ? "on (the job system's YieldThread waits for an event)" : "off", margin_us > 0 ? "on" : "off",
                static_cast<long long>(margin_us > 0 ? margin_us : 0), static_cast<long long>(g_probe_frames));
    }).detach();
}

}  // namespace xc1de_main_spin
