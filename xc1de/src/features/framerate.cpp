// SPDX-License-Identifier: GPL-3.0-or-later
// RE notes for this area (addresses, layouts, what is known and open): docs/re/framerate.md
// The frame rate of XC1 DE NS2 above 60 fps ([xc1de] fps), the cutscene cap and the 120 fps load guard. Every address is checked
// against the binary before anything is armed.
#include "features/framerate.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "nxrt/config.h"
#include "nxrt/dispatch.h"
#include "nxrt/frame_limiter.h"
#include "features/main_spin.h"
#include "nxrt/hooks.h"
#include "nxrt/log.h"
#include "nxrt/memory.h"
#include "nxrt/movie_vdec.h"
#include "nxrt/runtime.h"
#include "nxrt/services_api.h"
#include "nxrt/svc.h"

// ---- frame rate, XC1 DE NS2 (main build BB7B2F62...) -------------------------------------------------------------------------
// Found by static analysis on 2026-12-09; every address below is XC1 DE NS2's own (none carries over from the XC2 port).
// XC1 DE does not step by "interval x period" as XC2 does: its frame step is measured wall time. The main loop's frame function
// (main+0x9c7ec0) reads dt from main+0x9b1020 = [*(main+0xbfb4a8) + 0x2f9c], which main+0x9b5118 writes every frame as the
// GetSystemTick() time since the frame's start stamp, in seconds (timer vtable main+0xbcad30, slots +0x88 / +0x98 / +0xa0). dt is
// clamped to 1/30 and drives the game's fixed 30 Hz tick (main+0x9735e0). Two things hold the game at 60:
//   - the limiter main+0x979680 (device vtable main+0xbcae08, slot +0xe0) waits until elapsed >= period x interval x 0.997, where
//     the period is the device's virtual at slot +0xc8, main+0x98ba00, a constant 1/60. Its callers: the limiter (lr main+0x97972c,
//     main+0x9797b0) and a frame-budget load meter (main+0x9790d0, slot +0x108, lr main+0x979120 / main+0x979138);
//   - a nominal frame rate (int) at main+0xbf8660: 30 in the image, set to 60 at boot by main+0x973570 (called from main+0x71c0),
//     which also sets the vsync interval int at main+0xbf8658 (-1 in the image) to 1. A 30 fps boot writes 30 and 2. About 70
//     functions read the rate through main+0x973560; nearly all only compare it with 30 (or test >= 60 / > 30). A few use the
//     number: main+0x7995c0 stores fps and 1/fps for a per-frame system, main+0x79fdd8 scales by fps / 30.
// [xc1de] fps = N above 60 makes the period virtual return 1/N and writes N to the nominal rate once the boot has set 60.
// 60 (what setup writes) and 0 leave the game exactly as it is. Nothing here arms unless the device vtable's slot +0xc8 holds
// main+0x98ba00 after relocation, so another build of main is never touched.
static uint64_t g_ns2_main_base = 0;
static std::atomic<float> g_ns2_period{1.0f / 60.0f};

constexpr uint64_t kNs2PeriodFn = 0x98ba00;           // device vtable slot +0xc8: returns 1/60
constexpr uint64_t kNs2DeviceVtSlot = 0xbcae08 + 0xc8;
constexpr uint64_t kNs2Interval = 0xbf8658;           // int, -1 until the boot sets 1 (60 fps) or 2 (30 fps)
constexpr uint64_t kNs2NominalFps = 0xbf8660;         // int, 30 until the boot sets 60 (or keeps 30)

static std::atomic<bool> g_ns2_meter_native{false};   // [xc1de] fps_meter = 60: the load meter keeps the 60 fps budget

