// SPDX-License-Identifier: GPL-3.0-or-later
// Heap probe, issue 0066. Read-only: no hook and no guest call. On the game thread's frame begin (the effect renderer's draw wrap,
// features/fx_arena.cpp, so it needs [xc1de] fx_arena_kb > 0 like the rest) every [memory] heap_probe seconds it reads the game's
// heap table (decoding in features/mem_partitions_rules.h) and logs, channel xc1de.mem: the whole table at the first sample, a line
// per heap whose peak grew by 1 MiB, and a ranked summary (peak / size) every 60 s. Peak of a type-1 heap = max of size - topsize
// (the high address in use; an upper bound), of a type-3 heap = max bytes in use. The SDK malloc's live bytes and ceiling are logged
// with the summary. The probe reads while the game thread runs other threads' allocations: a torn read gives a wrong sample, never a
// fault: every load is checked with is_mapped and then copied with ReadProcessMemory on our own process (a heap torn down between the
// check and the copy drops the sample instead of faulting the game; no exception is involved: a `__try { memcpy }` has no handler
// in this DLL's build, a fault is only caught inside a called function, see nxrt::mem::guarded_copy, issue 0070). The decoding drops a sample whose heap changed while it was read, and the peak only
// counts plausible values (mem_partitions_rules.h). frame() takes a try-lock: a second calling thread skips its sample.
#include "features/mem_partitions.h"
#include "features/mem_partitions_rules.h"

#include <windows.h>

#include <chrono>
#include <cstring>
#include <mutex>

#include "nxrt/config.h"
#include "nxrt/log.h"
#include "nxrt/memory.h"

namespace xc1de_mem {
namespace {

constexpr const char *kTag = "xc1de.mem";
constexpr double kSummaryS = 60.0;

uint64_t g_main = 0;
double g_every = 0;
rules::Tracker g_track;
std::chrono::steady_clock::time_point g_next, g_next_summary;
bool g_first = true;

std::mutex g_mu;   // frame() is not re-entrant: the globals above assume one sampling thread at a time

// ReadProcessMemory on our own process: the kernel does the copy and returns false for memory that is not there, instead of
// raising an access violation. (An SEH-guarded copy was tried first: a `__try` around an intrinsic memcpy has no handler in clang-cl
// without /EHa, so the access violation reached the crash filter, run 20261215-210539; issue 0070. nxrt::mem::guarded_copy
// now does it right, but this probe stays on the syscall, off the game's hot path.)
bool guarded_copy(void *dst, const void *src, size_t n) {
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), src, dst, n, &got) && got == n;
}

bool rd(uint64_t a, void *p, size_t n) {
    if (!nxrt::mem::is_mapped(a, n)) return false;
    return guarded_copy(p, reinterpret_cast<const void *>(a), n);
}

void summary() {
    uint64_t live = 0, ceil = 0;
    rules::rd64(rd, g_main + rules::kSdkLive, live);
    rules::rd64(rd, g_main + rules::kSdkCeiling, ceil);
    NXLOG_I(kTag, "heap summary, fullest first (SDK malloc live %.1f MiB, mapped %.1f MiB)", live / 1048576.0, ceil / 1048576.0);
    for (const rules::Peak *p : g_track.ranked()) NXLOG_I(kTag, "  %s", rules::line(*p).c_str());
}

}  // namespace

void install(uint64_t main_base) {
    g_main = main_base;
    g_every = nxrt::config_get_double("memory", "heap_probe", 0.0);
    if (g_every <= 0) return;
    // Self-test of the read guard (an unmapped read must be dropped, not fault): addresses nothing maps.
    char buf[8];
    int dropped = 0;
    for (uint64_t a : {0x8ull, 0x7000'0000'0000ull, 0x1000'0000'0000ull}) dropped += !guarded_copy(buf, reinterpret_cast<const void *>(a), sizeof buf);
    NXLOG_I(kTag, "heap probe on: every %.1f s (read guard self-test: %d of 3 unmapped reads dropped)", g_every, dropped);
}

void frame() {
    if (g_every <= 0) return;
    std::unique_lock<std::mutex> lk(g_mu, std::try_to_lock);
    if (!lk.owns_lock()) return;   // another thread is sampling: skip this sample
    const auto now = std::chrono::steady_clock::now();
    if (!g_first && now < g_next) return;
    g_next = now + std::chrono::milliseconds(static_cast<int64_t>(g_every * 1000));
    std::vector<unsigned> cleared;
    const auto hs = rules::read_heaps(rd, g_main, &cleared);
    const auto grown = g_track.update(hs, cleared);
    if (g_first) {
        g_first = false;
        g_next_summary = now + std::chrono::seconds(static_cast<int64_t>(kSummaryS));
        NXLOG_I(kTag, "heap table: %zu heaps", hs.size());
        for (const rules::Peak *p : g_track.ranked()) NXLOG_I(kTag, "  %s", rules::line(*p).c_str());
        return;
    }
    for (unsigned h : grown)
        if (const rules::Peak *p = g_track.get(h)) NXLOG_I(kTag, "peak grew: %s", rules::line(*p).c_str());
    if (now >= g_next_summary) {
        g_next_summary = now + std::chrono::seconds(static_cast<int64_t>(kSummaryS));
        summary();
    }
}

}  // namespace xc1de_mem
