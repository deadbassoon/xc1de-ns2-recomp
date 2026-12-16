// SPDX-License-Identifier: GPL-3.0-or-later
// Issue 0070: guarded_copy survives a fault the plain `__try { memcpy }` shape does not catch (clang-cl without /EHa).
#include "test_framework.h"

#include <windows.h>

#include <cstdint>
#include <cstring>

#include "nxrt/guarded.h"

NXTEST_GROUP(guarded)

NXTEST(copies_normally) {
    uint8_t a[16], b[16] = {};
    for (int i = 0; i < 16; ++i) a[i] = static_cast<uint8_t>(i + 1);
    CHECK(nxrt::mem::guarded_copy(b, a, sizeof a));
    CHECK(std::memcmp(a, b, sizeof a) == 0);
    CHECK(nxrt::mem::guarded_copy(b, a, 0));
}

NXTEST(read_of_reserved_page_fails) {
    void* p = VirtualAlloc(nullptr, 1 << 16, MEM_RESERVE, PAGE_NOACCESS);
    CHECK(p != nullptr);
    uint8_t buf[64] = {};
    CHECK(!nxrt::mem::guarded_copy(buf, p, sizeof buf));
    VirtualFree(p, 0, MEM_RELEASE);
}

NXTEST(write_to_readonly_page_fails) {
    uint8_t* p = static_cast<uint8_t*>(VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READONLY));
    CHECK(p != nullptr);
    const uint8_t src[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    CHECK(!nxrt::mem::guarded_copy(p, src, sizeof src));
    VirtualFree(p, 0, MEM_RELEASE);
}
