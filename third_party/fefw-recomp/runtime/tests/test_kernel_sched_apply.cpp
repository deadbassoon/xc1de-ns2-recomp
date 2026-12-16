// SPDX-License-Identifier: GPL-3.0-or-later
// sched_apply (src/kernel/sched.cpp, issue 0074): a host call whose value is unchanged since the last apply is skipped.
// The four host calls are counted through the SchedHostOps seam; no thread is started.
#include <cstdint>

#include "nxrt/config.h"
#include "nxrt/kernel.h"
#include "test_framework.h"

NXTEST_GROUP(kernel_sched_apply)

namespace k = nxrt::kernel;

namespace {

int g_aff, g_ideal, g_boost, g_prio;
uint64_t g_last_aff;

void count_aff(void*, uint64_t m) { g_aff++; g_last_aff = m; }
void count_ideal(void*, int) { g_ideal++; }
void count_boost(void*) { g_boost++; }
void count_prio(void*, int) { g_prio++; }

void reset_counts() { g_aff = g_ideal = g_boost = g_prio = 0; }

k::SchedHostOps fakes() {
    k::SchedHostOps o;
    o.set_affinity = count_aff;
    o.set_ideal = count_ideal;
    o.set_boost_off = count_boost;
    o.set_priority = count_prio;
    return o;
}

void run(const char* affinity) {
    nxrt::config_clear();
    nxrt::config_set("sched", "affinity", affinity);
    k::sched_reset_for_tests();
    const k::SchedInfo si = k::sched_info();
    if (!si.active) {
        nxtest::skip("the console core model is off on this machine");
        return;
    }
    const bool soft = si.soft;
    k::sched_set_host_ops_for_tests(fakes());
    k::KThread t;
    t.host_handle = reinterpret_cast<void*>(0x1234);
    t.prio = 44;
    t.core_mask = 1;
    t.ideal_core = 0;
    reset_counts();
    k::sched_apply(t);
    CHECK(g_aff == 1 && g_boost == 1 && g_prio == 1 && g_ideal == (soft ? 1 : 0));
    const uint64_t first_aff = g_last_aff;
    CHECK(t.host_affinity.load() == first_aff);
    reset_counts();
    k::sched_apply(t);                                   // identical: no host call
    CHECK(g_aff == 0 && g_ideal == 0 && g_boost == 0 && g_prio == 0);
    CHECK(t.host_affinity.load() == first_aff);          // host_affinity stays right
    t.prio = 40;                                         // priority alone (nn::os 12 vs 16: another band)
    reset_counts();
    k::sched_apply(t);
    CHECK(g_prio == 1 && g_aff == 0 && g_ideal == 0 && g_boost == 0);
    reset_counts();
    t.core_mask = 2;                                     // core mask: affinity (strict) / ideal processor (soft) changes
    k::sched_apply(t);
    if (soft) CHECK(g_ideal == 1 && g_aff == 0);
    else CHECK(g_aff == 1 && g_ideal == 0);
    CHECK(g_prio == 0);
    reset_counts();
    k::sched_apply(t);
    CHECK(g_aff + g_ideal + g_boost + g_prio == 0);
    t.applied_gen.store(0);                              // a starvation boost wrote the host thread: everything again
    reset_counts();
    k::sched_apply(t);
    CHECK(g_aff == 1 && g_boost == 1 && g_prio == 1);
    reset_counts();
    k::sched_reset_for_tests();                          // the model changed: everything again
    k::sched_apply(t);
    CHECK(g_aff == 1 && g_prio == 1);
    k::sched_set_host_ops_for_tests({});
}

}  // namespace

NXTEST(strict_apply_skips_unchanged_host_calls) { run("strict"); }
NXTEST(soft_apply_skips_unchanged_host_calls) { run("soft"); }
