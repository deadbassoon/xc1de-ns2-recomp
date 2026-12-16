// SPDX-License-Identifier: GPL-3.0-or-later
// The pose blend (main+0x19e20, anim::Pose::Blend) in host SSE/FMA code (features/pose_blend.cpp, issue 0075).
#pragma once

#include <cstdint>

namespace xc1de_pose_blend {

// [xc1de] native_blend (default 0) and the debug key [xc1de] native_blend_check. Checks main's code, the pose vtable and the
// processor (FMA) first; the function is reached by an indirect call only, so no re-lift is needed.
void install(uint64_t main_base);

}  // namespace xc1de_pose_blend
