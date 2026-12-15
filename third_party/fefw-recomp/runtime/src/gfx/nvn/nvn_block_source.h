// SPDX-License-Identifier: GPL-3.0-or-later
// Where the replay takes the bytes of a uniform block it must edit before binding (nvn_replay.cpp build_set: the ufs / temporal / TexScaleRule
// copy in the upload ring). The unedited path binds what resolve_read returned; with [nvn] mirror_capture that is the device copy of the
// pool, filled from the bytes captured when the game submitted. The game's memory may already hold the next frame's values by the time
// the render thread gets to the draw, so an edited copy made from live memory would give a scaled draw other constants than the unscaled
// path gets (issue 0046, review round 1). The device copy cannot be read on the CPU; its content can be known:
//   1. the pages are in the capture of the submission being replayed: those bytes (the device copy got exactly them);
//   2. they are not (the CPU did not write the pages between the previous capture and this submit, so the device copy still holds an
//      earlier capture's bytes): the bytes this address had the last time it was edited from a capture;
//   3. never seen in a capture: the pool's bytes (the device copy was filled from the pool, and nothing was captured since).
// Not covered: bytes the GPU wrote into the block (a storage write or a buffer copy into it); no edited block is written that way.
// Pure (no Vulkan): unit-tested in tests/gfx/test_nvn_block_source.cpp.
#pragma once
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace nxrt::nvn::blocksrc {

// One run of consecutive captured pages: pool bytes [lo, hi) of `owner` (the pool's device copy) are at `bytes`.
struct CapSpan {
    const void* owner;
    uint64_t lo, hi;
    const uint8_t* bytes;
};

// Copies pool bytes [off, off + size) of `owner` from the spans into dst. True only when one span holds the whole range.
inline bool read_captured(const CapSpan* spans, size_t n, const void* owner, uint64_t off, uint64_t size, void* dst) {
    for (size_t i = 0; i < n; ++i) {
        const CapSpan& s = spans[i];
        if (s.owner != owner || off < s.lo || off + size > s.hi) continue;
        std::memcpy(dst, s.bytes + (off - s.lo), static_cast<size_t>(size));
        return true;
    }
    return false;
}

enum class Source { Captured, Remembered, Pool };

// The last captured bytes of each edited block, by GPU address (rule 2). A handful of addresses a game (its per-frame constant rings).
class Remembered {
public:
    // dst holds `n` bytes of the pool (live memory) on entry. `captured` (may be null): the range's bytes in this submission's capture.
    Source fill(uint64_t address, uint8_t* dst, size_t n, const uint8_t* captured) {
        if (captured) {
            std::memcpy(dst, captured, n);
            if (map_.size() >= kMax && !map_.count(address)) map_.clear();
            map_[address].assign(captured, captured + n);
            return Source::Captured;
        }
        const auto it = map_.find(address);
        if (it != map_.end() && it->second.size() == n) {
            std::memcpy(dst, it->second.data(), n);
            return Source::Remembered;
        }
        return Source::Pool;
    }
    size_t size() const { return map_.size(); }
    static constexpr size_t kMax = 256;

private:
    std::unordered_map<uint64_t, std::vector<uint8_t>> map_;
};

}  // namespace nxrt::nvn::blocksrc