static void host_vsync_period_ns2(::Ctx *c) {
    const uint64_t mb = g_ns2_main_base;
    int32_t iv = 1;
    // The interval is in main's data: once mapped it stays mapped, and the limiter calls this in a loop (issue 0053: the query was
    // 3 % of the main thread's time).
    static std::atomic<bool> iv_mapped{false};
    if (!iv_mapped.load(std::memory_order_relaxed) && nxrt::mem::is_mapped(mb + kNs2Interval, 4)) iv_mapped.store(true, std::memory_order_relaxed);
    if (iv_mapped.load(std::memory_order_relaxed)) std::memcpy(&iv, reinterpret_cast<const void *>(mb + kNs2Interval), 4);
    const uint64_t lr = c->x[30] - mb;
    const bool is_limiter = lr == 0x97972c || lr == 0x9797b0;
    // Only the 60 fps arrangement (interval 1) is changed; anything else gets the game's own 1/60 back, and so do callers other
    // than the limiter when [xc1de] fps_meter = 60.
    const bool native = iv != 1 || (!is_limiter && g_ns2_meter_native.load(std::memory_order_relaxed));
    const float period = native ? 1.0f / 60.0f : g_ns2_period.load(std::memory_order_relaxed);
    static std::atomic<uint64_t> seen[8] = {};
    static std::atomic<int> nseen{0};
    bool known = false;
    const int n = nseen.load(std::memory_order_relaxed);
    for (int i = 0; i < n && i < 8; ++i) {
        if (seen[i].load(std::memory_order_relaxed) == lr) { known = true; break; }
    }
    if (!known && n < 8) {
        const int idx = nseen.fetch_add(1, std::memory_order_relaxed);
        if (idx < 8) {
            seen[idx].store(lr, std::memory_order_relaxed);
            const char *role = is_limiter                            ? "limiter"
                               : (lr == 0x979120 || lr == 0x979138) ? "load meter"
                                                                     : "UNKNOWN (not seen in the static analysis)";
            NXLOG_I("xc1de", "vsync_period(main+0x98ba00): caller main+0x%llx (%s), interval %d, returns %.3f ms",
                    static_cast<unsigned long long>(lr), role, iv, static_cast<double>(period) * 1000.0);
        }
    }
    // Inside the limiter's loop: let it sleep while its deadline is far ([xc1de] limiter_wait, features/main_spin.cpp). The loop
    // compares the elapsed time with period x interval x 0.997 (lr main+0x97972c), or with 2 x period x 0.997 when the interval is 0.
    if (is_limiter) xc1de_main_spin::limiter_poll(c, period * (lr == 0x97972c ? static_cast<float>(iv) : 2.0f) * 0.997f);
    c->v[0].u64[0] = 0;
    c->v[0].u64[1] = 0;
    c->v[0].f[0] = period;
}

// Load-time crash at 120 fps (2026-12-09, both runs identical): while a save loads, the update of an object of vtable
// main+0xbba3d8 (slot +0x18, main+0x68fd40 -> 0x6900a0 -> 0x6902c0) walks 0x24-byte box nodes at [obj+0x178] and the pointer is
// unmapped (0x23a25f2160 both times). The object's file buffer [obj+0x158] is handed to its constructor (main+0x68def0; the factory
// main+0x68dabc passes [resource+0xc8]), and its init (slot +0x10, main+0x68e270 -> 0x68e280) parses that buffer at once and sets
// [obj+0x178] = buffer + an offset from the file's header (main+0x68f00c). So the buffer was there at init: it was released later,
// while the object stayed alive and kept being updated. The buffer lies in the alias region, where the game's virtual-memory manager
// maps and unmaps pages with MapPhysicalMemory / UnmapPhysicalMemory.
// Traced at both rates (same save, 2026-12-09): the game ALWAYS frees the resource first and deletes the object after it, on the
// same thread (guest-83; the free comes from the resource layers' pass main+0x6771a0 -> 0x679700 -> ... -> operator delete ->
// VammManager::FreeMemoryPages). At 60 fps the delete follows 0.7 ms later, with no update in between; at 120 fps it follows 34 ms
// (about one 30 Hz tick) later, and the object is updated 3 times on a buffer that is gone. Skipping exactly those updates is what
// 60 fps does, so the skip below is the fix, not only a guard.
//
// The guard keeps a table of live objects (init adds, both destructors remove, an update of an object it has not seen adds it) and
// wraps UnmapPhysicalMemory / UnmapMemory: an unmap that takes away a live object's buffer marks the object released. Above 60 fps
// an update of a released object, or of one whose nodes are not mapped, is skipped instead of crashing; that also covers pages the
// game has since mapped again for something else.
//   [xc1de] fps_load_guard = 0     no wrappers at all
constexpr uint64_t kNs2VtUpdatable = 0xbba3d8;
constexpr uint64_t kNs2FnDtor = 0x68dfc0;       // slot +0x00, complete destructor
constexpr uint64_t kNs2FnDelete = 0x68e240;     // slot +0x08, deleting destructor (calls 0x68dfc0 directly)
constexpr uint64_t kNs2FnInit = 0x68e270;       // slot +0x10, init: parses [obj+0x158], sets [obj+0x178]
constexpr uint64_t kNs2FnUpdate = 0x68fd40;     // slot +0x18
constexpr uint64_t kNs2FnParse = 0x68f5c0;      // slot +0x40, re-parse (not seen called so far)
constexpr uint32_t kSvcUnmapPhysicalMemory = 0x2D;
constexpr uint32_t kSvcUnmapMemory = 0x35;

