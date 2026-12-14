// SPDX-License-Identifier: GPL-3.0-or-later
// The Xbox / PlayStation / Switch button icons of Xenoblade Chronicles: Definitive Edition (Switch 2 Edition): [prompts] style in controls.ini
// (the F1 menu's Controller page) is applied live to the game's button atlas. The work is in prompts_live.h (upstream 0dd8e91).
// swap_confirm_active() is the one answer the pad mapping and the icons share.
#include "features/prompts.h"
#include "features/prompts_live.h"

namespace xc1de::prompts {

void install() { start_watcher(); }

bool swap_confirm_active() { return detail::confirm_swap(nxrt::play::live_pad_config()); }

void shutdown() { detail::g_stop.store(true, std::memory_order_relaxed); }

}  // namespace xc1de::prompts
