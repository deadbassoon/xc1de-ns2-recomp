// SPDX-License-Identifier: GPL-3.0-or-later
// nvn_block_source.h: the bytes of a uniform block the replay edits before binding must be the ones the unedited path binds (the device
// copy, filled from the submit-time capture), not the game's memory as it is when the render thread gets to the draw (issue 0046).
#include <cstdint>
#include <cstring>

#include "test_framework.h"

#include "nvn_block_source.h"

NXTEST_GROUP(nvn_block_source)

namespace {
using namespace nxrt::nvn::blocksrc;
constexpr size_t kN = 784;   // the resolve's 720-byte block plus the binding's slack

void fill(uint8_t* p, size_t n, uint8_t v) { std::memset(p, v, n); }
bool all(const uint8_t* p, size_t n, uint8_t v) {
    for (size_t i = 0; i < n; ++i)
        if (p[i] != v) return false;
    return true;
}
}  // namespace

NXTEST(read_captured_needs_the_whole_range_in_one_run_of_the_same_pool) {
    uint8_t a[8192], b[4096], dst[64];
    for (size_t i = 0; i < sizeof a; ++i) a[i] = static_cast<uint8_t>(i * 7);
    fill(b, sizeof b, 0xbb);
    int pool1 = 0, pool2 = 0;
    const CapSpan spans[] = {{&pool1, 0x10000, 0x12000, a}, {&pool2, 0x10000, 0x11000, b}};
    CHECK(read_captured(spans, 2, &pool1, 0x10ff0, 64, dst));          // crosses a page inside one run
    CHECK(std::memcmp(dst, a + 0xff0, 64) == 0);
    CHECK(read_captured(spans, 2, &pool2, 0x10100, 64, dst));          // the same offsets of another pool: its own bytes
    CHECK(all(dst, 64, 0xbb));
    CHECK(!read_captured(spans, 2, &pool1, 0x11fe0, 64, dst));         // runs past the run's end
    CHECK(!read_captured(spans, 2, &pool1, 0xfff0, 64, dst));          // starts before it
    CHECK(!read_captured(spans, 2, &pool2, 0x11000, 64, dst));         // a page that was not captured
    CHECK(!read_captured(spans, 0, &pool1, 0x10000, 64, dst));         // no capture
}

// The game has written the next frame's constants by the time the draw is replayed: the edited copy starts from the captured bytes.
NXTEST(captured_bytes_win_over_live_memory) {
    Remembered rem;
    uint8_t captured[kN], dst[kN];
    fill(captured, kN, 0x11);
    fill(dst, kN, 0x22);   // live memory, already the next frame's
    CHECK(rem.fill(0x5000, dst, kN, captured) == Source::Captured);
    CHECK(all(dst, kN, 0x11));
}

// The pages were not written before this submit (not in its capture), the device copy still holds the earlier capture's bytes, and live
// memory has moved on since: the bytes remembered from that capture.
NXTEST(not_captured_this_submission_uses_the_last_captured_bytes) {
    Remembered rem;
    uint8_t captured[kN], dst[kN];
    fill(captured, kN, 0x11);
    fill(dst, kN, 0x11);
    rem.fill(0x5000, dst, kN, captured);
    fill(dst, kN, 0x33);   // live memory now
    CHECK(rem.fill(0x5000, dst, kN, nullptr) == Source::Remembered);
    CHECK(all(dst, kN, 0x11));
    fill(dst, kN, 0x44);   // another address was never captured: the pool's bytes stay
    CHECK(rem.fill(0x6000, dst, kN, nullptr) == Source::Pool);
    CHECK(all(dst, kN, 0x44));
    uint8_t small[64];     // the same address bound with another size: not the remembered block
    fill(small, sizeof small, 0x55);
    CHECK(rem.fill(0x5000, small, sizeof small, nullptr) == Source::Pool);
    CHECK(all(small, sizeof small, 0x55));
}

NXTEST(a_new_capture_replaces_what_was_remembered_and_the_table_stays_bounded) {
    Remembered rem;
    uint8_t c1[kN], c2[kN], dst[kN];
    fill(c1, kN, 0x11);
    fill(c2, kN, 0x66);
    rem.fill(0x5000, dst, kN, c1);
    rem.fill(0x5000, dst, kN, c2);
    fill(dst, kN, 0);
    CHECK(rem.fill(0x5000, dst, kN, nullptr) == Source::Remembered);
    CHECK(all(dst, kN, 0x66));
    for (uint64_t a = 0; a < 4 * Remembered::kMax; ++a) rem.fill(0x100000 + a * 0x1000, dst, kN, c1);
    CHECK(rem.size() <= Remembered::kMax);
}