static nxrt::GuestFn g_ns2_orig_parse = nullptr;
static nxrt::GuestFn g_ns2_orig_update = nullptr;
static nxrt::GuestFn g_ns2_orig_init = nullptr;
static nxrt::GuestFn g_ns2_orig_dtor = nullptr;
static nxrt::GuestFn g_ns2_orig_delete = nullptr;
static nxrt::SvcHandler g_ns2_orig_unmap_phys = nullptr;
static nxrt::SvcHandler g_ns2_orig_unmap_mem = nullptr;

struct Ns2LiveObj {
    uint64_t buf = 0;
    uint64_t nodes = 0;
    std::chrono::steady_clock::time_point born{};
    bool seen_at_update = false;   // first met in an update (its init ran before the wrappers)
    bool released = false;         // an unmap took its buffer page away while it was alive
    uint64_t skipped = 0;
};
static std::mutex g_ns2_live_mu;
static std::map<uint64_t, Ns2LiveObj> g_ns2_live;

static uint64_t ns2_read_u64(uint64_t a) {
    uint64_t v = 0;
    if (nxrt::mem::is_mapped(a, 8)) std::memcpy(&v, reinterpret_cast<const void *>(a), 8);
    return v;
}

static double ns2_age_s(const Ns2LiveObj &o) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - o.born).count();
}

static void wrap_ns2_init(::Ctx *c) {
    const uint64_t obj = c->x[0];
    if (g_ns2_orig_init) g_ns2_orig_init(c);
    Ns2LiveObj o;
    o.buf = ns2_read_u64(obj + 0x158);
    o.nodes = ns2_read_u64(obj + 0x178);
    o.born = std::chrono::steady_clock::now();
    std::lock_guard<std::mutex> lk(g_ns2_live_mu);
    g_ns2_live[obj] = o;
}

static void ns2_forget(uint64_t obj, const char *how) {
    Ns2LiveObj o;
    bool had = false;
    size_t live = 0;
    {
        std::lock_guard<std::mutex> lk(g_ns2_live_mu);
        auto it = g_ns2_live.find(obj);
        if (it != g_ns2_live.end()) {
            o = it->second;
            had = true;
            g_ns2_live.erase(it);
        }
        live = g_ns2_live.size();
    }
    static std::atomic<int> nreleased{0};
    if (had && o.released && nreleased.fetch_add(1, std::memory_order_relaxed) < 32) {
        NXLOG_I("xc1de", "load guard: %s obj 0x%llx buffer 0x%llx after %.3f s%s (%llu updates skipped), %zu live", how,
                static_cast<unsigned long long>(obj), static_cast<unsigned long long>(o.buf), ns2_age_s(o),
                o.released ? ", its buffer was RELEASED while it lived" : "", static_cast<unsigned long long>(o.skipped), live);
    }
}

static void wrap_ns2_dtor(::Ctx *c) {
    ns2_forget(c->x[0], "destroy");
    if (g_ns2_orig_dtor) g_ns2_orig_dtor(c);
}

static void wrap_ns2_delete(::Ctx *c) {
    ns2_forget(c->x[0], "delete");
    if (g_ns2_orig_delete) g_ns2_orig_delete(c);
}

