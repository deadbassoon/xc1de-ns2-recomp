// SPDX-License-Identifier: GPL-3.0-or-later
// nxrt::mem::guarded_copy (include/nxrt/guarded.h, issue 0070).
// clang-cl without /EHa implements only synchronous SEH: a `__try` covers faults inside a real call made from its body, but
// memcpy is an intrinsic and a load/store in the body itself has no handler at all (measured, issue 0070). So the access lives
// in a non-inlined callee and the __try wraps only the call. Keep it that way: no inlining, no C++ objects in the __try function.
#include "nxrt/guarded.h"

#include <windows.h>

#include <cstring>

namespace nxrt::mem {
namespace {
__declspec(noinline) void copy_raw(void* dst, const void* src, size_t n) {
    std::memcpy(dst, src, n);
}
}  // namespace

__declspec(noinline) bool guarded_copy(void* dst, const void* src, size_t n) {
    if (n == 0) return true;
    __try {
        copy_raw(dst, src, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
}  // namespace nxrt::mem
