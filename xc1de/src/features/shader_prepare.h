// SPDX-License-Identifier: GPL-3.0-or-later
// The shader prepare (features/shader_prepare.cpp).
#pragma once

#include <string>

namespace xc1de_shader_prepare {

// Precompiles the paired programs.bin parts (nxrt::nvn::prepare_shaders). interactive: on a worker thread with the progress in
// the window title, cancelled when the window closes; otherwise on this thread with the progress on stderr. force: even when
// prepare.state says the cache is current. False when it failed or was cancelled.
bool run(bool interactive, bool force, const std::string& programs_file, bool* cancelled = nullptr);

}  // namespace xc1de_shader_prepare