static void wrap_ns2_parse(::Ctx *c) {
    const uint64_t obj = c->x[0], buf = c->x[1];
    if (g_ns2_orig_parse) g_ns2_orig_parse(c);
    const uint64_t nodes = ns2_read_u64(obj + 0x178);
    const bool ok = nodes && nxrt::mem::is_mapped(nodes, 0x24);
    {
        std::lock_guard<std::mutex> lk(g_ns2_live_mu);
        auto it = g_ns2_live.find(obj);
        if (it != g_ns2_live.end()) {
            it->second.buf = ns2_read_u64(obj + 0x158);
            it->second.nodes = nodes;
            it->second.released = false;
        }
    }
    static std::atomic<int> logged{0};
    if (!ok || logged.fetch_add(1, std::memory_order_relaxed) < 16) {
        NXLOG_I("xc1de", "load guard: parse obj 0x%llx buffer 0x%llx -> [obj+0x158] 0x%llx nodes [obj+0x178] 0x%llx (%s)",
                static_cast<unsigned long long>(obj), static_cast<unsigned long long>(buf),
                static_cast<unsigned long long>(ns2_read_u64(obj + 0x158)), static_cast<unsigned long long>(nodes),
                ok ? "mapped" : "NOT MAPPED at parse time");
    }
}

static void wrap_ns2_update(::Ctx *c) {
    const uint64_t obj = c->x[0];
    const uint64_t nodes = ns2_read_u64(obj + 0x178);
    const bool unmapped = nodes && !nxrt::mem::is_mapped(nodes, 0x24);
    bool released = false, first_bad = false, recovered = false;
    uint64_t skipped = 0;
    {
        std::lock_guard<std::mutex> lk(g_ns2_live_mu);
        auto it = g_ns2_live.find(obj);
        if (it == g_ns2_live.end()) {
            Ns2LiveObj o;
            o.buf = ns2_read_u64(obj + 0x158);
            o.nodes = nodes;
            o.born = std::chrono::steady_clock::now();
            o.seen_at_update = true;
            it = g_ns2_live.emplace(obj, o).first;
        }
        Ns2LiveObj &o = it->second;
        if (o.nodes != nodes) {   // re-parsed by a path we do not wrap: trust the new pointer
            o.nodes = nodes;
            o.buf = ns2_read_u64(obj + 0x158);
            o.released = false;
        }
        released = o.released;
        if (released || unmapped) {
            first_bad = o.skipped++ == 0;
            skipped = o.skipped;
        } else if (o.skipped) {
            recovered = true;
            skipped = o.skipped;
            o.skipped = 0;
        }
    }
    if (skipped && !recovered) {
        static std::atomic<int> nskiplog{0};
        if (first_bad && nskiplog.fetch_add(1, std::memory_order_relaxed) < 32) {
            NXLOG_I("xc1de", "load guard: obj 0x%llx update SKIPPED: nodes [obj+0x178] 0x%llx %s (buffer [obj+0x158] 0x%llx, "
                    "[obj+0x204] %u, [obj+0x208] %u)", static_cast<unsigned long long>(obj), static_cast<unsigned long long>(nodes),
                    unmapped ? "not mapped" : "in a buffer the game released (mapped again for something else)",
                    static_cast<unsigned long long>(ns2_read_u64(obj + 0x158)),
                    static_cast<unsigned>(ns2_read_u64(obj + 0x204) & 0xffffffffu),
                    static_cast<unsigned>(ns2_read_u64(obj + 0x208) & 0xffffffffu));
        }
        return;
    }
    if (recovered) {
        NXLOG_I("xc1de", "load guard: obj 0x%llx valid again after %llu skipped updates (nodes 0x%llx)",
                static_cast<unsigned long long>(obj), static_cast<unsigned long long>(skipped), static_cast<unsigned long long>(nodes));
    }
    if (g_ns2_orig_update) g_ns2_orig_update(c);
}

