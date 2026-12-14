// SPDX-License-Identifier: GPL-3.0-or-later
// The Xbox / PlayStation / Switch button icons of Xenoblade Chronicles: Definitive Edition (Switch 2 Edition): [prompts] style in controls.ini
// (the F1 menu's Controller page) is applied live to the game's button atlas. The work is in prompts_live.h (upstream 0dd8e91).
// swap_confirm_for() is the rule the pad mapping (per pad) and the icons (last-active pad) share.
#include "features/prompts.h"
#include "features/prompts_live.h"

namespace xc1de::prompts {

void install() { start_watcher(); }

void note_pad_kind(int pad_kind) { detail::g_pad_kind.store(pad_kind, std::memory_order_relaxed); }

bool swap_confirm_for(const nxrt::play::LivePadConfig &pcfg, int pad_kind) { return detail::confirm_swap(pcfg, pad_kind); }

void shutdown() {
    detail::g_stop.store(true, std::memory_order_relaxed);
    if (detail::g_thread.joinable()) detail::g_thread.join();
}

}  // namespace xc1de::prompts
