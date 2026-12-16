// SPDX-License-Identifier: GPL-3.0-or-later
// Heap probe, issue 0066. Read-only: no hook and no guest call. On the game thread's frame begin (the effect renderer's draw wrap,
// features/fx_arena.cpp, so it needs [xc1de] fx_arena_kb > 0 like the rest) every [memory] heap_probe seconds it reads the game's
// heap table (decoding in features/mem_partitions_rules.h) and logs, channel xc1de.mem: the whole table at the first sample, a line
// per heap whose peak grew by 1 MiB, and a ranked summary (peak / size) every 60 s. Peak of a type-1 heap = max of size - topsize
// (the high address in use; an upper bound), of a type-3 heap = max bytes in use. The SDK malloc's live bytes and ceiling are logged
// with the summary. The probe reads while the game thread runs other threads' allocations: a torn read gives a wrong sample, never a
// fault (every load is checked with is_mapped), and the peak only counts samples whose mstate magic matched.
#include "features/mem_partitions.h"
#include "features/mem_partitions_rules.h"

#include <chrono>
#include <cstring>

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

bool rd(uint64_t a, void *p, size_t n) {
    if (!nxrt::mem::is_mapped(a, n)) return false;
    std::memcpy(p, reinterpret_cast<const void *>(a), n);
    return true;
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
    if (g_every > 0) NXLOG_I(kTag, "heap probe on: every %.1f s", g_every);
}

void frame() {
    if (g_every <= 0) return;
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