// Cutscene-end crash at 120 fps (2026-12-09, Colony 9, Mechonis attack, an autosave in the same second): guest-83 read
// 0x23b82b3051 in main+0x6b1560, called from the per-frame update main+0x6b12c0 of a model object. The object's instance
// [obj+0x38] (heap) points at [inst+0x20] = a header in a file buffer of the alias region, and that buffer had been unmapped while the
// object still lived: the same order as the load guard above (resource freed, object deleted a little later, updates in between).
// The class has two update methods, both called only through its vtable: main+0x6b12c0 (the one that crashed) and main+0x6b0c00
// (main+0x6b0d60 -> 0x6b19a0 -> the same main+0x6b1560). Both return nothing and only write the object's own state, so skipping one
// leaves the previous frame's pose until the game deletes the object. Above 60 fps an update whose header is not mapped is skipped.
//
// is_mapped takes a lock and a VirtualQuery; this runs for every animated object every frame. Pages stay mapped until an unmap SVC,
// which the guard wraps anyway: each unmap bumps an epoch, and a thread remembers the header pages it found mapped until it changes.
constexpr uint64_t kNs2FnModelUpdate = 0x6b12c0;
constexpr uint64_t kNs2FnModelUpdate2 = 0x6b0c00;
static nxrt::GuestFn g_ns2_orig_model_update = nullptr;
static nxrt::GuestFn g_ns2_orig_model_update2 = nullptr;
static std::atomic<uint64_t> g_ns2_unmap_epoch{0};

static bool ns2_header_mapped(uint64_t hdr) {
    constexpr uint64_t kSpan = 0x98;   // main+0x6b1560 reads [hdr+1] and [hdr+0x94]
    thread_local uint64_t epoch = ~0ull;
    thread_local std::vector<uint64_t> ok_pages;
    const uint64_t e = g_ns2_unmap_epoch.load(std::memory_order_acquire);
    if (e != epoch) {
        ok_pages.clear();
        epoch = e;
    }
    const uint64_t p0 = hdr >> 12, p1 = (hdr + kSpan - 1) >> 12;
    const auto known = [&](uint64_t p) { return std::find(ok_pages.begin(), ok_pages.end(), p) != ok_pages.end(); };
    if (known(p0) && known(p1)) return true;
    if (!nxrt::mem::is_mapped(hdr, kSpan)) return false;
    if (ok_pages.size() >= 256) ok_pages.clear();
    if (!known(p0)) ok_pages.push_back(p0);
    if (p1 != p0 && !known(p1)) ok_pages.push_back(p1);
    return true;
}

static void ns2_model_update(::Ctx *c, nxrt::GuestFn orig, uint64_t which) {
    const uint64_t obj = c->x[0];
    {
        // obj and its instance are heap objects the update itself reads unchecked (the crash was one level further, in the header)
        uint64_t inst = 0, hdr = 0;
        std::memcpy(&inst, reinterpret_cast<const void *>(obj + 0x38), 8);
        if (inst) std::memcpy(&hdr, reinterpret_cast<const void *>(inst + 0x20), 8);
        if (hdr && !ns2_header_mapped(hdr)) {
            // One line per object (its first skipped update), with the running totals: a cutscene's end skips a few updates of several
            // models at once, and a line per update used up the log budget on the first one (2026-12-09).
            static std::mutex mu;
            static std::set<uint64_t> seen;
            static uint64_t total = 0;
            bool first = false;
            size_t objs = 0;
            uint64_t n = 0;
            {
                std::lock_guard<std::mutex> lk(mu);
                n = ++total;
                if (seen.size() >= 4096) seen.clear();
                first = seen.insert(obj).second;
                objs = seen.size();
            }
            static std::atomic<int> nlog{0};
            if (first && nlog.fetch_add(1, std::memory_order_relaxed) < 256) {
                NXLOG_I("xc1de", "load guard: model obj 0x%llx update main+0x%llx SKIPPED: header [[obj+0x38]+0x20] 0x%llx not mapped (instance 0x%llx); "
                        "%llu skipped updates of %zu objects so far",
                        static_cast<unsigned long long>(obj), static_cast<unsigned long long>(which), static_cast<unsigned long long>(hdr),
                        static_cast<unsigned long long>(inst), static_cast<unsigned long long>(n), objs);
            }
            return;
        }
    }
    if (orig) orig(c);
}

