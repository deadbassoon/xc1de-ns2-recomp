// SPDX-License-Identifier: GPL-3.0-or-later
// A memcpy that survives an access violation (issue 0070).
#pragma once
#include <cstddef>

namespace nxrt::mem {
// Copies n bytes; false when the copy raised an access violation (part of the destination may be written). Unlike
// ReadProcessMemory the fault goes through the vectored handlers first, so lazy heap pages commit and write-watch pages are
// handled. n == 0 is true. Do not hand-roll `__try { memcpy }`: clang-cl without /EHa drops that handler (see guarded.cpp).
bool guarded_copy(void* dst, const void* src, size_t n);
}  // namespace nxrt::mem