static void wrap_ns2_model_update(::Ctx *c) { ns2_model_update(c, g_ns2_orig_model_update, kNs2FnModelUpdate); }
static void wrap_ns2_model_update2(::Ctx *c) { ns2_model_update(c, g_ns2_orig_model_update2, kNs2FnModelUpdate2); }

// An unmap that takes away the page of a live object's buffer: mark the object and log who did it, once per object.
static void ns2_note_unmap(const char *svc, uint64_t addr, uint64_t size) {
    const uint64_t end = addr + size;
    struct Hit { uint64_t obj; Ns2LiveObj o; };
    std::vector<Hit> hits;
    size_t live = 0;
    {
        std::lock_guard<std::mutex> lk(g_ns2_live_mu);
        live = g_ns2_live.size();
        for (auto &[obj, o] : g_ns2_live) {
            if (o.released) continue;
            const bool buf_in = o.buf >= addr && o.buf < end;
            const bool nodes_in = o.nodes >= addr && o.nodes < end;
            if (!buf_in && !nodes_in) continue;
            o.released = true;
            hits.push_back({obj, o});
        }
    }
    if (hits.empty()) return;
    // Expected on every area change (see above): a capped line each.
    static std::atomic<int> nlog{0};
    if (nlog.fetch_add(1, std::memory_order_relaxed) >= 32) return;
    for (const Hit &h : hits) {
        NXLOG_I("xc1de", "load guard: %s(0x%llx, 0x%llx) releases the buffer of live obj 0x%llx (buffer 0x%llx nodes 0x%llx, alive %.3f s%s, %zu live)",
                svc, static_cast<unsigned long long>(addr), static_cast<unsigned long long>(size), static_cast<unsigned long long>(h.obj),
                static_cast<unsigned long long>(h.o.buf), static_cast<unsigned long long>(h.o.nodes), ns2_age_s(h.o),
                h.o.seen_at_update ? ", met in an update" : "", live);
    }
}

// Bumped before the unmap (a header checked after it is checked again) and once more after the real unmap returns: a thread that ran
// ns2_header_mapped between the first bump and the unmap saw the page mapped and cached it under the new epoch; the second bump drops
// that entry. acq_rel: the release half orders the unmap before the new value, so a thread that loads it (acquire) sees the page gone.
static void ns2_bump_unmap_epoch() { g_ns2_unmap_epoch.fetch_add(1, std::memory_order_acq_rel); }

static void wrap_svc_unmap_phys_ns2(::Ctx *c) {
    ns2_bump_unmap_epoch();
    ns2_note_unmap("UnmapPhysicalMemory", c->x[0], c->x[1]);
    if (g_ns2_orig_unmap_phys) g_ns2_orig_unmap_phys(c);
    ns2_bump_unmap_epoch();
}

static void wrap_svc_unmap_mem_ns2(::Ctx *c) {   // UnmapMemory(dst, src, size): dst is the alias the game reads through
    ns2_bump_unmap_epoch();
    ns2_note_unmap("UnmapMemory", c->x[0], c->x[2]);
    if (g_ns2_orig_unmap_mem) g_ns2_orig_unmap_mem(c);
    ns2_bump_unmap_epoch();
}

static void arm_load_guard_ns2(uint64_t main_base) {
    g_ns2_orig_parse = nxrt::fn_lookup(main_base + kNs2FnParse);
    g_ns2_orig_update = nxrt::fn_lookup(main_base + kNs2FnUpdate);
    g_ns2_orig_init = nxrt::fn_lookup(main_base + kNs2FnInit);
    g_ns2_orig_dtor = nxrt::fn_lookup(main_base + kNs2FnDtor);
    g_ns2_orig_delete = nxrt::fn_lookup(main_base + kNs2FnDelete);
    if (!g_ns2_orig_parse || !g_ns2_orig_update || !g_ns2_orig_init || !g_ns2_orig_dtor || !g_ns2_orig_delete) {
        NXLOG_W("xc1de", "load guard: the methods of vtable main+0x%llx are not all among the lifted functions; not armed",
                static_cast<unsigned long long>(kNs2VtUpdatable));
        return;
    }
    g_ns2_orig_unmap_phys = nxrt::svc_handler(kSvcUnmapPhysicalMemory);
    g_ns2_orig_unmap_mem = nxrt::svc_handler(kSvcUnmapMemory);
    nxrt::fn_register(main_base + kNs2FnParse, wrap_ns2_parse);
    nxrt::fn_register(main_base + kNs2FnUpdate, wrap_ns2_update);
    nxrt::fn_register(main_base + kNs2FnInit, wrap_ns2_init);
    nxrt::fn_register(main_base + kNs2FnDtor, wrap_ns2_dtor);
    nxrt::fn_register(main_base + kNs2FnDelete, wrap_ns2_delete);
    g_ns2_orig_model_update = nxrt::fn_lookup(main_base + kNs2FnModelUpdate);
    g_ns2_orig_model_update2 = nxrt::fn_lookup(main_base + kNs2FnModelUpdate2);
    if (g_ns2_orig_model_update) nxrt::fn_register(main_base + kNs2FnModelUpdate, wrap_ns2_model_update);
    if (g_ns2_orig_model_update2) nxrt::fn_register(main_base + kNs2FnModelUpdate2, wrap_ns2_model_update2);
    if (g_ns2_orig_unmap_phys) nxrt::svc_register(kSvcUnmapPhysicalMemory, wrap_svc_unmap_phys_ns2);
    if (g_ns2_orig_unmap_mem) nxrt::svc_register(kSvcUnmapMemory, wrap_svc_unmap_mem_ns2);
    NXLOG_I("xc1de", "load guard: wrapped the destructors, init, update and parse of vtable main+0x%llx, %d model updates and the unmap SVCs",
            static_cast<unsigned long long>(kNs2VtUpdatable), (g_ns2_orig_model_update ? 1 : 0) + (g_ns2_orig_model_update2 ? 1 : 0));
}

// Waits (on the calling thread, two minutes at most) for rtld's relocation of the device vtable to show the build these addresses were
// found in, and for the boot's frame-rate call (the interval leaves -1). False: another build of main, or the boot never set a rate.
static bool ns2_wait_for_build(uint64_t main_base) {
    const uint64_t slot = main_base + kNs2DeviceVtSlot, iv_addr = main_base + kNs2Interval;
    for (int i = 0; i < 60000; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        if (!nxrt::mem::is_mapped(slot, 8) || !nxrt::mem::is_mapped(iv_addr, 12)) continue;
        uint64_t fn = 0;
        std::memcpy(&fn, reinterpret_cast<const void *>(slot), 8);
        if (fn != main_base + kNs2PeriodFn) continue;
        int32_t iv = -1;
        std::memcpy(&iv, reinterpret_cast<const void *>(iv_addr), 4);
        if (iv != -1) return true;
    }
    return false;
}

static void arm_frame_rate_ns2(uint64_t main_base) {
    const int64_t fps = (std::min)(nxrt::config_get_int("xc1de", "fps", 0), static_cast<int64_t>(240));
    const bool load_guard = nxrt::config_get_bool("xc1de", "fps_load_guard", true);
    if (fps <= 60) return;   // at the console's rate nothing here is armed
    // [xc1de] cutscene_fps: the rate while a pre-rendered film plays (0 = keep fps). Real-time cutscenes are not detected yet:
    // XC2's flag (main+0xedf1a0 there) has not been found in XC1 DE, and with a wall-clock step they may not need one.
    const int64_t cutscene_fps = nxrt::config_get_int("xc1de", "cutscene_fps", 0);
    // [xc1de] fps_nominal (default on): also write the rate to the nominal-fps int. Off keeps it at 60 and changes only the
    // limiter's period, for an A/B test: the system at main+0x79e260 / main+0x79fcb8 mixes per-frame and 30 Hz tick work with
    // the nominal rate, and which of the two is right above 60 has not been settled statically.
    const bool write_nominal = nxrt::config_get_bool("xc1de", "fps_nominal", true);
    // Switches for narrowing down the load-time crash without a rebuild (see wrap_ns2_update):
    //   fps_meter = 60      the load meter (main+0x9790d0) keeps the 60 fps frame budget; only the limiter gets 1/fps
    //   fps_vsync_hz = N    the emulated display vsync rate (0 = the target rate)
    //   fps_load_guard = 0  no load guard wrappers (see arm_load_guard_ns2)
    g_ns2_meter_native.store(nxrt::config_get_int("xc1de", "fps_meter", 0) == 60);
    const int64_t vsync_hz = nxrt::config_get_int("xc1de", "fps_vsync_hz", 0);
    g_ns2_main_base = main_base;
    std::thread([main_base, fps, cutscene_fps, write_nominal, vsync_hz, load_guard] {
        const uint64_t iv_addr = main_base + kNs2Interval, nf_addr = main_base + kNs2NominalFps;
        const auto read_i32 = [](uint64_t a) {
            int32_t v = 0;
            std::memcpy(&v, reinterpret_cast<const void *>(a), 4);
            return v;
        };
        if (!ns2_wait_for_build(main_base)) {
            NXLOG_W("xc1de", "frame rate: [xc1de] fps = %lld NOT armed: main is not the XC1 DE NS2 build these addresses were found in, "
                    "or its boot never set the frame rate", static_cast<long long>(fps));
            return;
        }
        const int32_t iv = read_i32(iv_addr), nf = read_i32(nf_addr);
        if (iv != 1 || nf != 60) {
            NXLOG_W("xc1de", "frame rate: the game booted at interval %d, %d fps (not 1 / 60): [xc1de] fps = %lld left alone", iv, nf,
                    static_cast<long long>(fps));
            return;
        }
        int64_t cur = fps;
        const auto apply = [&](int64_t rate) {
            g_ns2_period.store(static_cast<float>(1.0 / static_cast<double>(rate)), std::memory_order_relaxed);
            const int32_t v = write_nominal ? static_cast<int32_t>(rate) : 60;
            std::memcpy(reinterpret_cast<void *>(nf_addr), &v, 4);
            nxrt::set_present_interval_hz(static_cast<double>(rate));
            nxrt::services::viapi::set_display_vsync_hz(static_cast<double>(vsync_hz > 0 ? vsync_hz : rate));
        };
        apply(cur);
        if (load_guard) arm_load_guard_ns2(main_base);
        nxrt::fn_register(main_base + kNs2PeriodFn, host_vsync_period_ns2);
        NXLOG_I("xc1de", "frame rate: XC1 DE NS2 main recognised; period virtual main+0x98ba00 hooked, nominal rate main+0xbf8660 = %d "
                "(target %lld fps, films %lld fps, load meter budget %s, emulated vsync %lld Hz, load guard %s)", read_i32(nf_addr),
                static_cast<long long>(fps), static_cast<long long>(cutscene_fps > 0 && cutscene_fps < fps ? cutscene_fps : fps),
                g_ns2_meter_native.load() ? "60 fps" : "target", static_cast<long long>(vsync_hz > 0 ? vsync_hz : fps),
                load_guard ? "on" : "off");
        bool warned_rewrite = false;
        for (;;) {
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
            const bool in_movie = nxrt::media::is_movie_playing();
            const int64_t want = (in_movie && cutscene_fps > 0 && cutscene_fps < fps) ? cutscene_fps : fps;
            if (want != cur) {
                cur = want;
                apply(cur);
                NXLOG_I("xc1de", "frame rate -> %lld fps (%s)", static_cast<long long>(cur), in_movie ? "film" : "gameplay");
                continue;
            }
            // The boot is the only writer found; if anything else sets the rate back to 60, put ours back and say so once.
            const int32_t now_nf = read_i32(nf_addr);
            if (write_nominal && now_nf != static_cast<int32_t>(cur) && read_i32(iv_addr) == 1) {
                if (!warned_rewrite) {
                    warned_rewrite = true;
                    NXLOG_W("xc1de", "frame rate: the game rewrote its nominal rate to %d; restoring %lld", now_nf, static_cast<long long>(cur));
                }
                apply(cur);
            }
        }
    }).detach();
}

namespace xc1de_framerate {
void install(uint64_t main_base) { arm_frame_rate_ns2(main_base); }
bool wait_for_build(uint64_t main_base) { return ns2_wait_for_build(main_base); }
}  // namespace xc1de_framerate
